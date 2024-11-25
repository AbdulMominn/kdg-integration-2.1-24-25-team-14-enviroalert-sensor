#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFiS3.h>
#include <WiFiClient.h>
#include <ArduinoHttpClient.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>


#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// Wi-Fi credentials
const char* ssid = "Namek";
const char* password = "The Void";

// Server details
const char* serverAddress = "192.168.0.3";
const int serverPort = 8080;
const char* serverPath = "/api/sensor-data/data";

// Timing settings
unsigned long lastReadTime = 0;
unsigned long lastSendTime = 0;
const unsigned long readInterval = 5000;
const unsigned long sendInterval = 30000;

// Data buffer
const int maxReadings = 6;
StaticJsonDocument<2048> sensorDataDoc;
JsonArray sensorDataArray = sensorDataDoc.to<JsonArray>();

// NTP Client
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 3600);

// Define LED and buzzer pins
#define GREEN_LED_PIN 2
#define RED_LED_PIN 3
#define BLUE_LED_PIN 4
#define YELLOW_LED_PIN 5
#define PURPLE_LED_PIN 6
#define BUZZER_PIN 7
#define BATTERY_PIN A1  // Analog pin connected to battery voltage divider
#define LOW_BATTERY_THRESHOLD 3.3  // Low battery voltage threshold
#define RL_VALUE 10.0  // Load resistance in kilo-ohms
#define R0 10.0        // Base resistance (calibrated value)

// Function prototypes
void readSensorData();
void sendBatchData();
void initializeComponents();
void checkBatteryLevel();
void checkForHazards(float lpg, float co, float smoke);
void displayOLED(float lpg, float co, float smoke);
float calculateRs(int sensorValue);
void estimateGasConcentrations(float Rs);

void setup() {
    Serial.begin(115200);

    // Initialize components
    initializeComponents();

    // Initialize Wi-Fi
    WiFi.begin(ssid, password);
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print("Connecting WiFi...");
    display.display();

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    display.clearDisplay();
    display.setCursor(0, 0);
    display.print("WiFi Connected!");
    display.display();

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

    // Continuously check battery level
    checkBatteryLevel();
}

void initializeComponents() {
    // Setup LED and buzzer pins
    pinMode(GREEN_LED_PIN, OUTPUT);
    pinMode(RED_LED_PIN, OUTPUT);
    pinMode(BLUE_LED_PIN, OUTPUT);
    pinMode(YELLOW_LED_PIN, OUTPUT);
    pinMode(PURPLE_LED_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);

    digitalWrite(GREEN_LED_PIN, LOW);
    digitalWrite(RED_LED_PIN, LOW);
    digitalWrite(BLUE_LED_PIN, LOW);
    digitalWrite(YELLOW_LED_PIN, LOW);
    digitalWrite(PURPLE_LED_PIN, LOW);
    digitalWrite(BUZZER_PIN, LOW);

    //initialize OLED display
    if (!display.begin(0x3C)){ // Default I2C address for SH1106 is 0x3C
      Serial.println("OLED initialization failed");
      while(1); //stop execution if display initialization fails
    }

     display.clearDisplay();
     display.setTextSize(1);   // normal 1:1 pixel scale
     display.setTextColor(SSD1306_WHITE);
     display.setCursor(0,0);   // start at the top left
     display.println("Initializing....");
     display.display();
     delay(2000);

}

void readSensorData() {
    int gasSensorPin = A0;  // Use appropriate analog pin for MQ-2
    int sensorValue = analogRead(gasSensorPin);

    // Calculate Rs
    float Rs = calculateRs(sensorValue);

    // Estimate gas concentrations
    float lpg, co, smoke;
    estimateGasConcentrations(Rs);

    // Check for hazards
    checkForHazards(lpg, co, smoke);

    // Display data on the LCD
    displayOLED(lpg, co, smoke);

    // Create JSON object
    char timestamp[25];
    time_t rawTime = timeClient.getEpochTime();
    struct tm* timeinfo = gmtime(&rawTime);
    strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S", timeinfo);

    if (sensorDataArray.size() >= maxReadings) {
        sensorDataArray.remove(0);
    }

    JsonObject sensorData = sensorDataArray.createNestedObject();
    sensorData["timestamp"] = timestamp;
    sensorData["coLevel"] = co;
    sensorData["smokeLevel"] = smoke;
    sensorData["lpgLevel"] = lpg;

    Serial.println("Sensor data read:");
    serializeJsonPretty(sensorData, Serial);
}

void checkForHazards(float lpg, float co, float smoke) {
    bool hazardDetected = false;

    if (lpg > 100.0) {
        digitalWrite(RED_LED_PIN, HIGH);
        hazardDetected = true;
    } else {
        digitalWrite(RED_LED_PIN, LOW);
    }

    if (co > 50.0 || smoke > 200.0) {
        digitalWrite(PURPLE_LED_PIN, HIGH);
        hazardDetected = true;
    } else {
        digitalWrite(PURPLE_LED_PIN, LOW);
    }

    if (hazardDetected) {
        digitalWrite(BUZZER_PIN, HIGH);
        display.setCursor(0, 1);
        display.print("Hazard Detected!");
    } else {
        digitalWrite(BUZZER_PIN, LOW);
    }

    if (!hazardDetected) {
        digitalWrite(GREEN_LED_PIN, HIGH);
        digitalWrite(BLUE_LED_PIN, HIGH);
    } else {
        digitalWrite(GREEN_LED_PIN, LOW);
        digitalWrite(BLUE_LED_PIN, LOW);
    }
}

float calculateRs(int sensorValue) {
    float sensorVoltage = sensorValue * (5.0 / 1023.0); // Convert analog value to voltage
    return (5.0 - sensorVoltage) / sensorVoltage * RL_VALUE;
}

void estimateGasConcentrations(float Rs) {
    float lpg = pow(10, ((log10(Rs / R0) - 1.7) / -0.47));
    float co = pow(10, ((log10(Rs / R0) - 1.0) / -0.35));
    float smoke = pow(10, ((log10(Rs / R0) - 0.5) / -0.20));
}

void checkBatteryLevel() {
    int sensorValue = analogRead(BATTERY_PIN);
    float voltage = sensorValue * (5.0 / 1023.0);

    if (voltage < LOW_BATTERY_THRESHOLD) {
        digitalWrite(YELLOW_LED_PIN, HIGH);
        display.setCursor(0, 1);
        display.print("Battery Low!");
    } else {
        digitalWrite(YELLOW_LED_PIN, LOW);
    }

    Serial.print("Battery Voltage: ");
    Serial.println(voltage);
}

void sendBatchData() {
    if (WiFi.status() == WL_CONNECTED) {
        WiFiClient wifiClient;
        HttpClient httpClient(wifiClient, serverAddress, serverPort);

        String postData;
        serializeJson(sensorDataArray, postData);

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

        httpClient.stop();
        sensorDataArray.clear();
    } else {
        Serial.println("Error: Wi-Fi not connected");
    }
}

void displayOLED(float lpg, float co, float smoke) {
    display.clearDisplay();
    display.setCursor(0, 0);
    display.setTextSize(1); // Small text size
    display.println("Gas Levels:");
    display.setTextSize(2); // Larger text size for values
    display.setCursor(0, 15);
    display.print("LPG: ");
    display.print(lpg, 1); // 1 decimal place
    display.println("ppm");
    display.setCursor(0, 35);
    display.print("CO: ");
    display.print(co, 1);
    display.println("ppm");
    display.setCursor(0, 55);
    display.print("Smoke: ");
    display.print(smoke, 1);
    display.println("ppm");
    display.display();
}

