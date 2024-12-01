#include <Arduino.h>
#include <WiFiS3.h>
#include <WiFiClient.h>
#include <ArduinoHttpClient.h>
#include <Wire.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>

// Wi-Fi credentials
const char* ssid = "Namek";           // Your Wi-Fi SSID
const char* password = "The Void";    // Your Wi-Fi Password

// Server details
const char* serverAddress = "192.168.0.3";       // Server IP address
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

char macAddress[18];  // MAC address storage

// Global WiFi and HTTP clients
WiFiClient wifiClient;                                       // Wi-Fi client
HttpClient httpClient(wifiClient, serverAddress, serverPort); // HTTP client

// Function prototypes
void printMemoryInfo();
void readSensorData();
void sendBatchData();

void setup() {
  Serial.begin(115200);  // Initialize serial communication at 115200 baud

  // Connect to Wi-Fi network
  WiFi.begin(ssid, password);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");  // Indicate connection progress
  }
  Serial.println("\nConnected to Wi-Fi");

  // Retrieve and format the MAC address
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(macAddress, sizeof(macAddress), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  // Serial.println("MAC Address: " + String(macAddress)); 

  timeClient.begin();  // Initialize the NTP client
}

void loop() {
  unsigned long currentTime = millis();  // Current time in milliseconds since the program started

  timeClient.update();  // Update the NTP client to get the current time

  // Reconnect to Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(ssid, password);
    while (WiFi.status() != WL_CONNECTED) {
      delay(500);
    }
    // Serial.println("Wi-Fi reconnected");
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

void readSensorData() {
  int gasSensorPin = A0;                // Analog pin connected to the gas sensor
  int sensorValue = analogRead(gasSensorPin);  // Read the analog value from the gas sensor

  // Convert sensor reading to voltage
  float voltage = sensorValue * (3.3 / 4095.0);  // For 12-bit ADC resolution
  float coLevel = voltage;     // Placeholder for CO level (custom calculation can be applied)
  float smokeLevel = voltage;  // Placeholder for smoke level
  float lpgLevel = voltage;    // Placeholder for LPG level

  char timestamp[25];                      // Buffer to store formatted timestamp
  time_t rawTime = timeClient.getEpochTime();  // Get the current epoch time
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
  sensorData["macAddress"] = macAddress;  // Add MAC address to the data
  sensorData["timestamp"] = timestamp;    // Add timestamp
  sensorData["coLevel"] = coLevel;        // Add CO level
  sensorData["smokeLevel"] = smokeLevel;  // Add smoke level
  sensorData["lpgLevel"] = lpgLevel;      // Add LPG level

  // Debug: Print the sensor data
  // Serial.println("Sensor data read:");
  // serializeJsonPretty(sensorData, Serial);
  // Serial.println();
  // printMemoryInfo();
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
    // printMemoryInfo();
    return;
  }

  // Debug: Print the payload being sent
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
  // Serial.println("Status code: " + String(statusCode));
  // Serial.println("Response: " + response);

  // Clear the data if the server successfully received it
  if (statusCode == 200 || statusCode == 201) {
    sensorDataDoc.clear();                         // Clear the JSON document
    sensorDataArray = sensorDataDoc.to<JsonArray>();  // Reinitialize the JSON array
  } else {
    Serial.println("Error: Failed to send data. Retaining unsent data.");  // Error handling for failed request
  }

  httpClient.stop();  // Close the HTTP connection

  // Debug: Print memory usage
  // printMemoryInfo();
}

void printMemoryInfo() {
  // Function to print memory usage information
  // Uncomment the following lines if your board supports free heap memory retrieval
  // #ifdef ESP32
  //   Serial.println("Free heap memory: " + String(ESP.getFreeHeap()));
  // #endif
  Serial.println("JSON document usage: " + String(sensorDataDoc.memoryUsage()) + "/" + String(sensorDataDoc.capacity()));
}