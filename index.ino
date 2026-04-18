#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <math.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

// -------------------- WiFi --------------------
const char* ssid = "betterthanyesterday";
const char* password = "credosofabillion";

// -------------------- API --------------------
const char* apiUrl = "https://grainos-backend.vercel.app/api/sensor-data";

// -------------------- DHT11 --------------------
#define DHTPIN D4
#define DHTTYPE DHT11

// -------------------- MQ135 --------------------
#define MQ135_PIN A0

DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// -------- MQ135 Calibration --------
#define RLOAD 10.0   // Load resistor in kΩ
#define RZERO 76.63  // Clean air resistance
#define PARA 116.6020682
#define PARB 2.769034857

// -------------------- Timers --------------------
unsigned long lastApiSend = 0;
unsigned long lastLcdSwitch = 0;
const unsigned long apiInterval = 10000;   // 10 seconds
const unsigned long lcdInterval = 2500;    // 2.5 seconds

int lcdScreen = 0;

// Latest sensor values
float temperature = 0.0;
float humidity = 0.0;
int gasRaw = 0;
float ppm = 0.0;

// Function to calculate MQ135 resistance
float getResistance(int adc) {
  if (adc == 0) return 0;
  return ((1023.0 / adc) - 1.0) * RLOAD;
}

// Function to calculate PPM
float getPPM(int adc) {
  float rs = getResistance(adc);
  float ratio = rs / RZERO;
  return PARA * pow(ratio, -PARB);
}

// Connect to WiFi
void connectWiFi() {
  WiFi.begin(ssid, password);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");

  int dots = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    lcd.setCursor(dots % 16, 1);
    lcd.print(".");
    dots++;
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("WiFi Connected");
  lcd.setCursor(0, 1);
  lcd.print(WiFi.localIP());
  delay(2000);
}

// Read sensor values
bool readSensors() {
  humidity = dht.readHumidity();
  temperature = dht.readTemperature();
  gasRaw = analogRead(MQ135_PIN);
  ppm = getPPM(gasRaw);

  if (isnan(humidity) || isnan(temperature)) {
    return false;
  }
  return true;
}

// Send sensor data to backend
void sendDataToAPI() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected. Reconnecting...");
    connectWiFi();
  }

  std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure);
  client->setInsecure();  // Skip SSL cert verification

  HTTPClient http;

  if (http.begin(*client, apiUrl)) {
    http.addHeader("Content-Type", "application/json");

    String jsonData = "{";
    jsonData += "\"temperature\":" + String(temperature, 1) + ",";
    jsonData += "\"humidity\":" + String(humidity, 1) + ",";
    jsonData += "\"gasRaw\":" + String(gasRaw) + ",";
    jsonData += "\"gasPPM\":" + String(ppm, 2);
    jsonData += "}";

    Serial.println("Sending JSON:");
    Serial.println(jsonData);

    int httpResponseCode = http.POST(jsonData);

    Serial.print("HTTP Response code: ");
    Serial.println(httpResponseCode);

    if (httpResponseCode > 0) {
      String response = http.getString();
      Serial.println("Response:");
      Serial.println(response);
    } else {
      Serial.print("POST failed: ");
      Serial.println(http.errorToString(httpResponseCode));
    }

    http.end();
  } else {
    Serial.println("Unable to connect to API endpoint");
  }
}

// Update LCD screens
void updateLCD() {
  lcd.clear();

  if (lcdScreen == 0) {
    lcd.setCursor(0, 0);
    lcd.print("T:");
    lcd.print(temperature, 1);
    lcd.print((char)223);
    lcd.print("C");

    lcd.setCursor(9, 0);
    lcd.print("H:");
    lcd.print(humidity, 0);
    lcd.print("%");

    lcd.setCursor(0, 1);
    lcd.print("GasRaw:");
    lcd.print(gasRaw);
  }
  else if (lcdScreen == 1) {
    lcd.setCursor(0, 0);
    lcd.print("Air PPM:");
    lcd.setCursor(0, 1);
    lcd.print(ppm, 2);
  }
  else if (lcdScreen == 2) {
    lcd.setCursor(0, 0);
    lcd.print("API every 10 sec");
    lcd.setCursor(0, 1);
    if (WiFi.status() == WL_CONNECTED) {
      lcd.print("WiFi OK");
    } else {
      lcd.print("WiFi Lost");
    }
  }

  lcdScreen++;
  if (lcdScreen > 2) lcdScreen = 0;
}

void setup() {
  Serial.begin(115200);

  Wire.begin(D2, D1);
  lcd.init();
  lcd.backlight();

  dht.begin();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Air Monitor");
  lcd.setCursor(0, 1);
  lcd.print("Initializing");
  delay(2000);

  connectWiFi();

  if (!readSensors()) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("DHT Error");
    lcd.setCursor(0, 1);
    lcd.print("Check wiring");
  } else {
    updateLCD();
  }
}

void loop() {
  unsigned long currentMillis = millis();

  // Read sensors continuously
  bool sensorOk = readSensors();

  if (!sensorOk) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("DHT Error");
    lcd.setCursor(0, 1);
    lcd.print("Check wiring");
    delay(1000);
    return;
  }

  // Change LCD screen every 2.5 sec
  if (currentMillis - lastLcdSwitch >= lcdInterval) {
    lastLcdSwitch = currentMillis;
    updateLCD();
  }

  // Send data every 10 sec
  if (currentMillis - lastApiSend >= apiInterval) {
    lastApiSend = currentMillis;
    sendDataToAPI();
  }
}