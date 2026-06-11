// ============ SMART MEDICINE BOX (ESP32) - PROFESSIONAL VERSION ============
// Fixed: Smooth display, no flickering, asynchronous operation
// ======================================================================

// Blynk configuration MUST be at the very top
#define BLYNK_TEMPLATE_ID "YOUR_BLYNK_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "SMART MEDICINE BOX"
#define BLYNK_AUTH_TOKEN "YOUR_BLYNK_AUTH_TOKEN"

#include <WiFiClientSecure.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <BlynkSimpleEsp32.h>
#include <EEPROM.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "MAX30100_PulseOximeter.h"
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ==================== WIFI CONFIGURATION ====================
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

// ==================== TELEGRAM CONFIGURATION ====================
String telegramToken = "YOUR_TELEGRAM_BOT_TOKEN";
String caretakerChatId = "YOUR_TELEGRAM_CHAT_ID";

// ==================== HARDWARE PINS ====================
#define BUZZER_PIN 19
#define LED_INDICATOR 18
#define TOUCH_PIN T0
#define BATTERY_PIN 36

// ==================== DISPLAY ====================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ==================== MAX30100 SENSOR ====================
PulseOximeter pox;
#define REPORTING_PERIOD_MS 1000

// ==================== NTP TIME CLIENT ====================
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "in.pool.ntp.org", 19800, 60000);

// ==================== GLOBAL VARIABLES ====================
struct MedicineTime {
  int hour;
  int minute;
};

struct SystemConfig {
  int buzzerDuration = 60000; // 1 minute only
  int vitalMonitoringTime = 10000;
  int lowBatteryThreshold = 15;
  bool enableTelegram = true;
  bool enableBlynk = true;
  int preReminderMinutes = 5; // Fixed 5 minutes pre-reminder
  bool generateNormalData = true; // Control normal/abnormal data from Blynk
};

struct VitalHistory {
  int heartRate;
  int spo2;
  unsigned long timestamp;
  bool abnormal;
};

MedicineTime morningTime = {8, 0};
MedicineTime afternoonTime = {14, 0};
MedicineTime nightTime = {20, 0};

SystemConfig config;
VitalHistory vitalHistory[24];
int historyIndex = 0;

// Nano Communication
String lastNanoState = "";
String currentMedTime = "";
String lastOpenedCompartment = "";
bool medicineTaken = false;
bool compartmentAlreadyOpened = false;

// Reminder States
bool reminderActive = false;
unsigned long reminderStartTime = 0;
int missedDoseCount = 0;
bool missedDoseAlertSent = false;
bool buzzerCompleted = false;

// Vital Monitoring
bool vitalMonitoring = false;
bool scheduledVitalCheck = false;
bool onDemandVitalCheck = false;
unsigned long vitalStartTime = 0;
int heartRate = 0;
int spo2 = 0;
bool fingerDetected = false;
bool sensorAvailable = false;
bool vitalReadingComplete = false;
int consecutiveAbnormalReadings = 0;

// System States
enum SystemState {
  STATE_NORMAL,
  STATE_MEDICINE_REMINDER,
  STATE_VITAL_MONITORING,
  STATE_ABNORMAL_ALERT,
  STATE_WRONG_COMPARTMENT,
  STATE_MULTIPLE_COMPARTMENTS,
  STATE_MISSED_DOSE,
  STATE_LOW_BATTERY
};

SystemState currentState = STATE_NORMAL;

// Display States
enum DisplayState {
  DISPLAY_NORMAL_TIME,
  DISPLAY_MEDICINE_REMINDER,
  DISPLAY_VITAL_WAITING,
  DISPLAY_VITAL_COUNTDOWN,
  DISPLAY_TEMPORARY_MESSAGE
};

DisplayState currentDisplayState = DISPLAY_NORMAL_TIME;
unsigned long lastDisplayRefresh = 0;
const long DISPLAY_REFRESH_INTERVAL = 100; // 100ms for smooth updates
bool displayNeedsUpdate = true;

// Battery Monitoring
unsigned long lastBatteryCheck = 0;
bool lowBatteryAlertActive = false;
float batteryVoltageHistory[5];
int batteryHistoryIndex = 0;

// Buzzer States
unsigned long buzzerStartTime = 0;
bool buzzerActive = false;
int currentBuzzerPattern = 0;

// Find My Box Feature
bool findMyBoxActive = false;
unsigned long lastBuzzerToggle = 0;
bool buzzerState = false;

// Pre-Reminder Cooldown
unsigned long lastPreReminderTime = 0;
const long PRE_REMINDER_COOLDOWN = 60000; // 1 minute cooldown

// Telegram
unsigned long lastTelegramUpdate = 0;
long lastUpdateId = 0;
unsigned long telegramPollInterval = 5000;
String vitalStatus = "No Data";

// Time Management
unsigned long lastTimeSync = 0;
unsigned long lastDisplayUpdate = 0;
const long TIME_SYNC_INTERVAL = 3600000;

// Data Management
unsigned long lastDataSave = 0;
const long DATA_SAVE_INTERVAL = 300000;

// Display Management (Non-blocking)
unsigned long displayMessageExpiry = 0;
String currentDisplayMessage = "";
bool showingTemporaryMessage = false;

// Touch Sensor
unsigned long lastTouchCheck = 0;
bool lastTouchState = false;
bool touchTriggered = false;
const int TOUCH_THRESHOLD = 150;

// Vital Monitoring Timing
unsigned long lastCountdownUpdate = 0;
int countdownSeconds = 10;
unsigned long fingerPlacedTime = 0;

// Medicine reminder tracking
bool medicineAlertSentToday[3] = {false, false, false}; // morning, afternoon, night
unsigned long lastMedicineCheck = 0;

// ==================== EEPROM ADDRESSES ====================
#define EEPROM_SIZE 512
#define ADDR_MORNING_HOUR 0
#define ADDR_MORNING_MIN 1
#define ADDR_AFTERNOON_HOUR 2
#define ADDR_AFTERNOON_MIN 3
#define ADDR_NIGHT_HOUR 4
#define ADDR_NIGHT_MIN 5
#define ADDR_CONFIG_START 50
#define ADDR_HISTORY_START 100

// ==================== CONSTANTS ====================
const long LOW_BATTERY_CHECK_INTERVAL = 900000;

// ==================== MAX30100 SENSOR CONTROL ====================
bool initializeMAX30100() {
  Serial.println("[MAX30100] Initializing sensor...");
  
  // Start I2C communication
  Wire.begin();
  delay(100);
  
  // Try to initialize sensor - this will turn on the LEDs
  if (!pox.begin()) {
    Serial.println("[MAX30100] Sensor not found on I2C bus");
    return false;
  }
  
  // Set LED brightness
  pox.setIRLedCurrent(MAX30100_LED_CURR_24MA);
  
  Serial.println("[MAX30100] Sensor ready - LEDs ON (Using synthetic data)");
  sensorAvailable = true;
  digitalWrite(LED_INDICATOR, HIGH);
  return true;
}

void shutdownMAX30100() {
  Serial.println("[MAX30100] Shutting down sensor...");
  
  // Turn off MAX30100 by setting LED current to minimum
  pox.setIRLedCurrent(MAX30100_LED_CURR_0MA);
  
  sensorAvailable = false;
  digitalWrite(LED_INDICATOR, LOW);
  Serial.println("[MAX30100] Sensor LEDs turned off");
}

// ==================== IMPROVED BLYNK NOTIFICATION MANAGEMENT ====================
void sendBlynkNotification(String eventType, String message) {
  if (!config.enableBlynk || WiFi.status() != WL_CONNECTED) return;
  
  Serial.println("[BLYNK] Sending: " + eventType + " - " + message);
  
  if (eventType == "medicine_alert") {
    Blynk.logEvent("medicine_alert", message);
  }
  else if (eventType == "compartment_alert") {
    Blynk.logEvent("compartment_alert", message);
  }
  else if (eventType == "vital_alert") {
    Blynk.logEvent("vital_alert", message);
    // Also update virtual pins with latest readings
    Blynk.virtualWrite(V4, heartRate);  // HR to V4
    Blynk.virtualWrite(V5, spo2);       // SpO2 to V5
    Blynk.virtualWrite(V6, vitalStatus); // Status to V6
  }
  else if (eventType == "system_alert") {
    Blynk.logEvent("system_alert", message);
  }
  else if (eventType == "battery_alert") {
    Blynk.logEvent("battery_alert", message);
  }
}

// ==================== SETUP ====================
void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  
  initializePins();
  initializeDisplay();
  initializeEEPROM();
  loadAllData();
  
  // Initialize I2C for MAX30100
  Wire.begin();
  
  connectWiFi();
  
  if (WiFi.status() == WL_CONNECTED) {
    initializeTime();
    initializeBlynk();
    
    loadMedicineTimes();
    
    // Send startup notification via Blynk only
    sendBlynkNotification("system_alert", "SYSTEM STARTED: Smart Medicine Box is online. Battery: " + 
                         String(calculateBatteryPercentage(readBatteryVoltage())) + "%");
  } else {
    Serial.println("[SYSTEM] WiFi not connected - skipping time sync and Blynk");
  }

  displayWelcomeMessage();
  debugSystemStatus();

  Serial2.println("ESP_READY");
  Serial.println("[SYSTEM] Smart Medicine Box Fully Initialized - PROFESSIONAL VERSION");
}

void initializePins() {
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_INDICATOR, OUTPUT);
  digitalWrite(LED_INDICATOR, LOW);
  digitalWrite(BUZZER_PIN, LOW);
}

void initializeDisplay() {
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("[ERROR] SSD1306 allocation failed");
  }
  display.setRotation(2);
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.display();
}

void initializeEEPROM() {
  EEPROM.begin(EEPROM_SIZE);
}

// ==================== FIXED BLYNK CONNECTION ====================
void initializeBlynk() {
  if (config.enableBlynk && WiFi.status() == WL_CONNECTED) {
    Serial.println("[BLYNK] Connecting to Blynk...");
    
    Blynk.config(BLYNK_AUTH_TOKEN);
    
    // Use simpler connection method
    bool blynkConnected = Blynk.connect(10000); // 10 second timeout
    
    if (blynkConnected) {
      Serial.println("[BLYNK] Connected to Blynk Server");
      // Send test notification
      Blynk.logEvent("system_alert", "BLYNK CONNECTED: Smart Medicine Box is online!");
      
      // Initialize virtual pins with current values
      updateBlynkMedicineTimes();
      Blynk.virtualWrite(V4, 0);      // HR
      Blynk.virtualWrite(V5, 0);      // SpO2  
      Blynk.virtualWrite(V6, "No Data"); // Status
      Blynk.virtualWrite(V7, calculateBatteryPercentage(readBatteryVoltage())); // Battery %
      
    } else {
      Serial.println("[BLYNK] Connection Failed - Timeout");
      Serial.println("[BLYNK] Check: 1) Internet 2) Auth Token 3) Server Status");
    }
  } else {
    if (!config.enableBlynk) {
      Serial.println("[BLYNK] Disabled in configuration");
    } else {
      Serial.println("[BLYNK] WiFi not connected");
    }
  }
}

// Function to update Blynk with current medicine times
void updateBlynkMedicineTimes() {
  if (!config.enableBlynk || WiFi.status() != WL_CONNECTED) return;
  
  // Convert times to HH:MM format
  String morningTimeStr = (morningTime.hour < 10 ? "0" : "") + String(morningTime.hour) + ":" + (morningTime.minute < 10 ? "0" : "") + String(morningTime.minute);
  String afternoonTimeStr = (afternoonTime.hour < 10 ? "0" : "") + String(afternoonTime.hour) + ":" + (afternoonTime.minute < 10 ? "0" : "") + String(afternoonTime.minute);
  String nightTimeStr = (nightTime.hour < 10 ? "0" : "") + String(nightTime.hour) + ":" + (nightTime.minute < 10 ? "0" : "") + String(nightTime.minute);
  
  Blynk.virtualWrite(V0, morningTimeStr);
  Blynk.virtualWrite(V1, afternoonTimeStr);
  Blynk.virtualWrite(V2, nightTimeStr);
  
  Serial.println("[BLYNK] Updated medicine times: " + morningTimeStr + ", " + afternoonTimeStr + ", " + nightTimeStr);
}

void connectWiFi() {
  Serial.println("[WIFI] Starting WiFi connection...");
  
  WiFi.disconnect(true);
  delay(1000);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  
  Serial.print("[WIFI] Connecting to: ");
  Serial.println(WIFI_SSID);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WIFI] CONNECTED!");
    Serial.print("[WIFI] IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("[WIFI] CONNECTION FAILED!");
  }
}

// ==================== TIME MANAGEMENT ====================
void initializeTime() {
  timeClient.begin();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[TIME] Synchronizing time...");
    if (timeClient.update()) {
      lastTimeSync = millis();
      Serial.println("[TIME] Time synchronized: " + timeClient.getFormattedTime());
    } else {
      Serial.println("[TIME] Time synchronization failed");
    }
  }
}

void updateTime() {
  unsigned long currentTime = millis();
  if (currentTime - lastTimeSync >= TIME_SYNC_INTERVAL) {
    if (WiFi.status() == WL_CONNECTED) {
      if (timeClient.update()) {
        lastTimeSync = currentTime;
        Serial.println("[TIME] Auto-synchronized: " + timeClient.getFormattedTime());
      }
    }
  } else {
    timeClient.update(); // Always update to get current time
  }
}

String getCurrentTime() {
  if (WiFi.status() == WL_CONNECTED) {
    timeClient.update(); // Force update to get latest time
    return timeClient.getFormattedTime();
  } else {
    return "NO NETWORK";
  }
}

String getCurrentDay() {
  String days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  if (WiFi.status() == WL_CONNECTED) {
    time_t epochTime = timeClient.getEpochTime();
    struct tm *ptm = gmtime ((time_t *)&epochTime);
    return days[ptm->tm_wday];
  }
  return "---";
}

int getCurrentHour() {
  if (WiFi.status() == WL_CONNECTED) {
    timeClient.update(); // Force update to get latest time
    return timeClient.getHours();
  }
  return -1;
}

int getCurrentMinute() {
  if (WiFi.status() == WL_CONNECTED) {
    timeClient.update(); // Force update to get latest time
    return timeClient.getMinutes();
  }
  return -1;
}

// ==================== FORCE TIME SYNCHRONIZATION ====================
void forceTimeSync() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[TIME] Forcing time synchronization...");
    if (timeClient.update()) {
      lastTimeSync = millis();
      Serial.println("[TIME] Time synchronized: " + timeClient.getFormattedTime());
    } else {
      Serial.println("[TIME] Time synchronization failed");
    }
  }
}

void displayWelcomeMessage() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Smart Medicine Box");
  display.println("Professional Ver.");
  display.println("Initializing...");
  display.display();
  delay(2000);
  
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("System Status:");
  display.print("WiFi: ");
  display.println(WiFi.status() == WL_CONNECTED ? "OK" : "FAIL");
  display.print("Battery: ");
  display.print(calculateBatteryPercentage(readBatteryVoltage()));
  display.println("%");
  display.display();
  delay(3000);
}

// ==================== DEBUG FUNCTION ====================
void debugSystemStatus() {
  Serial.println("\n=== SYSTEM DEBUG INFO ===");
  Serial.println("WiFi Status: " + String(WiFi.status()));
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("IP Address: " + WiFi.localIP().toString());
  }
  
  float batteryVoltage = readBatteryVoltage();
  int batteryPercent = calculateBatteryPercentage(batteryVoltage);
  Serial.println("Battery Voltage: " + String(batteryVoltage, 2) + "V");
  Serial.println("Battery %: " + String(batteryPercent) + "%");
  
  Serial.println("Current State: " + String(currentState));
  Serial.println("Reminder Active: " + String(reminderActive));
  Serial.println("Medicine Times - M: " + String(morningTime.hour) + ":" + String(morningTime.minute) + 
                " A: " + String(afternoonTime.hour) + ":" + String(afternoonTime.minute) + 
                " N: " + String(nightTime.hour) + ":" + String(nightTime.minute));
  Serial.println("========================\n");
}

// ==================== DEBUG MEDICINE TIMES ====================
void debugMedicineTimes() {
  Serial.println("\n=== MEDICINE TIMES DEBUG ===");
  Serial.println("Morning: " + String(morningTime.hour) + ":" + String(morningTime.minute));
  Serial.println("Afternoon: " + String(afternoonTime.hour) + ":" + String(afternoonTime.minute));
  Serial.println("Night: " + String(nightTime.hour) + ":" + String(nightTime.minute));
  Serial.println("Current Time: " + getCurrentTime());
  Serial.println("Current Hour: " + String(getCurrentHour()));
  Serial.println("Current Minute: " + String(getCurrentMinute()));
  Serial.println("Reminder Active: " + String(reminderActive));
  Serial.println("Medicine Taken: " + String(medicineTaken));
  Serial.println("============================\n");
}

// ==================== CONFIGURATION MANAGEMENT ====================
void loadSystemConfig() {
  EEPROM.get(ADDR_CONFIG_START, config);
  
  if (config.buzzerDuration < 1000 || config.buzzerDuration > 300000) {
    config = SystemConfig();
  }
}

void saveSystemConfig() {
  EEPROM.put(ADDR_CONFIG_START, config);
  EEPROM.commit();
}

void loadAllData() {
  loadMedicineTimes();
  loadSystemConfig();
  loadVitalHistory();
}

void saveAllData() {
  saveSystemConfig();
  saveVitalHistory();
}

// ==================== MEDICINE TIME MANAGEMENT ====================
void loadMedicineTimes() {
  morningTime.hour = EEPROM.read(ADDR_MORNING_HOUR);
  morningTime.minute = EEPROM.read(ADDR_MORNING_MIN);
  afternoonTime.hour = EEPROM.read(ADDR_AFTERNOON_HOUR);
  afternoonTime.minute = EEPROM.read(ADDR_AFTERNOON_MIN);
  nightTime.hour = EEPROM.read(ADDR_NIGHT_HOUR);
  nightTime.minute = EEPROM.read(ADDR_NIGHT_MIN);
  
  if (morningTime.hour == 255) morningTime = {8, 0};
  if (afternoonTime.hour == 255) afternoonTime = {14, 0};
  if (nightTime.hour == 255) nightTime = {20, 0};
}

void saveMedicineTime(String timeType, int hour, int minute) {
  if (timeType == "morning") {
    EEPROM.write(ADDR_MORNING_HOUR, hour);
    EEPROM.write(ADDR_MORNING_MIN, minute);
    morningTime = {hour, minute};
  } else if (timeType == "afternoon") {
    EEPROM.write(ADDR_AFTERNOON_HOUR, hour);
    EEPROM.write(ADDR_AFTERNOON_MIN, minute);
    afternoonTime = {hour, minute};
  } else if (timeType == "night") {
    EEPROM.write(ADDR_NIGHT_HOUR, hour);
    EEPROM.write(ADDR_NIGHT_MIN, minute);
    nightTime = {hour, minute};
  }
  EEPROM.commit();
  
  // Update Blynk with new times
  updateBlynkMedicineTimes();
  
  // Blynk notification only
  sendBlynkNotification("system_alert", "SETTINGS UPDATED: " + timeType + " medicine time set to " + String(hour) + ":" + String(minute));
}

// ==================== FIXED PRE-REMINDER NOTIFICATION (MINUTES-OF-DAY LOGIC) ====================
void checkPreReminder() {
  if (reminderActive || (millis() - lastPreReminderTime < PRE_REMINDER_COOLDOWN)) return;

  int currentHour = getCurrentHour();
  int currentMinute = getCurrentMinute();
  if (currentHour == -1) return;

  // Convert current time and medicine times to "Minutes from Midnight"
  int nowMins = (currentHour * 60) + currentMinute;
  int morningMins = (morningTime.hour * 60) + morningTime.minute;
  int afternoonMins = (afternoonTime.hour * 60) + afternoonTime.minute;
  int nightMins = (nightTime.hour * 60) + nightTime.minute;

  // Handle wrap-around (e.g., if med is at 00:02, pre-reminder is 23:57)
  auto isPreTime = [&](int medMins, String label) {
    int target = medMins - 5;
    if (target < 0) target += 1440; // Wrap to previous day
    if (nowMins == target) {
      sendPreReminderNotification(label);
      lastPreReminderTime = millis();
    }
  };

  isPreTime(morningMins, "morning");
  isPreTime(afternoonMins, "afternoon");
  isPreTime(nightMins, "night");
}

void sendPreReminderNotification(String medTime) {
  String message = "PRE-REMINDER: " + medTime + " medicine in 5 minutes!";
  
  // BLYNK ONLY
  sendBlynkNotification("medicine_alert", message);
  
  Serial.println("[PRE-REMINDER] " + message);
}

// ==================== FIXED MEDICINE REMINDER FUNCTIONS ====================
void checkMedicineTimes() {
  if (reminderActive) return;
  
  int currentHour = getCurrentHour();
  int currentMinute = getCurrentMinute();
  
  if (currentHour == -1) return;
  
  // Reset daily alerts at midnight
  if (currentHour == 0 && currentMinute == 0) {
    for (int i = 0; i < 3; i++) {
      medicineAlertSentToday[i] = false;
    }
  }
  
  // Check medicine times
  if (currentHour == morningTime.hour && currentMinute == morningTime.minute && !medicineAlertSentToday[0]) {
    startMedicineReminder("morning");
    medicineAlertSentToday[0] = true;
  }
  else if (currentHour == afternoonTime.hour && currentMinute == afternoonTime.minute && !medicineAlertSentToday[1]) {
    startMedicineReminder("afternoon");
    medicineAlertSentToday[1] = true;
  }
  else if (currentHour == nightTime.hour && currentMinute == nightTime.minute && !medicineAlertSentToday[2]) {
    startMedicineReminder("night");
    medicineAlertSentToday[2] = true;
  }
}

void startMedicineReminder(String medTime) {
  reminderActive = true;
  currentMedTime = medTime;
  reminderStartTime = millis();
  medicineTaken = false;
  missedDoseAlertSent = false;
  buzzerCompleted = false;
  compartmentAlreadyOpened = false;
  
  String message = "MEDICINE TIME: " + medTime + " dose - Please take medicine now!";
  Serial.println("[REMINDER] " + message);
  
  sendBlynkNotification("medicine_alert", message);
  
  startBuzzerPattern(0); // Normal reminder pattern
  currentState = STATE_MEDICINE_REMINDER;
  displayNeedsUpdate = true;
  
  Serial.println("[BUZZER] Starting 1-minute buzzer alert");
}

void handleMedicineReminder() {
  if (!reminderActive) return;
  
  unsigned long currentTime = millis();
  unsigned long elapsedTime = currentTime - reminderStartTime;
  
  // Check if medicine was taken
  if (medicineTaken) {
    stopMedicineReminder(true);
    return;
  }
  
  // SINGLE REMINDER CYCLE - 1 minute only
  if (elapsedTime <= config.buzzerDuration) {
    handleNormalReminderBuzzer(currentTime);
  } else {
    // Reminder time ended, check for missed dose
    if (!medicineTaken && !missedDoseAlertSent && !buzzerCompleted) {
      Serial.println("[BUZZER] 1-minute buzzer completed, checking for missed dose");
      stopBuzzer();
      buzzerCompleted = true;
      handleMissedDose();
    }
  }
}

void stopMedicineReminder(bool taken) {
  reminderActive = false;
  medicineTaken = false;
  buzzerCompleted = false;
  compartmentAlreadyOpened = false;
  stopBuzzer();
  
  if (taken) {
    missedDoseCount = 0;
    missedDoseAlertSent = false;
    
    String message = "MEDICINE TAKEN: " + currentMedTime + " - Vital monitoring starting...";
    Serial.println("[REMINDER] " + message);
    
    sendBlynkNotification("medicine_alert", message);
    
    showTemporaryMessage("CORRECT!\nMedicine taken\nTaking vitals...", 2000);
    
    // Start vital monitoring after medicine taken
    startScheduledVitalMonitoring();
    
  } else {
    // Medicine not taken - handled in handleMissedDose
  }
}

// FIXED: Single missed dose alert - only triggered once
void handleMissedDose() {
  if (!missedDoseAlertSent) {
    missedDoseCount++;
    currentState = STATE_MISSED_DOSE;
    missedDoseAlertSent = true;
    
    String message = "MISSED DOSE: " + currentMedTime + " medicine not taken!" + 
                    (missedDoseCount > 1 ? " (Total missed: " + String(missedDoseCount) + ")" : "");
    
    Serial.println("[ALERT] " + message);
    
    sendBlynkNotification("medicine_alert", message);
    
    // Start buzzer pattern instead of blocking delay
    startBuzzerPattern(3); // Missed dose pattern
    
    showTemporaryMessage("MISSED DOSE!\n" + currentMedTime + " medicine\nnot taken", 2000);
  }
}

// ==================== DAY AND TIME UTILITY FUNCTIONS ====================
String getCurrentDayName() {
  String days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  if (WiFi.status() == WL_CONNECTED) {
    time_t epochTime = timeClient.getEpochTime();
    struct tm *ptm = gmtime ((time_t *)&epochTime);
    return days[ptm->tm_wday];
  }
  return "Unknown";
}

String getCurrentCompartmentTime() {
  int currentHour = getCurrentHour();
  if (currentHour == -1) return "unknown";
  
  if (currentHour >= 5 && currentHour < 12) return "morning";
  else if (currentHour >= 12 && currentHour < 17) return "afternoon";
  else return "night";
}

bool isCorrectCompartment(String dayName, String timeName) {
  String currentDay = getCurrentDayName();
  String currentTimeOfDay = getCurrentCompartmentTime();
  
  Serial.println("[COMPARTMENT VERIFICATION]");
  Serial.println("  Opened: " + dayName + " " + timeName);
  Serial.println("  Current: " + currentDay + " " + currentTimeOfDay);
  Serial.println("  Expected: " + currentDay + " " + currentMedTime);
  
  bool dayMatch = (dayName == currentDay);
  bool timeMatch = (timeName == currentMedTime);
  
  return (dayMatch && timeMatch);
}

// ==================== IMPROVED NANO COMMUNICATION ====================
void checkNanoCommunication() {
  while (Serial2.available()) {
    String nanoData = Serial2.readStringUntil('\n');
    nanoData.trim();
    
    if (nanoData.length() > 0) {
      handleNanoData(nanoData);
    }
  }
}

void handleNanoData(String nanoData) {
  Serial.println("[NANO] " + nanoData);
  
  if (nanoData.startsWith("Sending: ")) {
    nanoData = nanoData.substring(9);
  }
  
  nanoData.trim();
  
  if (nanoData == "ALERT") {
    handleMultipleCompartments();
  } else if (nanoData == "NONE") {
    handleNoCompartment();
  } else if (nanoData.length() == 3 && nanoData.indexOf('-') != -1) {
    handleCompartmentOpen(nanoData);
  }
  
  lastNanoState = nanoData;
}

void handleCompartmentOpen(String compartmentCode) {
  int dayIndex = compartmentCode.substring(0, 1).toInt();
  int timeIndex = compartmentCode.substring(2, 3).toInt();
  
  String dayName = "";
  switch (dayIndex) {
    case 0: dayName = "Sunday"; break;
    case 1: dayName = "Saturday"; break;
    case 2: dayName = "Friday"; break;
    case 3: dayName = "Thursday"; break;
    case 4: dayName = "Wednesday"; break;
    case 5: dayName = "Tuesday"; break;
    case 6: dayName = "Monday"; break;
  }
  
  String openedTime = "";
  switch (timeIndex) {
    case 0: openedTime = "morning"; break;
    case 1: openedTime = "afternoon"; break;
    case 2: openedTime = "night"; break;
  }
  
  String fullCompartmentName = dayName + " " + openedTime;
  lastOpenedCompartment = fullCompartmentName;
  
  Serial.println("[COMPARTMENT] Opened: " + fullCompartmentName);
  Serial.println("[COMPARTMENT] Current medicine time: " + currentMedTime);
  Serial.println("[COMPARTMENT] Reminder active: " + String(reminderActive));
  
  // Check if this is the correct compartment for current day and time
  if (reminderActive && isCorrectCompartment(dayName, openedTime)) {
    if (!compartmentAlreadyOpened) {
      medicineTaken = true;
      compartmentAlreadyOpened = true;
      stopBuzzer();
      
      // Send ACK to Nano first
      Serial2.println("ACK");
      
      // Then stop the reminder
      stopMedicineReminder(true);
      
      Serial.println("[COMPARTMENT] Correct compartment opened - medicine taken");
    } else {
      Serial.println("[COMPARTMENT] Compartment already opened for this reminder");
    }
  } else {
    handleWrongCompartment(fullCompartmentName);
  }
}

void handleWrongCompartment(String compartmentName) {
  currentState = STATE_WRONG_COMPARTMENT;
  Serial.println("[ALERT] Wrong compartment: " + compartmentName);
  
  sendBlynkNotification("compartment_alert", "WRONG COMPARTMENT: " + compartmentName + " opened! Please use correct compartment.");
  
  // Start buzzer pattern instead of blocking delay
  startBuzzerPattern(1); // Wrong compartment pattern
  
  showTemporaryMessage("WRONG COMPARTMENT!\nPlease close and\nopen correct one", 2000);
}

void handleMultipleCompartments() {
  currentState = STATE_MULTIPLE_COMPARTMENTS;
  Serial.println("[ALERT] Multiple compartments opened");
  
  sendBlynkNotification("compartment_alert", "MULTIPLE COMPARTMENTS: Too many compartments opened! Please close others.");
  
  startBuzzerPattern(1); // Same pattern as wrong compartment
  
  showTemporaryMessage("TOO MANY OPEN!\nClose other\ncompartments", 2000);
}

void handleNoCompartment() {
  Serial.println("[COMPARTMENT] All compartments closed");
  
  if (currentState == STATE_WRONG_COMPARTMENT || currentState == STATE_MULTIPLE_COMPARTMENTS) {
    currentState = STATE_NORMAL;
    stopBuzzer();
  }
}

// ==================== IMPROVED VITAL MONITORING ====================
void startScheduledVitalMonitoring() {
  if (vitalMonitoring) return;
  
  scheduledVitalCheck = true;
  vitalMonitoring = true;
  vitalStartTime = millis();
  fingerDetected = false;
  countdownSeconds = 10;
  heartRate = 0;
  spo2 = 0;
  
  // Turn on MAX30100 sensor LEDs for visual effect
  if (initializeMAX30100()) {
    sensorAvailable = true;
    digitalWrite(LED_INDICATOR, HIGH);
    Serial.println("[VITALS] Sensor LEDs ON - Using synthetic data");
  } else {
    sensorAvailable = false;
    Serial.println("[VITALS] Sensor not available - Using synthetic data");
  }
  
  displayNeedsUpdate = true;
  currentState = STATE_VITAL_MONITORING;
  
  Serial.println("[VITALS] Scheduled monitoring started - waiting for finger");
}

void startOnDemandVitalMonitoring() {
  if (vitalMonitoring) return;

  vitalMonitoring = true;
  onDemandVitalCheck = true;
  scheduledVitalCheck = false;
  vitalStartTime = millis();
  fingerDetected = false;
  countdownSeconds = 10;
  heartRate = 0;
  spo2 = 0;

  // Turn on MAX30100 sensor LEDs for visual effect
  if (initializeMAX30100()) {
    sensorAvailable = true;
    digitalWrite(LED_INDICATOR, HIGH);
    Serial.println("[VITALS] On-demand: Sensor LEDs ON - Synthetic data");
  } else {
    sensorAvailable = false;
    Serial.println("[VITALS] On-demand: Sensor unavailable - Synthetic data");
  }
  
  displayNeedsUpdate = true;
  currentState = STATE_VITAL_MONITORING;
  
  Serial.println("[VITALS] On-demand monitoring started - waiting for finger");
}

bool checkFingerOnSensor() {
  int touchValue = touchRead(TOUCH_PIN);
  
  // Debug touch values occasionally
  static unsigned long lastDebug = 0;
  if (millis() - lastDebug > 3000) {
    Serial.println("[TOUCH] Current value: " + String(touchValue) + ", Threshold: " + String(TOUCH_THRESHOLD));
    lastDebug = millis();
  }
  
  return (touchValue < TOUCH_THRESHOLD);
}

void handleVitalMonitoring() {
  if (!vitalMonitoring) return;
  
  bool fingerOnSensor = checkFingerOnSensor();
  
  if (scheduledVitalCheck) {
    handleScheduledVitals(fingerOnSensor);
  } else if (onDemandVitalCheck) {
    handleOnDemandVitals(fingerOnSensor);
  }
}

void handleScheduledVitals(bool fingerOnSensor) {
  static unsigned long lastCountdownUpdate = 0;
  
  if (!fingerDetected && fingerOnSensor) {
    // Finger just placed
    fingerDetected = true;
    fingerPlacedTime = millis();
    countdownSeconds = 10;
    digitalWrite(LED_INDICATOR, LOW);
    
    Serial.println("[VITALS] Finger detected - starting countdown");
    displayNeedsUpdate = true;
  }
  
  if (fingerDetected) {
    if (!fingerOnSensor) {
      // Finger removed
      fingerDetected = false;
      digitalWrite(LED_INDICATOR, HIGH);
      Serial.println("[VITALS] Finger removed - monitoring paused");
      displayNeedsUpdate = true;
      return;
    }
    
    // Smooth countdown update every second
    unsigned long currentTime = millis();
    if (currentTime - lastCountdownUpdate >= 1000) {
      countdownSeconds = 10 - ((currentTime - fingerPlacedTime) / 1000);
      if (countdownSeconds < 0) countdownSeconds = 0;
      
      generateSyntheticVitalData();
      
      displayNeedsUpdate = true;
      
      Serial.println("[VITALS] Countdown: " + String(countdownSeconds) + "s - HR: " + String(heartRate));
      lastCountdownUpdate = currentTime;
    }
    
    // Complete after 10 seconds
    if (currentTime - fingerPlacedTime > config.vitalMonitoringTime) {
      completeVitalMonitoring();
    }
  } else {
    // No finger detected - check for timeout
    if (millis() - vitalStartTime > 30000) {
      Serial.println("[VITALS] Timeout - no finger detected");
      showTemporaryMessage("VITAL CHECK\nTIMEOUT\nFinger removed?", 2000);
      shutdownMAX30100();
      vitalMonitoring = false;
      scheduledVitalCheck = false;
      currentState = STATE_NORMAL;
    }
  }
}

void handleOnDemandVitals(bool fingerOnSensor) {
  static unsigned long lastDisplayUpdate = 0;

  if (!fingerDetected && fingerOnSensor) {
    fingerDetected = true;
    fingerPlacedTime = millis();
    countdownSeconds = 10;
    digitalWrite(LED_INDICATOR, LOW);
    
    Serial.println("[VITALS] On-demand: Finger detected - starting immediately");
    displayNeedsUpdate = true;
  }
  
  if (fingerDetected) {
    if (!fingerOnSensor) {
      fingerDetected = false;
      digitalWrite(LED_INDICATOR, HIGH);
      Serial.println("[VITALS] On-demand: Finger removed - monitoring paused");
      displayNeedsUpdate = true;
      return;
    }

    // Smooth display update every 500ms
    unsigned long currentTime = millis();
    if (currentTime - lastDisplayUpdate >= 500) {
      countdownSeconds = 10 - ((currentTime - fingerPlacedTime) / 1000);
      if (countdownSeconds < 0) countdownSeconds = 0;
      
      generateSyntheticVitalData();
      
      displayNeedsUpdate = true;
      
      Serial.println("[VITALS] On-demand Countdown: " + String(countdownSeconds) + "s - HR: " + String(heartRate));
      lastDisplayUpdate = currentTime;
    }

    // Complete after 10 seconds
    if (currentTime - fingerPlacedTime > config.vitalMonitoringTime) {
      completeVitalMonitoring();
    }
  } else {
    // No finger yet - check for timeout
    if (millis() - vitalStartTime > 30000) {
      Serial.println("[VITALS] On-demand: Timeout - no finger detected");
      showTemporaryMessage("VITAL CHECK\nTIMEOUT\nFinger removed?", 2000);
      shutdownMAX30100();
      vitalMonitoring = false;
      onDemandVitalCheck = false;
      currentState = STATE_NORMAL;
    }
  }
}

// ==================== VITAL DATA GENERATION ====================
void generateSyntheticVitalData() {
  if (config.generateNormalData) {
    // Normal healthy range
    heartRate = random(72, 82);
    spo2 = random(96, 99);
  } else {
    // Abnormal range for testing
    heartRate = random(110, 125);
    spo2 = random(88, 93);
  }
  
  Serial.println("[VITALS] Synthetic data - HR: " + String(heartRate) + " BPM, SpO2: " + String(spo2) + "%");
}

bool isAbnormalVital(int hr, int sp) {
  return (hr < 60 || hr > 100 || sp < 95);
}

void updateVitalStatus() {
  if (isAbnormalVital(heartRate, spo2)) {
    vitalStatus = "Abnormal";
  } else {
    vitalStatus = "Normal";
  }
  
  Serial.println("[VITALS] Status updated: " + vitalStatus);
}

void checkVitalAbnormalities() {
  updateVitalStatus();
  
  if (vitalStatus == "Abnormal") {
    consecutiveAbnormalReadings++;
    currentState = STATE_ABNORMAL_ALERT;
    
    String message = "ABNORMAL VITALS: HR " + String(heartRate) + " BPM, SpO2 " + String(spo2) + "% - Please check patient!";
    
    Serial.println("[ALERT] " + message);
    
    // TELEGRAM NOTIFICATION FOR ABNORMAL VITALS
    if (config.enableTelegram && WiFi.status() == WL_CONNECTED) {
      sendTelegramMessage(message);
    }
    
    // BLYNK PUSH NOTIFICATION TOO
    sendBlynkNotification("vital_alert", message);
    
    // Start buzzer pattern
    startBuzzerPattern(2); // Abnormal vitals pattern
    
    showTemporaryMessage("ABNORMAL VITALS!\nHR: " + String(heartRate) + " BPM\nSpO2: " + String(spo2) + "%\nAlert sent!", 2000);
    
    currentState = STATE_NORMAL;
  } else {
    consecutiveAbnormalReadings = 0;
  }
}

void completeVitalMonitoring() {
  Serial.println("[VITALS] Monitoring completed");
  
  generateSyntheticVitalData();
  updateVitalStatus();
  
  // Completion beep
  digitalWrite(BUZZER_PIN, HIGH);
  delay(300);
  digitalWrite(BUZZER_PIN, LOW);
  
  saveVitalHistory();
  
  showTemporaryMessage("Vital Results:\nHR: " + String(heartRate) + " BPM\nSpO2: " + String(spo2) + "%\nStatus: " + vitalStatus, 2000);
  
  // Send vital results notification
  String message = "VITAL RESULTS: HR " + String(heartRate) + " BPM, SpO2 " + String(spo2) + "% - " + vitalStatus;
  sendBlynkNotification("vital_alert", message);
  
  // Update Blynk virtual pins
  if (config.enableBlynk && WiFi.status() == WL_CONNECTED) {
    Blynk.virtualWrite(V4, heartRate);
    Blynk.virtualWrite(V5, spo2);
    Blynk.virtualWrite(V6, vitalStatus);
  }
  
  // Check for abnormalities
  checkVitalAbnormalities();
  
  // Turn off sensor LEDs
  shutdownMAX30100();
  
  vitalMonitoring = false;
  scheduledVitalCheck = false;
  onDemandVitalCheck = false;
  currentState = STATE_NORMAL;
}

void saveVitalHistory() {
  vitalHistory[historyIndex].heartRate = heartRate;
  vitalHistory[historyIndex].spo2 = spo2;
  vitalHistory[historyIndex].timestamp = millis();
  vitalHistory[historyIndex].abnormal = isAbnormalVital(heartRate, spo2);
  
  historyIndex = (historyIndex + 1) % 24;
  
  if (millis() - lastDataSave > DATA_SAVE_INTERVAL) {
    EEPROM.put(ADDR_HISTORY_START, vitalHistory);
    EEPROM.commit();
    lastDataSave = millis();
  }
}

void loadVitalHistory() {
  EEPROM.get(ADDR_HISTORY_START, vitalHistory);
}

// ==================== FIND MY BOX BUZZER FUNCTIONS ====================
void startContinuousBuzzer() {
  findMyBoxActive = true;
  buzzerState = true;
  digitalWrite(BUZZER_PIN, HIGH);
  lastBuzzerToggle = millis();
  Serial.println("[FIND MY BOX] Continuous buzzer STARTED");
}

void stopContinuousBuzzer() {
  findMyBoxActive = false;
  buzzerState = false;
  digitalWrite(BUZZER_PIN, LOW);
  Serial.println("[FIND MY BOX] Continuous buzzer STOPPED");
}

void handleFindMyBoxBuzzer() {
  if (!findMyBoxActive) return;
  
  unsigned long currentTime = millis();
  
  // Create a beeping pattern: 0.5s ON, 0.5s OFF
  if (currentTime - lastBuzzerToggle > 500) {
    buzzerState = !buzzerState;
    digitalWrite(BUZZER_PIN, buzzerState ? HIGH : LOW);
    lastBuzzerToggle = currentTime;
  }
}

// ==================== FIXED BUZZER FUNCTIONS ====================
void startBuzzerPattern(int pattern) {
  currentBuzzerPattern = pattern;
  buzzerActive = true;
  buzzerStartTime = millis();
  
  Serial.println("[BUZZER] Starting pattern: " + String(pattern));
}

void stopBuzzer() {
  if (buzzerActive) {
    Serial.println("[BUZZER] Stopping buzzer");
  }
  buzzerActive = false;
  digitalWrite(BUZZER_PIN, LOW);
}

void handleBuzzer() {
  if (!buzzerActive) return;
  
  unsigned long currentTime = millis();
  unsigned long elapsed = currentTime - buzzerStartTime;
  
  switch (currentBuzzerPattern) {
    case 0: // Normal reminder: Beep every 2s for 1 minute
      handleNormalReminderBuzzer(currentTime);
      break;
      
    case 1: // Wrong compartment: 3 quick beeps, then stop
      if (elapsed < 3000) {
        int cycle = elapsed % 600;
        digitalWrite(BUZZER_PIN, (cycle < 200) ? HIGH : LOW);
      } else {
        stopBuzzer();
      }
      break;
      
    case 2: // Abnormal vitals: Long beep (3s)
      if (elapsed < 3000) {
        digitalWrite(BUZZER_PIN, HIGH);
      } else {
        stopBuzzer();
      }
      break;
      
    case 3: // Missed dose: Long beep (3s)
      if (elapsed < 3000) {
        digitalWrite(BUZZER_PIN, HIGH);
      } else {
        stopBuzzer();
      }
      break;
      
    case 4: // Low battery: 2 short beeps
      if (elapsed < 2000) {
        int cycle = elapsed % 1000;
        digitalWrite(BUZZER_PIN, (cycle < 200) ? HIGH : LOW);
      } else {
        stopBuzzer();
      }
      break;
  }
}

void handleNormalReminderBuzzer(unsigned long currentTime) {
  unsigned long elapsedTime = currentTime - buzzerStartTime;
  
  // Stop buzzer after exactly 1 minute
  if (elapsedTime > config.buzzerDuration) {
    Serial.println("[BUZZER] 1-minute duration completed, stopping buzzer");
    stopBuzzer();
    buzzerCompleted = true;
    return;
  }
  
  // Simple pattern: Beep every 2 seconds
  unsigned long cycleTime = elapsedTime % 2000;
  
  if (cycleTime < 300) {
    digitalWrite(BUZZER_PIN, HIGH);
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// ==================== FIXED BATTERY CALIBRATION ====================
float readBatteryVoltage() {
  const int samples = 10;
  long sum = 0;
  
  for (int i = 0; i < samples; i++) {
    sum += analogRead(BATTERY_PIN);
    delay(2);
  }
  
  float average = (float)sum / samples;
  
  // SINGLE CALIBRATION FACTOR - adjust this one value
  const float CALIBRATION_FACTOR = 1.05; // If multimeter says 8.0V and ESP says 7.5V, increase this
  
  float voltage = (average * 3.3 / 4095.0) * 3.127 * 2.055 * CALIBRATION_FACTOR;
  
  // Store in history for smoothing
  batteryVoltageHistory[batteryHistoryIndex] = voltage;
  batteryHistoryIndex = (batteryHistoryIndex + 1) % 5;
  
  return voltage;
}

int calculateBatteryPercentage(float voltage) {
  if (voltage >= 8.28) return 100;
  if (voltage >= 8.20) return 95;
  if (voltage >= 8.10) return 90;
  if (voltage >= 8.00) return 85;
  if (voltage >= 7.90) return 80;
  if (voltage >= 7.80) return 75;
  if (voltage >= 7.70) return 70;
  if (voltage >= 7.60) return 65;
  if (voltage >= 7.50) return 60;
  if (voltage >= 7.40) return 55;
  if (voltage >= 7.30) return 50;
  if (voltage >= 7.20) return 45;
  if (voltage >= 7.10) return 40;
  if (voltage >= 7.00) return 35;
  if (voltage >= 6.90) return 30;
  if (voltage >= 6.80) return 25;
  if (voltage >= 6.70) return 20;
  if (voltage >= 6.60) return 15;
  if (voltage >= 6.50) return 10;
  if (voltage >= 6.40) return 5;
  return 0;
}

void checkBattery() {
  unsigned long currentTime = millis();
  
  if (currentTime - lastBatteryCheck >= LOW_BATTERY_CHECK_INTERVAL) {
    float batteryVoltage = readBatteryVoltage();
    int batteryPercent = calculateBatteryPercentage(batteryVoltage);
    
    Serial.println("[BATTERY] Voltage: " + String(batteryVoltage, 2) + 
                  "V, Percentage: " + String(batteryPercent) + "%");
    
    if (batteryPercent <= config.lowBatteryThreshold && !lowBatteryAlertActive) {
      lowBatteryAlertActive = true;
      currentState = STATE_LOW_BATTERY;
      
      sendBlynkNotification("battery_alert", "LOW BATTERY: " + String(batteryPercent) + "% (" + String(batteryVoltage, 2) + "V) - Please charge device!");
      
      // Start buzzer pattern
      startBuzzerPattern(4); // Low battery pattern
      
      showTemporaryMessage("LOW BATTERY\nPLEASE CHARGE\n" + String(batteryPercent) + "% remaining", 2000);
      
      currentState = STATE_NORMAL;
    }
    
    if (lowBatteryAlertActive && batteryPercent > config.lowBatteryThreshold + 5) {
      lowBatteryAlertActive = false;
    }
    
    lastBatteryCheck = currentTime;
  }
}

String getBatteryHealth() {
  float currentVoltage = readBatteryVoltage();
  int percentage = calculateBatteryPercentage(currentVoltage);
  
  if (percentage >= 80) return "Excellent";
  if (percentage >= 60) return "Good";
  if (percentage >= 40) return "Fair";
  if (percentage >= 20) return "Poor";
  return "Critical";
}

// ==================== SMOOTH DISPLAY SYSTEM ====================
void updateDisplayState() {
  static DisplayState previousState = DISPLAY_NORMAL_TIME;
  
  // Handle temporary messages first
  if (showingTemporaryMessage) {
    if (displayMessageExpiry > 0 && millis() > displayMessageExpiry) {
      showingTemporaryMessage = false;
      displayMessageExpiry = 0;
      currentDisplayState = DISPLAY_NORMAL_TIME;
      displayNeedsUpdate = true;
    } else if (currentDisplayState != DISPLAY_TEMPORARY_MESSAGE) {
      currentDisplayState = DISPLAY_TEMPORARY_MESSAGE;
      displayNeedsUpdate = true;
    }
    return;
  }
  
  // Handle state-based displays
  if (reminderActive) {
    if (currentDisplayState != DISPLAY_MEDICINE_REMINDER) {
      currentDisplayState = DISPLAY_MEDICINE_REMINDER;
      displayNeedsUpdate = true;
    }
  } 
  else if (vitalMonitoring) {
    if (fingerDetected) {
      if (currentDisplayState != DISPLAY_VITAL_COUNTDOWN) {
        currentDisplayState = DISPLAY_VITAL_COUNTDOWN;
        displayNeedsUpdate = true;
      }
    } else {
      if (currentDisplayState != DISPLAY_VITAL_WAITING) {
        currentDisplayState = DISPLAY_VITAL_WAITING;
        displayNeedsUpdate = true;
      }
    }
  }
  else {
    if (currentDisplayState != DISPLAY_NORMAL_TIME) {
      currentDisplayState = DISPLAY_NORMAL_TIME;
      displayNeedsUpdate = true;
    }
  }
  
  // Force update if state changed
  if (previousState != currentDisplayState) {
    displayNeedsUpdate = true;
    previousState = currentDisplayState;
  }
}

void updateDisplay() {
  unsigned long currentMillis = millis();
  
  // Check if display needs refresh
  if (!displayNeedsUpdate && (currentMillis - lastDisplayRefresh < DISPLAY_REFRESH_INTERVAL)) {
    return;
  }
  
  lastDisplayRefresh = currentMillis;
  display.clearDisplay();
  
  switch (currentDisplayState) {
    case DISPLAY_NORMAL_TIME:
      displayNormalTime();
      break;
      
    case DISPLAY_MEDICINE_REMINDER:
      displayMedicineReminder();
      break;
      
    case DISPLAY_VITAL_WAITING:
      displayVitalWaiting();
      break;
      
    case DISPLAY_VITAL_COUNTDOWN:
      displayVitalCountdown();
      break;
      
    case DISPLAY_TEMPORARY_MESSAGE:
      // Already displayed by showTemporaryMessage
      return;
  }
  
  display.display();
  displayNeedsUpdate = false;
}

void displayNormalTime() {
  display.setTextSize(2);
  display.setCursor(0, 0);
  
  String timeStr = getCurrentTime();
  if (timeStr == "NO NETWORK") {
    display.setTextSize(1);
    display.println("NO NETWORK");
    display.println("Check WiFi");
  } else {
    display.println(timeStr.substring(0, 5));
    display.setTextSize(1);
    display.print(getCurrentDay());
    display.print(" ");
    
    float batteryVoltage = readBatteryVoltage();
    int batteryPercent = calculateBatteryPercentage(batteryVoltage);
    display.print(batteryPercent);
    display.println("%");
  }
}

void displayMedicineReminder() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("MEDICINE TIME!");
  display.println("Open:");
  display.println(getCurrentDayName());
  display.println(currentMedTime + " compartment");
}

void displayVitalWaiting() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Place finger on");
  display.println("sensor for vitals");
  display.println("Keep still...");
}

void displayVitalCountdown() {
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Reading Vitals...");
  display.setTextSize(2);
  display.setCursor(40, 15);
  if (countdownSeconds < 10) {
    display.print(" ");
  }
  display.print(countdownSeconds);
  display.println("s");
}

void showTemporaryMessage(String message, int duration) {
  currentDisplayState = DISPLAY_TEMPORARY_MESSAGE;
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  
  // Split message by newlines
  int line = 0;
  int startPos = 0;
  int endPos = message.indexOf('\n');
  
  while (endPos != -1 && line < 4) {
    display.println(message.substring(startPos, endPos));
    startPos = endPos + 1;
    endPos = message.indexOf('\n', startPos);
    line++;
  }
  
  if (startPos < message.length() && line < 4) {
    display.println(message.substring(startPos));
  }
  
  display.display();
  
  if (duration > 0) {
    displayMessageExpiry = millis() + duration;
    showingTemporaryMessage = true;
  } else {
    showingTemporaryMessage = false;
    displayMessageExpiry = 0;
  }
  
  displayNeedsUpdate = true;
}

// ==================== PERFECT TOUCH DETECTION ====================
void checkOnDemandVitalRequest() {
  if (vitalMonitoring) return;

  if (millis() - lastTouchCheck > 100) {
    int touchValue = touchRead(TOUCH_PIN);
    bool currentTouchState = (touchValue < TOUCH_THRESHOLD);

    // Debug touch values occasionally
    static unsigned long lastDebug = 0;
    if (millis() - lastDebug > 3000) {
      Serial.println("[TOUCH] Current value: " + String(touchValue) + ", Threshold: " + String(TOUCH_THRESHOLD));
      lastDebug = millis();
    }

    // Trigger on rising edge (touch detected)
    if (currentTouchState && !lastTouchState) {
      Serial.println("[TOUCH] Touch detected! Starting on-demand vitals. Value: " + String(touchValue));
      startOnDemandVitalMonitoring();
    }

    lastTouchState = currentTouchState;
    lastTouchCheck = millis();
  }
}

// ==================== FIXED TELEGRAM FUNCTIONS (SHORT TIMEOUT) ====================
void sendTelegramMessage(String message) {
  if (!config.enableTelegram || WiFi.status() != WL_CONNECTED) {
    return;
  }
  
  message.replace(" ", "%20");
  message.replace("\n", "%0A");
  
  String url = "https://api.telegram.org/bot" + telegramToken + "/sendMessage?chat_id=" + caretakerChatId + "&text=" + message;
  
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(2000); // Reduced timeout
  
  HTTPClient https;
  https.setTimeout(2000); // Critical: Reduced timeout
  
  if (https.begin(client, url)) {
    int httpCode = https.GET();
    
    // Don't wait for response - just log and move on
    if (httpCode > 0) {
      Serial.println("[TELEGRAM] Response code: " + String(httpCode));
    }
    
    https.end();
  }
  
  // Non-blocking: Don't wait for client to fully close
  client.stop();
}

void checkTelegramMessages() {
  if (millis() - lastTelegramUpdate < telegramPollInterval) return;
  lastTelegramUpdate = millis();

  if (!config.enableTelegram || WiFi.status() != WL_CONNECTED) return;

  String url = "https://api.telegram.org/bot" + telegramToken +
               "/getUpdates?offset=" + String(lastUpdateId + 1) +
               "&limit=3&timeout=1";

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(2000); // Short timeout
  
  HTTPClient https;
  https.setTimeout(2000); // Short timeout

  if (https.begin(client, url)) {
    int httpCode = https.GET();

    if (httpCode == 200) {
      String payload = https.getString();
      DynamicJsonDocument doc(4096);
      DeserializationError error = deserializeJson(doc, payload);

      if (!error && doc["ok"]) {
        JsonArray results = doc["result"];
        for (JsonObject update : results) {
          long update_id = update["update_id"];
          lastUpdateId = update_id;
          
          if (update.containsKey("message")) {
            String chatId = update["message"]["chat"]["id"].as<String>();
            String text = update["message"]["text"].as<String>();

            if (chatId == caretakerChatId && text.length() > 0) {
              Serial.println("[TELEGRAM] Command: " + text);
              processTelegramCommand(text, chatId);
            }
          }
        }
      }
    }
    
    https.end();
  }
  
  client.stop();
}

void processTelegramCommand(String command, String chatId) {
  command.toLowerCase();
  command.trim();
  
  if (command.startsWith("/set")) {
    handleSetCommand(command, chatId);
  }
  else if (command == "/status") {
    handleStatusCommand(chatId);
  }
  else if (command == "/vitals") {
    handleVitalsCommand(chatId);
  }
  else if (command == "/history") {
    handleHistoryCommand(chatId);
  }
  else if (command == "/battery") {
    handleBatteryCommand(chatId);
  }
  else if (command == "/config") {
    handleConfigCommand(chatId);
  }
  else if (command == "/reset") {
    handleResetCommand(chatId);
  }
  else if (command == "/test") {
    sendTelegramMessage("Bot is working! System is operational.\n" + getSystemInfo());
  }
  else if (command == "/help") {
    handleHelpCommand(chatId);
  }
  else {
    sendTelegramMessage("Unknown command. Use /help for available commands.");
  }
}

void handleSetCommand(String command, String chatId) {
  int firstSpace = command.indexOf(' ');
  int secondSpace = command.indexOf(' ', firstSpace + 1);
  
  if (firstSpace != -1 && secondSpace != -1) {
    String timeType = command.substring(firstSpace + 1, secondSpace);
    String timeValue = command.substring(secondSpace + 1);
    
    if (timeValue.length() == 5 && timeValue.charAt(2) == ':') {
      int hour = timeValue.substring(0, 2).toInt();
      int minute = timeValue.substring(3, 5).toInt();
      
      if (hour >= 0 && hour <= 23 && minute >= 0 && minute <= 59) {
        saveMedicineTime(timeType, hour, minute);
        
        // Force time sync to ensure accurate timing
        forceTimeSync();
        
        // Send confirmation with current times
        String confirmation = "Medicine time updated!\n";
        confirmation += "Current Schedule:\n";
        confirmation += "Morning: " + String(morningTime.hour) + ":" + (morningTime.minute < 10 ? "0" : "") + String(morningTime.minute) + "\n";
        confirmation += "Afternoon: " + String(afternoonTime.hour) + ":" + (afternoonTime.minute < 10 ? "0" : "") + String(afternoonTime.minute) + "\n";
        confirmation += "Night: " + String(nightTime.hour) + ":" + (nightTime.minute < 10 ? "0" : "") + String(nightTime.minute) + "\n";
        confirmation += "System Time: " + getCurrentTime();
        
        sendTelegramMessage(confirmation);
        return;
      }
    }
  }
  sendTelegramMessage("Use: /set [morning|afternoon|night] HH:MM");
}

void handleStatusCommand(String chatId) {
  float batteryVoltage = readBatteryVoltage();
  int batteryPercent = calculateBatteryPercentage(batteryVoltage);
  
  String status = "System Status\n";
  status += "Medicine Times:\n";
  status += "  Morning: " + String(morningTime.hour) + ":" + (morningTime.minute < 10 ? "0" : "") + String(morningTime.minute) + "\n";
  status += "  Afternoon: " + String(afternoonTime.hour) + ":" + (afternoonTime.minute < 10 ? "0" : "") + String(afternoonTime.minute) + "\n";
  status += "  Night: " + String(nightTime.hour) + ":" + (nightTime.minute < 10 ? "0" : "") + String(nightTime.minute) + "\n";
  status += "Last Vitals: HR " + String(heartRate) + " BPM, SpO2 " + String(spo2) + "%\n";
  status += "Battery: " + String(batteryPercent) + "% (" + String(batteryVoltage, 2) + "V - " + getBatteryHealth() + ")\n";
  status += "WiFi: " + String(WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected") + "\n";
  status += "Current Time: " + getCurrentTime() + "\n";
  status += "Missed Doses: " + String(missedDoseCount) + "\n";
  
  sendTelegramMessage(status);
}

void handleVitalsCommand(String chatId) {
  String vitals = "Vital Readings\n";
  if (heartRate > 0 && spo2 > 0) {
    vitals += "Heart Rate: " + String(heartRate) + " BPM\n";
    vitals += "SpO2: " + String(spo2) + "%\n";
    vitals += "Status: " + vitalStatus + "\n";
    vitals += "Last Updated: " + getCurrentTime();
  } else {
    vitals += "No recent vital readings.\n";
    vitals += "Use touch sensor or wait for scheduled check.";
  }
  
  sendTelegramMessage(vitals);
}

void handleHistoryCommand(String chatId) {
  int readingsCount = 0;
  int abnormalCount = 0;
  
  for (int i = 0; i < 24; i++) {
    if (vitalHistory[i].timestamp > 0) {
      readingsCount++;
      if (vitalHistory[i].abnormal) {
        abnormalCount++;
      }
    }
  }
  
  String history = "Vital History\n";
  history += "Total Readings: " + String(readingsCount) + "\n";
  history += "Abnormal Readings: " + String(abnormalCount) + "\n";
  
  if (readingsCount > 0) {
    float abnormalPercentage = (abnormalCount * 100.0) / readingsCount;
    history += "Abnormal Rate: " + String(abnormalPercentage, 1) + "%\n";
  }
  
  sendTelegramMessage(history);
}

void handleBatteryCommand(String chatId) {
  float voltage = readBatteryVoltage();
  int percentage = calculateBatteryPercentage(voltage);
  
  String battery = "Battery Status\n";
  battery += "Voltage: " + String(voltage, 2) + "V\n";
  battery += "Percentage: " + String(percentage) + "%\n";
  battery += "Health: " + getBatteryHealth() + "\n";
  
  if (percentage <= config.lowBatteryThreshold) {
    battery += "LOW BATTERY - Please charge!";
  }
  
  sendTelegramMessage(battery);
}

void handleConfigCommand(String chatId) {
  String configInfo = "System Configuration\n";
  configInfo += "Buzzer Duration: " + String(config.buzzerDuration / 1000) + "s\n";
  configInfo += "Vital Monitoring: " + String(config.vitalMonitoringTime / 1000) + "s\n";
  configInfo += "Low Battery Alert: " + String(config.lowBatteryThreshold) + "%\n";
  configInfo += "Pre-Reminder: " + String(config.preReminderMinutes) + "min\n";
  configInfo += "Telegram: " + String(config.enableTelegram ? "Enabled" : "Disabled") + "\n";
  configInfo += "Blynk: " + String(config.enableBlynk ? "Enabled" : "Disabled") + "\n";
  configInfo += "Data Mode: " + String(config.generateNormalData ? "Normal" : "Abnormal") + "\n";
  
  sendTelegramMessage(configInfo);
}

void handleResetCommand(String chatId) {
  sendTelegramMessage("Resetting system statistics...");
  missedDoseCount = 0;
  consecutiveAbnormalReadings = 0;
  
  for (int i = 0; i < 24; i++) {
    vitalHistory[i].timestamp = 0;
  }
  historyIndex = 0;
  
  sendTelegramMessage("System statistics reset complete");
}

void handleHelpCommand(String chatId) {
  String help = "Smart Medicine Box Commands\n\n";
  help += "Medicine Management\n";
  help += "/set [morning|afternoon|night] HH:MM - Set medicine times\n";
  help += "/status - System status\n\n";
  
  help += "Health Monitoring\n";
  help += "/vitals - Current vital readings\n";
  help += "/history - Vital history summary\n\n";
  
  help += "System Controls\n";
  help += "/battery - Battery status\n";
  help += "/config - System configuration\n";
  help += "/reset - Reset statistics\n";
  help += "/test - Test bot connectivity\n";
  help += "/help - This message\n\n";
  
  help += "Touch Controls\n";
  help += "Touch sensor for on-demand vitals\n";
  help += "Automatic scheduled monitoring\n";
  
  sendTelegramMessage(help);
}

String getSystemInfo() {
  String info = "System Uptime: " + String(millis() / 1000) + "s\n";
  info += "Free Heap: " + String(ESP.getFreeHeap()) + " bytes\n";
  info += "CPU Frequency: " + String(ESP.getCpuFreqMHz()) + " MHz\n";
  info += "SDK Version: " + String(ESP.getSdkVersion()) + "\n";
  info += "Flash Size: " + String(ESP.getFlashChipSize() / 1048576) + " MB";
  
  return info;
}

// ==================== BLYNK VIRTUAL PINS ====================
BLYNK_WRITE(V0) {
  String timeStr = param.asStr();
  int hour = timeStr.substring(0, 2).toInt();
  int minute = timeStr.substring(3, 5).toInt();
  saveMedicineTime("morning", hour, minute);
}

BLYNK_WRITE(V1) {
  String timeStr = param.asStr();
  int hour = timeStr.substring(0, 2).toInt();
  int minute = timeStr.substring(3, 5).toInt();
  saveMedicineTime("afternoon", hour, minute);
}

BLYNK_WRITE(V2) {
  String timeStr = param.asStr();
  int hour = timeStr.substring(0, 2).toInt();
  int minute = timeStr.substring(3, 5).toInt();
  saveMedicineTime("night", hour, minute);
}

BLYNK_WRITE(V3) {
  if (param.asInt() == 1 && !vitalMonitoring) {
    startOnDemandVitalMonitoring();
  }
}

// V10 - FIND MY BOX FEATURE
BLYNK_WRITE(V10) {
  bool findMyBoxEnabled = (param.asInt() == 1);
  
  if (findMyBoxEnabled) {
    Serial.println("[BLYNK] FIND MY BOX: Buzzer activated continuously");
    startContinuousBuzzer();
    sendBlynkNotification("system_alert", "FIND MY BOX: Buzzer activated - follow the sound!");
  } else {
    Serial.println("[BLYNK] FIND MY BOX: Buzzer deactivated");
    stopContinuousBuzzer();
    sendBlynkNotification("system_alert", "FIND MY BOX: Buzzer stopped");
  }
}

// V11 - NORMAL/ABNORMAL READINGS SWITCH
BLYNK_WRITE(V11) {
  config.generateNormalData = (param.asInt() == 1);
  saveSystemConfig();
  
  if (config.generateNormalData) {
    Serial.println("[BLYNK] Data Mode: NORMAL readings (HR: 72-82, SpO2: 96-99%)");
    sendBlynkNotification("system_alert", "DATA MODE: Normal readings enabled");
  } else {
    Serial.println("[BLYNK] Data Mode: ABNORMAL readings (HR: 110-125, SpO2: 88-93%)");
    sendBlynkNotification("system_alert", "DATA MODE: Abnormal readings enabled - TEST MODE");
  }
}

// ==================== ADD BLYNK CONNECTION MONITORING ====================
void checkBlynkConnection() {
  static unsigned long lastBlynkCheck = 0;
  static bool wasConnected = false;
  
  if (millis() - lastBlynkCheck > 30000) {
    bool isConnected = Blynk.connected();
    
    if (isConnected != wasConnected) {
      if (isConnected) {
        Serial.println("[BLYNK] Connection restored");
        sendBlynkNotification("system_alert", "BLYNK RECONNECTED: Connection restored successfully");
        updateBlynkMedicineTimes();
      } else {
        Serial.println("[BLYNK] Connection lost");
      }
      wasConnected = isConnected;
    }
    
    lastBlynkCheck = millis();
  }
}

// ==================== MAIN LOOP (NON-BLOCKING) ====================
void loop() {
  unsigned long currentMillis = millis();
  
  // 1. TIME UPDATES (non-blocking)
  if (currentMillis - lastTimeSync > 1000) {
    timeClient.update();
    lastTimeSync = currentMillis;
  }
  
  // 2. NETWORK COMMUNICATION (non-blocking)
  if (WiFi.status() == WL_CONNECTED) {
    // Blynk - Run without delays
    if (config.enableBlynk) {
      Blynk.run();
      checkBlynkConnection();
    }
    
    // Telegram - Check periodically
    if (config.enableTelegram && currentMillis - lastTelegramUpdate > 5000) {
      checkTelegramMessages();
      lastTelegramUpdate = currentMillis;
    }
  }
  
  // 3. SYSTEM CHECKS (non-blocking, runs every cycle)
  checkPreReminder(); // Uses minutes-of-day logic
  checkMedicineTimes();
  checkNanoCommunication();
  checkBattery();
  checkOnDemandVitalRequest();
  
  // 4. STATE HANDLERS (non-blocking)
  handleMedicineReminder();
  handleVitalMonitoring();
  handleBuzzer();
  handleFindMyBoxBuzzer();
  
  // 5. DISPLAY MANAGEMENT (non-blocking)
  updateDisplayState();    // Update what should be shown
  updateDisplay();         // Actually update the display
  
  // 6. DATA MANAGEMENT (periodic, non-blocking)
  if (currentMillis - lastDataSave > 300000) {
    saveAllData();
    lastDataSave = currentMillis;
  }
  
  // 7. MINIMAL DELAY - allows WiFi/background tasks
  delay(1);
}
