  // UGALI MINGLER AUTOMATION CONTROL CODE
 //  8TH SEPT 2025
/*
    * RECEIVE 240V mains AC, STEP DOWN TO 12V DC
    * WHEN POWERED ON, REMAIN IN STANDBY MODE
    * LISTEN FOR INPUT ON ONE OF 2 BUTTONS
    * WHEN START COOKING IS start_pressed, TURN ON HEATING AND MINGLING (&BEEP)
    * DISPLAY STANDBY WHEN IDLE AND TIMER WHEN COOKING ON SCREEN
    * AFTER 5 MINS, BEEP AND STOP HEATING, KEEP MINGLING
    * AFTER 5MIN + 5SEC, TURN BACK ON HEATING TILL MINUTE 10
    * AT MINUTE 10:57 BEEP CONTINUOUSLY UNTIL 11:00
    * IF AT MINUTE 11:00, NO ONE TURNS OFF, AUTOMATICALLY TURN OFF (&LED)
    * DISPLAY FOOD IS READY
*/

#include "Arduino.h"
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeSerifBold24pt7b.h>

#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeMono12pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>


#define SCREEN_WIDTH 128 // OLED display width, in pixels
#define SCREEN_HEIGHT 64 // OLED display height, in pixels
#define i2c_Address 0x3C //initialize with the I2C addr 0x3C 

// Declaration for an SSD1306 display connected to I2C (SDA, SCL pins)
#define OLED_RESET -1   //   QT-PY / XIAO
Adafruit_SH1106G LCD = Adafruit_SH1106G(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

enum DISP {HOME, COOKING, PAUSED_, STOPPED_, STANDINGBY};
DISP currentScreen = HOME;


void check_heater(uint32_t now_now_);
void check_buzzer();
void button_scan();
void update_display();
void shortPressAction();
void longPressAction();
void beep(uint8_t times, uint8_t delay_setting);

//  SINGLE BUTTONS MANAGER
struct Button {
  bool state = false;
  unsigned long pressStart = 0;
  bool longHandled = false;
};

// 2 button objects
Button startButton;
Button stopButton;

const unsigned long longPressTime = 2000; // 2 seconds
char BootMessage[150] = "";

uint8_t motor_pin = 6;
uint8_t heating_pin = 12;
uint8_t buzzer = 5;
uint8_t standby_led = 8, started_led = 7;
uint8_t start_btn = A1, stop_btn = A2;

void setup() { delay(100);
     Serial.begin(9600); Serial.println(); Serial.println("Booting...");

    //PERIPHERALS
      pinMode(motor_pin, OUTPUT);  pinMode(heating_pin, OUTPUT); Serial.println("Motor and Heater Initialized!");
    
    //INDICATORS
      pinMode(buzzer, OUTPUT); digitalWrite(buzzer, HIGH); delay(50); digitalWrite(buzzer, LOW); /*beep(1,1);*/ 
      pinMode(standby_led, OUTPUT); digitalWrite(standby_led, HIGH); delay(500);
      pinMode(started_led, OUTPUT); digitalWrite(started_led, HIGH); delay(500); Serial.println("Indicators Initialized!");
    
    //BUTTONS
      pinMode(start_btn, INPUT); pinMode(stop_btn, INPUT); 

      delay(1000);
      Serial.println("Initializing Display...");

      Wire.begin();
      Wire.setClock(100000); // 100 kHz safe, 400kHz -- fast


      uint8_t attempts = 0;
      bool screen_intialized = false;
       // Wire.begin();
      //  Wire.setClock(100000); // set the i2c speed to 100kHz not the default 400kHz Fast Mode

      while(attempts <= 10){
            screen_intialized = LCD.begin(i2c_Address, true); 
            if(screen_intialized) break;
            attempts++; delay(500); 
            Serial.println("OLED Init Failing, Retrying...");
       } 
       
    uint8_t boot_buff_length =  (sizeof(BootMessage)-1); Serial.print("BOOTMESSAGE LENGTH: "); Serial.println(boot_buff_length);
    
    if(!screen_intialized){
      strncpy(BootMessage, "OLED Adafruit_SH1106G allocation failed!!!", boot_buff_length);
      Serial.println(BootMessage);
    } 
  else {
        LCD.display(); delay(1000);
        LCD.clearDisplay();
        LCD.setTextSize(1); LCD.setTextColor(SH110X_WHITE); 
        LCD.setFont(&FreeMono12pt7b);
        LCD.setCursor(12, 30); LCD.print("ANGEL UGALI MIXER"); 
        LCD.display(); // FreeSerifBold24pt7b
       Serial.println("Done Initializing Display!");
  }

    Serial.println("Done Booting!");
    //beep(3,1); // 3 short beeps
}

uint32_t now_now = 0;

uint32_t last_button_scan = 0;
uint32_t last_heater_check = 0;
uint32_t last_buzzer_check = 0;

void loop() {
    now_now = millis();

    if(now_now - last_button_scan >= 100) { // 10x per second
        button_scan();
        last_button_scan = now_now;
    }

    if(now_now - last_heater_check >= 1000) { // per second
        check_heater(now_now);
        update_display();
        last_heater_check = now_now;
    }

    if(now_now - last_buzzer_check >= 10) { // 100x per second
        check_buzzer();
        last_buzzer_check = now_now;
    }
}


enum CookingState { IDLE, RUNNING, PAUSED, STOPPED };
CookingState state = IDLE;

uint32_t cooking_duration = 0;

bool start_cooking = false;
uint32_t cooking_start_time = 0;
uint32_t pause_start_time = 0;

const uint32_t PAUSE_TIME = 5 * 60 * 1000UL;   // 5 minutes
const uint32_t PAUSE_DURATION = 5 * 1000UL;    // 5 seconds
const uint32_t STOP_TIME = 11 * 60 * 1000UL;   // 11 minutes

// LED blink variables
uint32_t last_blink_time = 0;
bool led_on = false;

void check_heater(uint32_t now_now_) {
  switch (state) {
    case IDLE: {
      if (start_cooking) {
        state = RUNNING;
        cooking_start_time = now_now_;
        digitalWrite(motor_pin, HIGH);        digitalWrite(heating_pin, HIGH);
        digitalWrite(standby_led, LOW);        digitalWrite(started_led, HIGH);
        //tone(buzzer_pin, 1000, 200);  // short beep
        beep(1,1); // short beep
        currentScreen = HOME;
      }
      break;
    }

    case RUNNING: {
      if (!start_cooking) {  // manual stop
        state = IDLE;
        digitalWrite(motor_pin, LOW);  digitalWrite(heating_pin, LOW);
        digitalWrite(standby_led, HIGH);  digitalWrite(started_led, LOW);
      }
      else {
            cooking_duration = now_now_ - cooking_start_time;

        if (cooking_duration >= STOP_TIME) {
          state = STOPPED;
          digitalWrite(motor_pin, LOW);   digitalWrite(heating_pin, LOW);
          digitalWrite(standby_led, HIGH);       digitalWrite(started_led, LOW);
          //tone(buzzer_pin, 1000, 1000);  // long beep
          beep(2, 2);
        }
        else if (cooking_duration >= PAUSE_TIME && cooking_duration < PAUSE_TIME + PAUSE_DURATION) {
          state = PAUSED;
          pause_start_time = now_now_;
          digitalWrite(motor_pin, LOW); digitalWrite(heating_pin, LOW);
          digitalWrite(started_led, LOW); // turn off while pausing
          //tone(buzzer_pin, 1500, 200);    // short beep at pause
          beep(1,1);
        }
        currentScreen = COOKING;
      }
      break;
    }

    case PAUSED: {
      // Blink LED while paused
      if (now_now_ - last_blink_time >= 500) { // 0.5s toggle
        last_blink_time = now_now_;
        led_on = !led_on;
        digitalWrite(started_led, led_on ? HIGH : LOW);
      }

      if (now_now_ - pause_start_time >= PAUSE_DURATION) {
        state = RUNNING;
        digitalWrite(motor_pin, HIGH); digitalWrite(heating_pin, HIGH);
        digitalWrite(started_led, HIGH);
        //tone(buzzer_pin, 1200, 200);  // beep at resume
        beep(1,1);
      }
      currentScreen = PAUSED_;
      break;
    }

    case STOPPED:
      // Stay stopped until reset
      currentScreen = STOPPED_;
      break;
  }
}


bool buzzer_ON = false;
uint32_t buzzing_started = 0;
uint8_t beep_count = 0;
uint8_t beep_delay = 0;

void beep(uint8_t times, uint8_t delay_setting) {
  if (times == 0) return;
  beep_count = times;
  beep_delay = delay_setting;
  buzzing_started = now_now;
  buzzer_ON = true;
  digitalWrite(buzzer, HIGH);
}

void check_buzzer() {
  if (!buzzer_ON && beep_count == 0) return;

  uint32_t elapsed_time = now_now - buzzing_started;

  if (buzzer_ON) {
    uint32_t duration = (beep_delay <= 1) ? 50 : 100;  // ON time
    if (elapsed_time >= duration) {
      digitalWrite(buzzer, LOW);
      buzzer_ON = false;
      buzzing_started = now_now;
    }
  } else {
    uint32_t gap = (beep_delay <= 1) ? 50 : 150;  // OFF time
    if (elapsed_time >= gap && beep_count > 0) {
      digitalWrite(buzzer, HIGH);
      buzzer_ON = true;
      buzzing_started = now_now;
      beep_count--;
    }
  }
}
char time_buf[20] = "";
void printTime(uint32_t ms) {
  uint32_t seconds = ms / 1000;
  uint32_t minutes = seconds / 60;
  seconds %= 60;
  char buf[10];
  sprintf(time_buf, "%02lu:%02lu", minutes, seconds);
  //LCD.print(time_buf);
}



void update_display(){

  switch(currentScreen){
    case HOME: {
        LCD.clearDisplay();
        LCD.setTextSize(1); LCD.setTextColor(SH110X_WHITE); 
        LCD.setFont(&FreeSans9pt7b);
        
        LCD.setCursor(12, 14); LCD.print("ANGEL UGALI MIXER"); 
        
        LCD.setFont(&FreeMono12pt7b); // FreeSerifBold24pt7b
        LCD.setCursor(32, 50);  LCD.println("Ready to Cook");
        
        LCD.display(); 
      break;
    }

    case COOKING: {
        LCD.clearDisplay();
        LCD.setTextSize(1); LCD.setTextColor(SH110X_WHITE); 
        LCD.setFont(&FreeSans9pt7b);
          
        LCD.setCursor(12, 14); LCD.print("NOW COOKING...");

        LCD.setFont(&FreeMono12pt7b); // FreeSerifBold24pt7b
        LCD.setCursor(32, 45);  LCD.println(cooking_duration/1000); // or format it into Min:Sec

              if(now_now <= 1*60*60) { // if has been ON for an HR
                LCD.setFont(); LCD.setTextSize(1); LCD.setCursor(110,50); LCD.print(now_now/1000);
              }
        break;
    }

    case PAUSED_: {
        LCD.clearDisplay();
        LCD.setTextSize(1); LCD.setTextColor(SH110X_WHITE); 
        LCD.setFont(&FreeSans9pt7b);
          
        LCD.setCursor(12, 14); LCD.print("COOKING PAUSED!");

        LCD.setFont(&FreeMono12pt7b); // FreeSerifBold24pt7b
        LCD.setCursor(32, 45);  LCD.println(cooking_duration/1000); // or format it into Min:Sec

          break;
    }

    case STOPPED_: {
          LCD.clearDisplay();
          LCD.setTextSize(1); LCD.setTextColor(SH110X_WHITE); 
          LCD.setFont(&FreeSans9pt7b);
          
          LCD.setCursor(12, 14); LCD.print("ANGEL UGALI MIXER"); 
          
          LCD.setFont(&FreeSansBold12pt7b); // FreeSerifBold24pt7b
            
          LCD.setCursor(12, 45); LCD.print("COOKING STOPPED!");
      break;
    }

  } // end of switch

}

void startShortPress();
void startLongPress();
void handleButton(Button &btn, bool pressed, void (*shortAction)(), void (*longAction)());


void handleButton(Button &btn, bool pressed, void (*shortAction)(), void (*longAction)()) {
  if (pressed && !btn.state) {
    // Just pressed
    btn.pressStart = now_now;
    btn.longHandled = false;
    btn.state = true;
  } 
  else if (!pressed && btn.state) {
    // Just released
    unsigned long duration = now_now - btn.pressStart;
    if (duration < longPressTime) {
      shortAction();
    }
    btn.state = false;
  } 
  else if (pressed && btn.state && !btn.longHandled) {
    // Still holding
    if (now_now - btn.pressStart >= longPressTime) {
      longAction();
      btn.longHandled = true;
    }
  }
}

void button_scan() {
  handleButton(startButton, digitalRead(start_btn), startShortPress, startLongPress);
  handleButton(stopButton,  digitalRead(stop_btn),  stopShortPress,  stopLongPress);
}

void startShortPress() {
  Serial.println("Start button short press → cooking ON");
  start_cooking = true;
  beep(1,1);
  check_heater(now_now);
}

void startLongPress() {
  Serial.println("Start button long press → force stop");
  start_cooking = false;
  beep(2,2);
  check_heater(now_now);
}

void stopShortPress() {
  Serial.println("Stop button short press → cooking OFF");
  start_cooking = false;
  beep(1,1);
  check_heater(now_now);
}

void stopLongPress() {
  Serial.println("Stop button long press → maybe reset?");
  start_cooking = false;
  beep(3,1);
  check_heater(now_now);
}





