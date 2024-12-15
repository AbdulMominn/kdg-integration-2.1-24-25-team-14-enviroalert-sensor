#include <Arduino.h>
#include <WiFiS3.h>
#include <WiFiClient.h>
#include <ArduinoHttpClient.h>
#include <Wire.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

// Wi-Fi credentials
const char* ssid = "KdG-iDev";           // Your Wi-Fi SSID //KdG-iDev
const char* password = "The Void";    // Your Wi-Fi Password 

// Server details
const char* serverAddress = "10.134.178.164";       // Server IP address //10.134.178.164
const int serverPort = 8080;                     // Server port
const char* serverPath = "/api/sensor-data/data"; // API endpoint

// Timing settings
unsigned long lastReadTime = 0;    // Last time sensor was read
unsigned long lastSendTime = 0;    // Last time data was sent
const unsigned long readInterval = 5000;    // Sensor read interval (5 seconds)
const unsigned long sendInterval = 30000;   // Data send interval (30 seconds)

// Data buffer
const int maxReadings = 6;                          // Maximum number of readings to store
DynamicJsonDocument sensorDataDoc(8192);            // JSON document with increased buffer size
JsonArray sensorDataArray = sensorDataDoc.to<JsonArray>();  // JSON array to store sensor data

// NTP Client
WiFiUDP ntpUDP;                                      // UDP client for NTP
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600);  // NTP client (offset of 3600 seconds for timezone adjustment)

// Predefined MAC Address (Ensure this is a valid and unique MAC address)
const char predefinedMACAddress[] = "AA:BB:CC:DD:EE:FF"; // Example MAC Address

// Global MAC Address Pointer
const char* macAddress = predefinedMACAddress; // Assign the predefined MAC address globally

// Global WiFi and HTTP clients
WiFiClient wifiClient;                                       // Wi-Fi client
HttpClient httpClient(wifiClient, serverAddress, serverPort); // HTTP client

// Sensor-related constants
const int gasSensorPin = A0; // Analog pin connected to the gas sensor
const float RL = 10.0;       // Load resistor value in kilo-ohms
float R0 = 10.0;             // Baseline resistance, calibrated in clean air

// LED Pins
const int RED_LED = 2;     // Red LED for hazards
const int YELLOW_LED = 3;  // Yellow LED for normal conditions
const int GREEN_LED = 4;   // Green LED for warnings or Wi-Fi status

// Function prototypes
void readSensorData();
void sendBatchData();
float calibrateR0();
void updateLEDs(bool hazard, bool wifiConnected);

void setup() {
  Serial.begin(115200);  // Initialize serial communication at 115200 baud

  // Initialize LEDs
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);

  // Turn off all LEDs initially
  digitalWrite(RED_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);
  digitalWrite(GREEN_LED, LOW);

  // Print the predefined MAC address for verification
  Serial.print("Using Predetermined MAC Address: ");
  Serial.println(macAddress);

  // Connect to Wi-Fi network
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");

  // Blink yellow LED while connecting to Wi-Fi
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(YELLOW_LED, HIGH); // Turn on yellow LED
    delay(250);                     // Wait for 250ms
    digitalWrite(YELLOW_LED, LOW);  // Turn off yellow LED
    delay(250);                     // Wait for another 250ms
    Serial.print(".");              // Indicate connection progress
  }

  digitalWrite(YELLOW_LED, LOW); // Turn off yellow LED once connected
  Serial.println("\nConnected to Wi-Fi");
/*
  // Retrieve and format the MAC address
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(macAddress, sizeof(macAddress), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
*/
  timeClient.begin();  // Initialize the NTP client

  // Calibrate R0 in clean air
  Serial.println("Calibrating R0 in clean air...");
  R0 = calibrateR0();
  Serial.println("R0 Calibration Complete. R0 = " + String(R0));
}

void loop() {
  unsigned long currentTime = millis();  // Current time in milliseconds since the program started

  timeClient.update();  // Update the NTP client to get the current time

  // Reconnect to Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(ssid, password); // Attempt to reconnect to Wi-Fi
    Serial.print("Reconnecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
      digitalWrite(YELLOW_LED, HIGH); // Turn on yellow LED
      delay(250);                     // Wait for 250ms
      digitalWrite(YELLOW_LED, LOW);  // Turn off yellow LED
      delay(250);                     // Wait for another 250ms
      Serial.print(".");              // Indicate reconnection progress
    }
    digitalWrite(YELLOW_LED, LOW); // Turn off yellow LED once reconnected
    Serial.println("\nReconnected to Wi-Fi");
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
  for (int i = 0; i < 50; i++) {
    float sensorValue = analogRead(gasSensorPin);
    float V_RL = sensorValue * (5.0 / 1023.0); // Convert ADC value to voltage
    float Rs = ((5.0 - V_RL) / V_RL) * RL;     // Calculate Rs
    val += Rs;
    digitalWrite(GREEN_LED, HIGH);
    delay(500);
    digitalWrite(GREEN_LED, LOW);
  }
  digitalWrite(GREEN_LED, LOW);
  val /= 50.0;
  return val / 9.8; // 9.8 is the typical Rs/R0 ratio in clean air for MQ-2
}

void readSensorData() {
  float sensorValue = analogRead(gasSensorPin);
  float V_RL = sensorValue * (5.0 / 1023.0); // Convert ADC value to voltage
  float Rs = ((5.0 - V_RL) / V_RL) * RL;     // Calculate Rs
  float ratio = Rs / R0;                     // Calculate Rs/R0 ratio

  // Calculations for gas levels
  float coLevel = pow(10, (-0.38 * log10(ratio) + 1.20));
  float smokeLevel = pow(10, (-0.40 * log10(ratio) + 1.30));
  float lpgLevel = pow(10, (-0.47 * log10(ratio) + 1.35));

  // Check for hazards
  bool hazard = (lpgLevel > 100.0 || coLevel > 50.0 || smokeLevel > 200.0);

  // Update LEDs
  updateLEDs(hazard, WiFi.status() == WL_CONNECTED);

  char timestamp[25];                         // Buffer to store formatted timestamp
  time_t rawTime = timeClient.getEpochTime(); // Get the current epoch time
  if (rawTime > 0) {
    struct tm *timeinfo = gmtime(&rawTime);  // Convert epoch time to time structure
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", timeinfo);  // Format timestamp
  } else {
    Serial.println("Error: Invalid NTP timestamp");  // Error handling for invalid time
    return;
  }

  // Maintain the maximum number of readings
  if (sensorDataArray.size() >= maxReadings) {
    sensorDataArray.remove(0);  // Remove the oldest reading
  }

  // Create a new JSON object for the current sensor reading
  JsonObject sensorData = sensorDataArray.createNestedObject();

  // Create a nested object for the sensor
  JsonObject sensorObj = sensorData.createNestedObject("sensor");
  sensorObj["macAddress"] = macAddress;  // Put predefined MAC address inside the sensor object
  sensorData["timestamp"] = timestamp;    // Add timestamp
  sensorData["coLevel"] = coLevel;        // Add CO level
  sensorData["smokeLevel"] = smokeLevel;  // Add smoke level
  sensorData["lpgLevel"] = lpgLevel;      // Add LPG level

  // Debug: Print the sensor data
  Serial.println("Sensor data read:");
  serializeJsonPretty(sensorData, Serial);
  Serial.println();
}

void sendBatchData() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Error: Wi-Fi not connected");  // Error handling for Wi-Fi connection
    return;
  }

  if (sensorDataArray.size() == 0) {
    Serial.println("Error: No data to send. Array is empty.");  // Error handling for empty data array
    return;
  }

  // Serialize the JSON array to a string
  String postData;
  serializeJson(sensorDataArray, postData);

  // Check if serialization was successful
  if (postData.length() == 0 || postData == "null") {
    Serial.println("Error: Serialization failed. Data might be corrupted.");
    // Debug: Print the corrupted data
    // serializeJsonPretty(sensorDataArray, Serial);
    // printMemoryInfo(); // Uncomment if you have a memory info function
    return;
  }

  // Debug: Print the payload being sent (uncomment for debugging)
  // Serial.println("Sending payload:");
  // Serial.println(postData);

  // Send HTTP POST request to the server
  httpClient.beginRequest();
  httpClient.post(serverPath);
  httpClient.sendHeader("Content-Type", "application/json");
  httpClient.sendHeader("Content-Length", postData.length());
  httpClient.beginBody();
  httpClient.print(postData);  // Send the data
  httpClient.endRequest();

  // Get the response status code and body
  int statusCode = httpClient.responseStatusCode();
  String response = httpClient.responseBody();

  // Debug: Print the response
  Serial.println("Status code: " + String(statusCode));
  Serial.println("Response: " + response);

  // Clear the data if the server successfully received it
  if (statusCode == 200 || statusCode == 201) {
    sensorDataDoc.clear();                         // Clear the JSON document
    sensorDataArray = sensorDataDoc.to<JsonArray>();  // Reinitialize the JSON array
  } else {
    Serial.println("Error: Failed to send data. Retaining unsent data.");  // Error handling for failed request
  }

  httpClient.stop();
}

void updateLEDs(bool hazard, bool wifiConnected) {
  if (hazard) {
    digitalWrite(RED_LED, HIGH);
    digitalWrite(GREEN_LED, LOW);
  } else {
    digitalWrite(RED_LED, LOW);
    digitalWrite(GREEN_LED, HIGH);
  }

  digitalWrite(YELLOW_LED, wifiConnected ? LOW : HIGH); // Yellow LED indicates Wi-Fi status
}