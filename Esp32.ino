#include <WiFi.h>
#include <HTTPClient.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// =====================================================
// Wi-Fi and backend settings
// =====================================================
const char* WIFI_SSID = "Istiak";
const char* WIFI_PASSWORD = "11111111";

// IMPORTANT:
// Put your laptop's CURRENT Wi-Fi IPv4 address here.
// It must be on the same network as the ESP32.
String BACKEND_BASE_URL = "http://192.168.0.112:5000";

// =====================================================
// ESP32 pin connections
// =====================================================

// RC522 RFID pins
#define RFID_SS_PIN   5
#define RFID_RST_PIN  27

// SPI pins for ESP32 VSPI
#define RFID_SCK_PIN   18
#define RFID_MISO_PIN  19
#define RFID_MOSI_PIN  23

// I2C LCD pins
#define LCD_SDA_PIN 21
#define LCD_SCL_PIN 22

// Buzzer and relay
#define BUZZER_PIN 25
#define PUMP_RELAY_PIN 26

// Relay logic.
// If your relay works opposite, swap HIGH and LOW.
const int PUMP_ON = HIGH;
const int PUMP_OFF = LOW;

// =====================================================
// Objects
// =====================================================
MFRC522 rfid(RFID_SS_PIN, RFID_RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);  // Try 0x3F if LCD does not show

// =====================================================
// Fuel settings
// =====================================================
float userBalance = 0.0;
float pricePerLiter = 122.0;
float maxAllowedLiters = 2.0;

// 2.0 L x 122 Tk = 244 Tk
float requestedLiters = 2.0;

float currentLiters = 0.0;
float finalCost = 0.0;

String currentUID = "";

bool fueling = false;

unsigned long lastUpdateTime = 0;
unsigned long updateInterval = 500;

unsigned long lastWiFiCheck = 0;
unsigned long wifiCheckInterval = 5000;

// =====================================================
// LCD helper functions
// These keep all text safe for 16x2 LCD.
// =====================================================

String lcdFit(String text) {
  text = String(text);

  if (text.length() > 16) {
    return text.substring(0, 16);
  }

  while (text.length() < 16) {
    text += " ";
  }

  return text;
}

void lcdShow(String line1, String line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(lcdFit(line1));
  lcd.setCursor(0, 1);
  lcd.print(lcdFit(line2));
}

void lcdShowHold(String line1, String line2, unsigned long holdMs) {
  lcdShow(line1, line2);
  delay(holdMs);
}

void lcdShowValue(String title, String label, float value, int decimals) {
  String line2 = label + String(value, decimals);
  lcdShow(title, line2);
}

// =====================================================
// Setup
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("================================");
  Serial.println("TangiFuel ESP32-Only Starting...");
  Serial.println("================================");

  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(PUMP_RELAY_PIN, OUTPUT);
  digitalWrite(PUMP_RELAY_PIN, PUMP_OFF);

  // I2C LCD
  Wire.begin(LCD_SDA_PIN, LCD_SCL_PIN);
  Wire.setClock(100000);
  delay(100);

  lcd.init();
  delay(100);
  lcd.backlight();
  delay(100);

  lcdShowHold("TangiFuel ESP32", "Starting...", 1500);

  // SPI + RFID
  SPI.begin(RFID_SCK_PIN, RFID_MISO_PIN, RFID_MOSI_PIN, RFID_SS_PIN);
  rfid.PCD_Init();
  delay(100);

  connectWiFi();

  // Important test: checks if ESP32 can reach backend.
  testBackendHealth();

  showWelcomeScreen();

  Serial.println("System Ready");
  Serial.println("Scan RFID card...");
}

// =====================================================
// Main loop
// =====================================================
void loop() {
  checkWiFiReconnect();
  checkRFID();

  if (fueling) {
    updateFuelCounter();
  }
}

// =====================================================
// Wi-Fi functions
// =====================================================
void connectWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);

  lcdShow("Connecting WiFi", WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 20000) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected");
    Serial.print("ESP32 IP: ");
    Serial.println(WiFi.localIP());

    lcdShowHold("WiFi Connected", WiFi.localIP().toString(), 1500);

    successBeep();
  } else {
    Serial.println("WiFi connection failed");
    Serial.println("Check password and use 2.4GHz WiFi");

    lcdShowHold("WiFi Failed", "Check Network", 2000);

    errorBeep();
  }
}

void checkWiFiReconnect() {
  if (millis() - lastWiFiCheck >= wifiCheckInterval) {
    lastWiFiCheck = millis();

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected. Reconnecting...");
      lcdShowHold("WiFi Lost", "Reconnecting...", 1000);

      connectWiFi();
      testBackendHealth();
      showWelcomeScreen();
    }
  }
}

// =====================================================
// Backend health test
// GET /api/health
// =====================================================
void testBackendHealth() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Cannot test backend: WiFi not connected");
    lcdShowHold("No WiFi", "Backend Skip", 1500);
    return;
  }

  String url = BACKEND_BASE_URL + "/api/health";

  Serial.println();
  Serial.println("========== BACKEND HEALTH TEST ==========");
  Serial.print("GET ");
  Serial.println(url);

  lcdShow("Testing Backend", "Please Wait");

  HTTPClient http;
  http.setTimeout(5000);
  http.begin(url);

  int httpCode = http.GET();
  String response = http.getString();
  response.trim();

  Serial.print("HTTP code: ");
  Serial.println(httpCode);
  Serial.print("Health response: ");
  Serial.println(response);

  http.end();

  if (httpCode == 200) {
    Serial.println("Backend reachable from ESP32");

    lcdShowHold("Backend OK", "Ready", 1500);

    successBeep();
  } else {
    Serial.println("Backend NOT reachable from ESP32");
    Serial.println("Check laptop IP, firewall, and same Wi-Fi network.");

    lcdShowHold("Backend Failed", "Check IP", 2500);

    errorBeep();
  }
}

// =====================================================
// RFID check
// =====================================================
void checkRFID() {
  if (fueling) return;

  if (!rfid.PICC_IsNewCardPresent()) return;
  if (!rfid.PICC_ReadCardSerial()) return;

  String scannedUID = getUIDNoSpaces();
  currentUID = scannedUID;

  Serial.println();
  Serial.println("====================");
  Serial.print("RFID Scanned UID: ");
  Serial.println(scannedUID);
  Serial.println("====================");

  lcdShowHold("RFID Read OK", scannedUID, 700);

  scanBeep();

  authorizeWithBackend(scannedUID);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}

// UID becomes 59C6D311, no spaces
String getUIDNoSpaces() {
  String uid = "";

  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) {
      uid += "0";
    }

    uid += String(rfid.uid.uidByte[i], HEX);
  }

  uid.toUpperCase();
  return uid;
}

// =====================================================
// Backend authentication GET request
// GET /api/hardware/auth/:uid
// Expected response:
// OK,500,2,122
// =====================================================
void authorizeWithBackend(String uid) {
  if (WiFi.status() != WL_CONNECTED) {
    lcdShowHold("WiFi Down", "No Backend", 2500);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  lcdShow("Checking Web", uid);

  String url = BACKEND_BASE_URL + "/api/hardware/auth/" + uid;

  Serial.println();
  Serial.println("========== GET AUTH ==========");
  Serial.print("GET ");
  Serial.println(url);

  HTTPClient http;
  http.setTimeout(5000);
  http.begin(url);

  int httpCode = http.GET();
  String response = http.getString();
  response.trim();

  Serial.print("HTTP code: ");
  Serial.println(httpCode);
  Serial.print("Backend auth response: ");
  Serial.println(response);

  http.end();

  if (httpCode != 200 || response.length() == 0) {
    lcdShowHold("API Error", "No Auth Reply", 3000);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  if (response.startsWith("DENY")) {
    lcdShowHold("Access Denied", response, 3000);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  if (!response.startsWith("OK")) {
    lcdShowHold("Bad API Reply", response, 3000);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  userBalance = getCSVField(response, 1).toFloat();
  maxAllowedLiters = getCSVField(response, 2).toFloat();
  pricePerLiter = getCSVField(response, 3).toFloat();

  handleValidUser();
}

// =====================================================
// CSV helper
// =====================================================
String getCSVField(String data, int index) {
  int fieldIndex = 0;
  int start = 0;

  for (int i = 0; i <= data.length(); i++) {
    if (i == data.length() || data.charAt(i) == ',') {
      if (fieldIndex == index) {
        return data.substring(start, i);
      }

      fieldIndex++;
      start = i + 1;
    }
  }

  return "";
}

// =====================================================
// Simple JSON number extractor
// Used to read balanceAfter from backend JSON response
// =====================================================
float extractJsonNumber(String json, String key) {
  String pattern = "\"" + key + "\":";
  int start = json.indexOf(pattern);

  if (start < 0) {
    return -1;
  }

  start += pattern.length();

  while (start < json.length() && json.charAt(start) == ' ') {
    start++;
  }

  int end = start;

  while (
    end < json.length() &&
    (
      isDigit(json.charAt(end)) ||
      json.charAt(end) == '.' ||
      json.charAt(end) == '-'
    )
  ) {
    end++;
  }

  if (end <= start) {
    return -1;
  }

  return json.substring(start, end).toFloat();
}

// =====================================================
// Valid user flow
// =====================================================
void handleValidUser() {
  finalCost = requestedLiters * pricePerLiter;

  Serial.println();
  Serial.println("========== USER AUTHORIZED ==========");
  Serial.println("Access Granted");
  Serial.print("UID: ");
  Serial.println(currentUID);
  Serial.print("Balance Tk: ");
  Serial.println(userBalance, 0);
  Serial.print("Max Fuel L: ");
  Serial.println(maxAllowedLiters, 1);
  Serial.print("Price Tk/L: ");
  Serial.println(pricePerLiter, 0);
  Serial.print("Requested L: ");
  Serial.println(requestedLiters, 1);
  Serial.print("Final Cost Tk: ");
  Serial.println(finalCost, 0);

  lcdShowHold("Access Granted", "Bal Tk " + String(userBalance, 0), 2000);

  successBeep();

  if (requestedLiters > maxAllowedLiters) {
    lcdShowHold("Limit Exceeded", "Max " + String(maxAllowedLiters, 0) + "L", 3000);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  if (userBalance < finalCost) {
    lcdShowHold("Low Balance", "Need Tk " + String(finalCost, 0), 3000);

    errorBeep();
    showWelcomeScreen();
    return;
  }

  lcdShowHold(
    "Fuel " + String(requestedLiters, 1) + "L",
    "Cost Tk " + String(finalCost, 0),
    2000
  );

  startFueling();
}

// =====================================================
// Fueling simulation
// =====================================================
void startFueling() {
  fueling = true;
  currentLiters = 0.0;
  lastUpdateTime = millis();

  digitalWrite(PUMP_RELAY_PIN, PUMP_ON);

  Serial.println();
  Serial.println("========== FUELING STARTED ==========");

  lcdShow("Fueling...", "Please Wait");

  successBeep();
}

void updateFuelCounter() {
  if (millis() - lastUpdateTime >= updateInterval) {
    lastUpdateTime = millis();

    currentLiters += 0.10;

    if (currentLiters > requestedLiters) {
      currentLiters = requestedLiters;
    }

    float runningCost = currentLiters * pricePerLiter;

    Serial.print("Fuel: ");
    Serial.print(currentLiters, 1);
    Serial.print("/");
    Serial.print(requestedLiters, 1);
    Serial.print(" L | Tk ");
    Serial.println(runningCost, 0);

    lcdShow(
      "Fuel " + String(currentLiters, 1) + "/" + String(requestedLiters, 1) + "L",
      "Tk " + String(runningCost, 0)
    );

    if (currentLiters >= requestedLiters) {
      stopFueling();
    }
  }
}

void stopFueling() {
  fueling = false;

  digitalWrite(PUMP_RELAY_PIN, PUMP_OFF);

  finalCost = currentLiters * pricePerLiter;

  endBeep();

  Serial.println();
  Serial.println("========== TRANSACTION COMPLETE ==========");
  Serial.print("UID: ");
  Serial.println(currentUID);
  Serial.print("Fuel: ");
  Serial.print(currentLiters, 1);
  Serial.println(" L");
  Serial.print("Cost Tk: ");
  Serial.println(finalCost, 0);

  lcdShow("Posting TX...", "Please Wait");

  bool posted = postTransaction();

  if (posted) {
    successBeep();
    lcdShowHold("TX Posted OK", "Backend Updated", 2000);
  } else {
    errorBeep();
    lcdShowHold("TX Post Failed", "Check Backend", 3000);
  }

  lcdShowHold(
    "Completed",
    String(currentLiters, 1) + "L Tk" + String(finalCost, 0),
    3000
  );

  showWelcomeScreen();
}

// =====================================================
// Backend transaction POST request
// POST /api/hardware/transaction
// This is where backend deducts MongoDB balance.
// =====================================================
bool postTransaction() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi down. Transaction not posted.");

    lcdShowHold("TX Not Posted", "WiFi Down", 2000);

    return false;
  }

  String url = BACKEND_BASE_URL + "/api/hardware/transaction";

  String json = "{";
  json += "\"uid\":\"" + currentUID + "\",";
  json += "\"fuelDispensed\":" + String(currentLiters, 1) + ",";
  json += "\"cost\":" + String(finalCost, 0) + ",";
  json += "\"status\":\"Completed\"";
  json += "}";

  Serial.println();
  Serial.println("========== POST TRANSACTION ==========");
  Serial.print("POST ");
  Serial.println(url);
  Serial.print("Body: ");
  Serial.println(json);

  HTTPClient http;
  http.setTimeout(5000);
  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  int httpCode = http.POST(json);
  String response = http.getString();
  response.trim();

  Serial.print("HTTP code: ");
  Serial.println(httpCode);
  Serial.print("Transaction response: ");
  Serial.println(response);

  http.end();

  if (httpCode == 200 || httpCode == 201) {
    Serial.println("Transaction posted successfully");
    Serial.println("Backend should deduct balance from MongoDB account.");

    float balanceAfter = extractJsonNumber(response, "balanceAfter");

    if (balanceAfter < 0) {
      balanceAfter = userBalance - finalCost;
    }

    Serial.println();
    Serial.println("========== BALANCE UPDATE ==========");
    Serial.print("Old Balance Tk: ");
    Serial.println(userBalance, 0);
    Serial.print("Deducted Tk: ");
    Serial.println(finalCost, 0);
    Serial.print("New Balance Tk: ");
    Serial.println(balanceAfter, 0);

    lcdShowHold("New Balance", "Tk " + String(balanceAfter, 0), 2500);

    userBalance = balanceAfter;

    return true;
  }

  Serial.println("Transaction post failed");
  Serial.println("Balance was NOT deducted on backend.");

  lcdShowHold("Post Failed", "HTTP " + String(httpCode), 2500);

  return false;
}

// =====================================================
// Display and buzzer
// =====================================================
void showWelcomeScreen() {
  lcdShow("TangiFuel Pump", "Scan User Card");

  Serial.println();
  Serial.println("Waiting for user card...");
}

void scanBeep() {
  tone(BUZZER_PIN, 1200, 150);
  delay(180);
}

void successBeep() {
  tone(BUZZER_PIN, 1000, 150);
  delay(180);
}

void errorBeep() {
  tone(BUZZER_PIN, 300, 500);
  delay(550);
}

void endBeep() {
  tone(BUZZER_PIN, 1000, 150);
  delay(200);
  tone(BUZZER_PIN, 1200, 150);
  delay(200);
  tone(BUZZER_PIN, 1400, 150);
  delay(200);
}