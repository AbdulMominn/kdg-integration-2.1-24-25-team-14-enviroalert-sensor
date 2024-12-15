#include <Arduino.h>
#include <WiFiS3.h>
#include <WiFiClient.h>
#include <ArduinoHttpClient.h>
#include <Wire.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <U8g2lib.h>

// Wi-Fi credentials
const char* ssid = "KdG-iDev";        // Your Wi-Fi SSID
const char* password = "The Void"; // Your Wi-Fi Password

// Server details
const char* serverAddress = "192.168.0.3";   // Server IP address
const int serverPort = 8080;                 // Server port
const char* serverPath = "/api/sensor-data/data"; // API endpoint

// Timing settings
unsigned long lastReadTime = 0;    // Last time sensor was read
unsigned long lastSendTime = 0;    // Last time data was sent
const unsigned long readInterval = 5000;    // Sensor read interval (5 seconds)
const unsigned long sendInterval = 30000;   // Data send interval (30 seconds)

// Data buffer
const int maxReadings = 6;                       // Maximum number of readings to store before sending
DynamicJsonDocument sensorDataDoc(8192);         // JSON document with increased buffer size
JsonArray sensorDataArray = sensorDataDoc.to<JsonArray>();  // JSON array to store sensor data

// NTP Client for time synchronization
WiFiUDP ntpUDP;                                     
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600);  // Offset for timezone adjustment

// Predefined MAC Address
const char predefinedMACAddress[] = "AA:BB:CC:DD:EE:FF"; // Example MAC Address
const char* macAddress = predefinedMACAddress; // Using the predefined MAC address as a global

// Global WiFi and HTTP clients
WiFiClient wifiClient;
HttpClient httpClient(wifiClient, serverAddress, serverPort);

// MQ-2 Gas Sensor constants
const int gasSensorPin = A0; // Analog pin for gas sensor
const float RL = 10.0;       // Load resistor value in kilo-ohms
float R0 = 10.0;             // Baseline sensor resistance, to be calibrated

// LED pins for status indicators
const int RED_LED = 2;     // Red LED for hazard
const int YELLOW_LED = 3;  // Yellow LED for Wi-Fi connection status
const int GREEN_LED = 4;   // Green LED for normal/clear status

// Buzzer pin for alarm
const int BUZZER_PIN = 8;  // KY-012 buzzer pin

// Thresholds for hazard detection
const float CO_THRESHOLD = 50.0;
const float SMOKE_THRESHOLD = 200.0;
const float LPG_THRESHOLD = 100.0;

// OLED Display (U8g2) - Monochrome display
// Adjust if your display uses a different address or initialization
U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

// Function prototypes
void readSensorData();
void sendBatchData();
float calibrateR0();
void updateLEDs(bool hazard, bool wifiConnected);
void alarmBuzzer(bool coHazard, bool smokeHazard, bool lpgHazard);
void updateDisplay(const char* statusMessage, float coVal, float smokeVal, float lpgVal, bool hazard);

void setup() {
  Serial.begin(115200);  // Initialize serial communication

  // Initialize LED pins
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  // Ensure LEDs and buzzer start off
  digitalWrite(RED_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);
  digitalWrite(GREEN_LED, LOW);
  digitalWrite(BUZZER_PIN, LOW);

  // Initialize OLED
  u8g2.begin();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  
  // Display message on OLED while connecting to Wi-Fi
  u8g2.drawStr(0, 10, "Connecting to WiFi...");
  u8g2.sendBuffer();

  // Connect to Wi-Fi network
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");

  // Blink yellow LED while connecting to Wi-Fi to indicate progress
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(YELLOW_LED, HIGH);
    delay(250);
    digitalWrite(YELLOW_LED, LOW);
    delay(250);
    Serial.print(".");
  }

  // Once connected, turn off YELLOW LED and print message
  digitalWrite(YELLOW_LED, LOW);
  Serial.println("\nConnected to Wi-Fi");

  // Start the NTP client to get accurate time
  timeClient.begin();

  // Before calibrating R0, inform the user via OLED
  u8g2.clearBuffer();
  u8g2.drawStr(0, 10, "Calibrating R0...");
  u8g2.sendBuffer();

  // Calibrate R0 in clean air
  Serial.println("Calibrating R0 in clean air...");
  R0 = calibrateR0();
  Serial.println("R0 Calibration Complete. R0 = " + String(R0));

  // After calibration, display initial "WiFi Connected" status and placeholder values on the OLED
  updateDisplay("WiFi Connected", 0.0, 0.0, 0.0, false);
}

void loop() {
  unsigned long currentTime = millis();
  timeClient.update();

  // Reconnect to Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    // Inform the user that we are reconnecting to Wi-Fi via OLED
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_ncenB08_tr);
    u8g2.drawStr(0, 10, "Reconnecting WiFi...");
    u8g2.sendBuffer();

    WiFi.begin(ssid, password);
    Serial.print("Reconnecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
      digitalWrite(YELLOW_LED, HIGH);
      delay(250);
      digitalWrite(YELLOW_LED, LOW);
      delay(250);
      Serial.print(".");
    }

    // Once reconnected, update LED and OLED
    digitalWrite(YELLOW_LED, LOW);
    Serial.println("\nReconnected to Wi-Fi");
    updateDisplay("WiFi Connected", 0.0, 0.0, 0.0, false);
  }

  // Read sensor data at specified intervals
  if (currentTime - lastReadTime >= readInterval) {
    readSensorData();
    lastReadTime = currentTime;
  }

  // Send batch data at specified intervals
  if (currentTime - lastSendTime >= sendInterval) {
    sendBatchData();
    lastSendTime = currentTime;
  }
}

float calibrateR0() {
  float val = 0;
  // Read the sensor multiple times to stabilize the R0 reading
  for (int i = 0; i < 50; i++) {
    float sensorValue = analogRead(gasSensorPin);
    float V_RL = sensorValue * (5.0 / 1023.0); // Convert ADC value to voltage
    float Rs = ((5.0 - V_RL) / V_RL) * RL;      // Calculate sensor resistance
    val += Rs;

    // Blink GREEN LED to indicate calibration in progress
    digitalWrite(GREEN_LED, HIGH);
    delay(250);
    digitalWrite(GREEN_LED, LOW);
    delay(250);
  }
  digitalWrite(GREEN_LED, LOW);

  // Average Rs and divide by typical ratio (9.8 for MQ-2 in clean air) to get R0
  val /= 50.0;
  return val / 9.8;
}

void readSensorData() {
  // Read the gas sensor and calculate gas levels
  float sensorValue = analogRead(gasSensorPin);
  float V_RL = sensorValue * (5.0 / 1023.0); 
  float Rs = ((5.0 - V_RL) / V_RL) * RL;
  float ratio = Rs / R0;

  // Convert ratio to concentration levels (approximate formulas)
  float coLevel = pow(10, (-0.38 * log10(ratio) + 1.20));
  float smokeLevel = pow(10, (-0.40 * log10(ratio) + 1.30));
  float lpgLevel = pow(10, (-0.47 * log10(ratio) + 1.35));

  // Determine if any gas exceeds threshold
  bool coHazard = coLevel > CO_THRESHOLD;
  bool smokeHazard = smokeLevel > SMOKE_THRESHOLD;
  bool lpgHazard = lpgLevel > LPG_THRESHOLD;
  bool hazard = coHazard || smokeHazard || lpgHazard;

  // Update LEDs and sound alarm if needed
  updateLEDs(hazard, (WiFi.status() == WL_CONNECTED));
  alarmBuzzer(coHazard, smokeHazard, lpgHazard);

  // Get the current timestamp from NTP
  char timestamp[25];
  time_t rawTime = timeClient.getEpochTime();
  if (rawTime > 0) {
    struct tm *timeinfo = gmtime(&rawTime);
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", timeinfo);
  } else {
    Serial.println("Error: Invalid NTP timestamp");
    return;
  }

  // Maintain a limited number of readings by removing the oldest if necessary
  if (sensorDataArray.size() >= maxReadings) {
    sensorDataArray.remove(0);
  }

  // Store the current reading in the JSON array
  JsonObject sensorData = sensorDataArray.createNestedObject();
  JsonObject sensorObj = sensorData.createNestedObject("sensor");
  sensorObj["macAddress"] = macAddress; 
  sensorData["timestamp"] = timestamp;
  sensorData["coLevel"] = coLevel;
  sensorData["smokeLevel"] = smokeLevel;
  sensorData["lpgLevel"] = lpgLevel;

  // Debug print to Serial
  Serial.println("Sensor data read:");
  serializeJsonPretty(sensorData, Serial);
  Serial.println();

  // Update OLED display with the new readings
  if (hazard) {
    updateDisplay("Hazard!", coLevel, smokeLevel, lpgLevel, true);
  } else {
    updateDisplay("All Clear", coLevel, smokeLevel, lpgLevel, false);
  }
}

void sendBatchData() {
  // Ensure Wi-Fi is connected before sending
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Error: Wi-Fi not connected");
    return;
  }

  // Ensure there is data to send
  if (sensorDataArray.size() == 0) {
    Serial.println("Error: No data to send. Array is empty.");
    return;
  }

  // Serialize the JSON data into a string
  String postData;
  serializeJson(sensorDataArray, postData);

  // Check serialization success
  if (postData.length() == 0 || postData == "null") {
    Serial.println("Error: Serialization failed.");
    return;
  }

  // Send HTTP POST request
  httpClient.beginRequest();
  httpClient.post(serverPath);
  httpClient.sendHeader("Content-Type", "application/json");
  httpClient.sendHeader("Content-Length", postData.length());
  httpClient.beginBody();
  httpClient.print(postData);
  httpClient.endRequest();

  // Get the response from the server
  int statusCode = httpClient.responseStatusCode();
  String response = httpClient.responseBody();

  Serial.println("Status code: " + String(statusCode));
  Serial.println("Response: " + response);

  // If data was successfully received by the server, clear local buffer
  if (statusCode == 200 || statusCode == 201) {
    sensorDataDoc.clear();
    sensorDataArray = sensorDataDoc.to<JsonArray>();
    updateDisplay("Data Sent", 0.0, 0.0, 0.0, false);
  } else {
    Serial.println("Error: Failed to send data. Retaining unsent data.");
    updateDisplay("Send Error", 0.0, 0.0, 0.0, false);
  }

  httpClient.stop();
}

void updateLEDs(bool hazard, bool wifiConnected) {
  // Hazard state: RED LED on, GREEN off
  if (hazard) {
    digitalWrite(RED_LED, HIGH);
    digitalWrite(GREEN_LED, LOW);
  } else {
    // No hazard: GREEN LED on, RED off
    digitalWrite(RED_LED, LOW);
    digitalWrite(GREEN_LED, HIGH);
  }

  // YELLOW LED indicates Wi-Fi status: on if disconnected, off if connected
  digitalWrite(YELLOW_LED, wifiConnected ? LOW : HIGH);
}

void alarmBuzzer(bool coHazard, bool smokeHazard, bool lpgHazard) {
  // If no hazards, no buzzer sound
  if (!coHazard && !smokeHazard && !lpgHazard) return;

  // Helper lambda to beep the buzzer a certain number of times
  auto beep = [&](int times) {
    for (int i = 0; i < times; i++) {
      digitalWrite(BUZZER_PIN, HIGH);
      delay(200);
      digitalWrite(BUZZER_PIN, LOW);
      delay(200);
    }
  };

  // Beep patterns for different hazards:
  // CO hazard: 1 beep
  // Smoke hazard: 2 beeps
  // LPG hazard: 3 beeps
  // If multiple hazards occur, they will beep one after another.
  if (coHazard) {
    beep(1);
  }
  if (smokeHazard) {
    beep(2);
  }
  if (lpgHazard) {
    beep(3);
  }
}

void updateDisplay(const char* statusMessage, float coVal, float smokeVal, float lpgVal, bool hazard) {
  // Clear the OLED buffer
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);

  // If hazard is true, we invert the background for the status line to highlight "Hazard!"
  // Since we cannot do colors, we'll visually differentiate by using a filled box and drawing text in it.
  if (hazard) {
    // Draw a filled rectangle and then draw the statusMessage in white on black
    u8g2.setDrawColor(1); // 1 = draw with pixel on
    u8g2.drawBox(0, 0, u8g2.getStrWidth(statusMessage) + 6, 14); 
    u8g2.setDrawColor(0); // 0 = draw with pixel off (inverse)
    u8g2.drawStr(3, 10, statusMessage);
    u8g2.setDrawColor(1); // Reset to normal draw color
  } else {
    // For "All Clear" or other normal messages, just draw as normal text
    u8g2.drawStr(0, 10, statusMessage);
  }

  // Display the sensor values (CO, Smoke, LPG)
  char buffer[32];
  snprintf(buffer, sizeof(buffer), "CO: %.2f ppm", coVal);
  u8g2.drawStr(0, 25, buffer);

  snprintf(buffer, sizeof(buffer), "Smoke: %.2f ppm", smokeVal);
  u8g2.drawStr(0, 40, buffer);

  snprintf(buffer, sizeof(buffer), "LPG: %.2f ppm", lpgVal);
  u8g2.drawStr(0, 55, buffer);

  // Send the updated buffer to the display
  u8g2.sendBuffer();
}