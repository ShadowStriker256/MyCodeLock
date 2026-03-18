#include <Wire.h>
#include <LCD_1602_RUS.h>
#include <Keypad.h>
#include <Vector.h>
#include <Servo.h>
#include <EEPROM.h>

LCD_1602_RUS lcd(0x27, 16, 2);

const int SERVO_PIN = 10;
const int SERVO_CLOSED_POS = 0;
const int SERVO_OPENED_POS = 90;
const unsigned long DOOR_CLOSE_DELAY = 3000;
Servo doorServo;
unsigned long doorOpenTime = 0;
bool doorIsOpen = false;

const int ELEMENT_COUNT_MAX = 16;
char storage_array[ELEMENT_COUNT_MAX];
char storage_array2[ELEMENT_COUNT_MAX];
Vector<char> numbers(storage_array);
Vector<char> Password(storage_array2);
bool flag_enter_password = false;
int flag_correct_password = 0;

bool system_logs_enabled = false;
unsigned long last_log_access = 0;
const unsigned long LOG_TIMEOUT = 10000;
int log_entries_count = 0;
const int MAX_LOG_ENTRIES = 10;

struct LogEntry {
  String date_time;
  String result;
};
LogEntry log_entries[MAX_LOG_ENTRIES];

int current_day = 1;
int current_month = 1;
int current_year = 2025;
int current_hour = 0;
int current_minute = 0;
int current_second = 0;
unsigned long last_time_update = 0;
bool time_initialized = false;

enum TimeSetupMode {
  SETUP_DAY,
  SETUP_MONTH,
  SETUP_YEAR,
  SETUP_HOUR,
  SETUP_MINUTE,
  SETUP_COMPLETE
};
TimeSetupMode setup_mode = SETUP_DAY;
String setup_buffer = "";
bool setup_active = true;

const byte ROWS = 4;
const byte COLS = 4;

char hexaKeys[ROWS][COLS] = {
  {'1','2','3','A'},
  {'4','5','6','B'},
  {'7','8','9','C'},
  {'*','0','#','D'}
};

byte rowPins[ROWS] = {9, 6, 7, 8};
byte colPins[COLS] = {5, 3, 4, 2};

Keypad customKeypad = Keypad(makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS);

unsigned int hashPassword(const char* pass, int len) {
  unsigned int hash = 5381;
  for(int i = 0; i < len; i++) {
    hash = ((hash << 5) + hash) + pass[i];
  }
  return hash;
}

void savePasswordToEEPROM(const char* pass, int len) {
  unsigned int hash = hashPassword(pass, len);
  EEPROM.put(0, hash);
  EEPROM.write(4, len);
  for(int i = 0; i < len; i++) {
    EEPROM.write(5 + i, pass[i]);
  }
}

void loadPasswordFromEEPROM() {
  Password.clear();
  int len = EEPROM.read(4);
  if(len > 0 && len <= ELEMENT_COUNT_MAX) {
    for(int i = 0; i < len; i++) {
      Password.push_back(EEPROM.read(5 + i));
    }
  }
}

bool verifyPassword(const char* inputPass, int inputLen) {
  unsigned int storedHash;
  EEPROM.get(0, storedHash);
  unsigned int inputHash = hashPassword(inputPass, inputLen);
  return storedHash == inputHash;
}

void controlDoor(bool openDoor) {
  if (openDoor) {
    doorServo.write(SERVO_OPENED_POS);
    doorIsOpen = true;
    doorOpenTime = millis();
  } else {
    doorServo.write(SERVO_CLOSED_POS);
    doorIsOpen = false;
  }
}

void checkDoorTimer() {
  if (doorIsOpen && (millis() - doorOpenTime >= DOOR_CLOSE_DELAY)) {
    controlDoor(false);
  }
}

void updateTime() {
  if (!time_initialized) return;
  
  unsigned long current_time = millis();
  if (current_time - last_time_update >= 1000) {
    last_time_update = current_time;
    current_second++;
    
    if (current_second >= 60) {
      current_second = 0;
      current_minute++;
      
      if (current_minute >= 60) {
        current_minute = 0;
        current_hour++;
        
        if (current_hour >= 24) {
          current_hour = 0;
          current_day++;
          
          if (current_day > 30) {
            current_day = 1;
            current_month++;
            
            if (current_month > 12) {
              current_month = 1;
              current_year++;
            }
          }
        }
      }
    }
  }
}

String getCurrentDateTime() {
  if (!time_initialized) {
    return "00.00.0000 00:00";
  }
  
  String date_time = "";
  if (current_day < 10) date_time += "0";
  date_time += String(current_day) + ".";
  if (current_month < 10) date_time += "0";
  date_time += String(current_month) + ".";
  date_time += String(current_year) + " ";
  
  if (current_hour < 10) date_time += "0";
  date_time += String(current_hour) + ":";
  if (current_minute < 10) date_time += "0";
  date_time += String(current_minute);
  
  return date_time;
}

void displayTimeSetup() {
  lcd.clear();
  lcd.setCursor(0,0);
  
  switch(setup_mode) {
    case SETUP_DAY:
      lcd.print("День(1-30)");
      lcd.setCursor(0,1);
      lcd.print("> " + setup_buffer + "_");
      break;
    case SETUP_MONTH:
      lcd.print("Месяц(1-12)");
      lcd.setCursor(0,1);
      lcd.print("> " + setup_buffer + "_");
      break;
    case SETUP_YEAR:
      lcd.print("Год");
      lcd.setCursor(0,1);
      lcd.print("> " + setup_buffer + "_");
      break;
    case SETUP_HOUR:
      lcd.print("Час(0-23)");
      lcd.setCursor(0,1);
      lcd.print("> " + setup_buffer + "_");
      break;
    case SETUP_MINUTE:
      lcd.print("Минуты");
      lcd.setCursor(0,1);
      lcd.print("> " + setup_buffer + "_");
      break;
  }
}

void processTimeSetup(char key) {
  if (key == '#') {
    int value = setup_buffer.toInt();
    
    switch(setup_mode) {
      case SETUP_DAY:
        if (value >= 1 && value <= 30) {
          current_day = value;
          setup_mode = SETUP_MONTH;
          setup_buffer = "";
        }
        break;
      case SETUP_MONTH:
        if (value >= 1 && value <= 12) {
          current_month = value;
          setup_mode = SETUP_YEAR;
          setup_buffer = "";
        }
        break;
      case SETUP_YEAR:
        if (value >= 2000 && value <= 2100) {
          current_year = value;
          setup_mode = SETUP_HOUR;
          setup_buffer = "";
        }
        break;
      case SETUP_HOUR:
        if (value >= 0 && value <= 23) {
          current_hour = value;
          setup_mode = SETUP_MINUTE;
          setup_buffer = "";
        }
        break;
      case SETUP_MINUTE:
        if (value >= 0 && value <= 59) {
          current_minute = value;
          current_second = 0;
          time_initialized = true;
          last_time_update = millis();
          setup_active = false;
          
          lcd.clear();
          lcd.setCursor(0,0);
          lcd.print("Время готово");
          delay(2000);
          lcd.clear();
          lcd.setCursor(0,0);
          lcd.print("Введите пароль");
        }
        break;
    }
  } else if (key == '*') {
    if (setup_buffer.length() > 0) {
      setup_buffer.remove(setup_buffer.length() - 1);
    }
  } else if (key >= '0' && key <= '9') {
    if (setup_buffer.length() < 4) {
      setup_buffer += key;
    }
  }
}

void addLogEntry(String result) {
  if (log_entries_count >= MAX_LOG_ENTRIES) {
    for (int i = 0; i < MAX_LOG_ENTRIES - 1; i++) {
      log_entries[i] = log_entries[i + 1];
    }
    log_entries_count = MAX_LOG_ENTRIES - 1;
  }
  
  log_entries[log_entries_count].date_time = getCurrentDateTime();
  log_entries[log_entries_count].result = result;
  log_entries_count++;
  
  Serial.print("LOG: ");
  Serial.print(log_entries[log_entries_count-1].date_time);
  Serial.print(" - ");
  Serial.println(log_entries[log_entries_count-1].result);
}

void displayLogs() {
  if (log_entries_count == 0) {
    lcd.clear();
    lcd.setCursor(0,0);
    lcd.print("Нет записей");
    lcd.setCursor(0,1);
    lcd.print("# - выход");
    return;
  }
  
  static int current_log_index = 0;
  unsigned long last_change_time = millis();
  
  while (system_logs_enabled) {
    lcd.clear();
    
    lcd.setCursor(0,0);
    String date_display = log_entries[current_log_index].date_time;
    if (date_display.length() > 16) {
      date_display = date_display.substring(0, 16);
    }
    lcd.print(date_display);
    
    lcd.setCursor(0,1);
    String result_display = log_entries[current_log_index].result;
    if (result_display.length() > 16) {
      result_display = result_display.substring(0, 16);
    }
    lcd.print(result_display);
    
    unsigned long start_time = millis();
    bool exit_requested = false;
    
    while (millis() - start_time < 3000 && !exit_requested) {
      char key = customKeypad.getKey();
      if (key == '#') {
        exit_requested = true;
        system_logs_enabled = false;
        controlDoor(false);
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Выход");
        lcd.setCursor(0,1);
        lcd.print("Введите пароль");
        delay(1000);
        return;
      }
    }
    
    current_log_index = (current_log_index + 1) % log_entries_count;
    
    if (millis() - last_log_access > LOG_TIMEOUT) {
      system_logs_enabled = false;
      controlDoor(false);
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Логи готовы");
      delay(2000);
      lcd.clear();
      lcd.setCursor(0,0);
      lcd.print("Введите пароль");
      return;
    }
  }
}

void exitLogsMode() {
  system_logs_enabled = false;
  controlDoor(false);
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Выход");
  lcd.setCursor(0,1);
  lcd.print("Введите пароль");
  delay(1000);
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Введите пароль");
}

void displayNumbersScreen() {
  lcd.clear();
  lcd.setCursor(0,0);
  for(int i=0; i < numbers.size(); i++){
    lcd.setCursor(i,0);
    lcd.print(numbers[i]);
  }
  
  lcd.setCursor(0,1);
  lcd.print("# - ввод");
}

void processSerialCommands() {
  if (Serial.available()) {
    String command = Serial.readStringUntil('\n');
    command.trim();
    
    if (command == "OPEN_DOOR") {
      controlDoor(true);
      Serial.println("DOOR_OPENED");
      addLogEntry("УДАЛЕННО_ОТКР");
    }
    else if (command == "CLOSE_DOOR") {
      controlDoor(false);
      Serial.println("DOOR_CLOSED");
      addLogEntry("УДАЛЕННО_ЗАКР");
    }
    else if (command == "GET_LOGS") {
      for (int i = 0; i < log_entries_count; i++) {
        Serial.print(log_entries[i].date_time);
        Serial.print(" - ");
        Serial.println(log_entries[i].result);
      }
      Serial.println("END_LOGS");
    }
    else if (command == "PING") {
      Serial.println("PONG");
    }
    else if (command == "GET_STATUS") {
      Serial.print("DOOR_STATUS:");
      Serial.println(doorIsOpen ? "OPEN" : "CLOSED");
    }
    else if (command == "GET_TIME") {
      Serial.println(getCurrentDateTime());
    }
  }
}

void setup()
{
  lcd.init();
  lcd.backlight();
  Serial.begin(9600);
  
  doorServo.attach(SERVO_PIN);
  controlDoor(false);
  
  loadPasswordFromEEPROM();
  
  if(Password.size() == 0) {
    const char* defaultPassword = "1703A11";
    int len = strlen(defaultPassword);
    savePasswordToEEPROM(defaultPassword, len);
    loadPasswordFromEEPROM();
  }
  
  lcd.clear();
  lcd.setCursor(0,0);
  lcd.print("Введите время");
  delay(2000);
}

void loop()
{
  processSerialCommands();
  
  if (setup_active) {
    char key = customKeypad.getKey();
    if (key) {
      processTimeSetup(key);
    }
    displayTimeSetup();
    delay(50);
    return;
  }
  
  updateTime();
  
  if (doorIsOpen) {
    checkDoorTimer();
  }
  
  char customKey = customKeypad.getKey();
  
  if (system_logs_enabled) {
    if (millis() - last_log_access > LOG_TIMEOUT) {
      exitLogsMode();
    } else {
      if (customKey) {
        if (customKey == 'C') {
          displayLogs();
          last_log_access = millis();
        } else if (customKey == '#') {
          exitLogsMode();
        }
      }
    }
    return;
  }

  if(customKey){
    if (customKey != '#'){
      if(numbers.size() < ELEMENT_COUNT_MAX) {
        numbers.push_back(customKey);
      }
    } else {
      char inputPass[ELEMENT_COUNT_MAX];
      for(int i=0; i < numbers.size(); i++){
        inputPass[i] = numbers[i];
      }
      
      if(verifyPassword(inputPass, numbers.size())){
        flag_correct_password = 0;
      } else {
        flag_correct_password = 1;
      }
      
      if(flag_correct_password==0){
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("ВЕРНО");
        lcd.setCursor(0,1);
        lcd.print("Дверь открыта");
        
        controlDoor(true);
        addLogEntry("ВЕРНО");
        system_logs_enabled = true;
        last_log_access = millis();
        
        delay(1000);
        lcd.clear();
        lcd.setCursor(0,1);
        lcd.print("C - логи");
        delay(2000);
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("# - выход");
        delay(1000);
        
        numbers.clear();
        flag_correct_password=0;
      } else {
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("НЕВЕРНО");
        
        addLogEntry("НЕВЕРНО");
        
        delay(1000);
        lcd.clear();
        lcd.setCursor(0,0);
        lcd.print("Введите пароль");
        numbers.clear();
        flag_correct_password=0;
      }
    }     
  }
  
  displayNumbersScreen();
  delay(50);
}