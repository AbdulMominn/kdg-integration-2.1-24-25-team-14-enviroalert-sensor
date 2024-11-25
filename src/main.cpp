#include <Arduino.h>
#include <WiFiS3.h>
#include <WiFiClient.h>
#include <ArduinoHttpClient.h>
#include <Wire.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

// Wi-Fi credentials
const char* ssid = "Namek";         // Replace with your Wi-Fi SSID
const char* password = "The Void"; // Replace with your Wi-Fi password

// Server details
const char* serverAddress = "192.168.0.3"; // Replace with your server's IP address
const int serverPort = 8080;
const char* serverPath = "/api/sensor-data/data";

// Timing settings
unsigned long lastReadTime = 0;
unsigned long lastSendTime = 0;
const unsigned long readInterval = 5000;    // 5 seconds for reading
const unsigned long sendInterval = 30000;   // 30 seconds for sending batch data

// Data buffer
const int maxReadings = 6;
StaticJsonDocument<2048> sensorDataDoc;
JsonArray sensorDataArray = sensorDataDoc.to<JsonArray>();  // Initialize JsonArray

// NTP Client
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600); // Adjust timezone offset as needed (3600 for GMT+1)

// Global variable to store the MAC address
char macAddress[18]; // MAC address format: XX:XX:XX:XX:XX:XX

// Function prototypes
void readSensorData();
void sendBatchData();

void setup() {
  Serial.begin(115200);

  // Initialize Wi-Fi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to Wi-Fi");

  // Get and store the MAC address
  uint8_t mac[6];
  WiFi.macAddress(mac); // Retrieve the MAC address

  // Format the MAC address as a string
  snprintf(macAddress, sizeof(macAddress), "%02X:%02X:%02X:%02X:%02X:%02X",
          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  Serial.println("Device MAC Address: " + String(macAddress));

  // Initialize NTP Client
  timeClient.begin();
}

void loop() {
  unsigned long currentTime = millis();

  // Update time
  timeClient.update();

  // Read sensor data every 5 seconds
  if (currentTime - lastReadTime >= readInterval) {
    readSensorData();
    lastReadTime = currentTime;
  }

  // Send data every 30 seconds
  if (currentTime - lastSendTime >= sendInterval) {
    sendBatchData();
    lastSendTime = currentTime;
  }
}

void readSensorData() {
  int gasSensorPin = A0;  // Use appropriate analog pin for the Uno R4 WiFi
  int sensorValue = analogRead(gasSensorPin);  // Read the raw sensor value from MQ-2

  // Process raw sensor value to get CO, Smoke, LPG levels
  float voltage = sensorValue * (3.3 / 4095.0); // Adjust ADC resolution if necessary
  float coLevel = voltage;
  float smokeLevel = voltage;
  float lpgLevel = voltage;

  // Get current timestamp in ISO 8601 format
  char timestamp[25];
  time_t rawTime = timeClient.getEpochTime();
  struct tm *timeinfo = gmtime(&rawTime);
  strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", timeinfo);

  // Limit the array size
  if (sensorDataArray.size() >= maxReadings) {
    sensorDataArray.remove(0);  // Remove oldest entry
  }

  // Create JSON object for the current reading
  JsonObject sensorData = sensorDataArray.createNestedObject();
  sensorData["timestamp"] = timestamp;
  sensorData["macAddress"] = macAddress;
  sensorData["coLevel"] = coLevel;
  sensorData["smokeLevel"] = smokeLevel;
  sensorData["lpgLevel"] = lpgLevel;

  Serial.println("Sensor data read and stored:");
  serializeJsonPretty(sensorData, Serial);
  Serial.println();
}

void sendBatchData() {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient wifiClient;
    HttpClient httpClient(wifiClient, serverAddress, serverPort);

    // Convert JSON array to string
    String postData;
    serializeJson(sensorDataArray, postData);

    // Print the payload
    //Serial.println("Sending payload:");
    //Serial.println(postData);

    // Make HTTP POST request
    httpClient.beginRequest();
    httpClient.post(serverPath);
    httpClient.sendHeader("Content-Type", "application/json");
    httpClient.sendHeader("Content-Length", postData.length());
    httpClient.beginBody();
    httpClient.print(postData);
    httpClient.endRequest();

    int statusCode = httpClient.responseStatusCode();
    String response = httpClient.responseBody();

    Serial.println("Status code: " + String(statusCode));
    Serial.println("Response: " + response);

    // Close connection
    httpClient.stop();

    // Clear the sensor data array after sending
    sensorDataArray.clear();
  } else {
    Serial.println("Error: Wi-Fi not connected");
  }
}
