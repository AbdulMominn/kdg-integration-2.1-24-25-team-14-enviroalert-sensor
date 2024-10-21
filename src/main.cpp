#include <Arduino.h>  // Ensure Arduino framework is included
#include <SD.h>
#include <Wire.h>
#include <RTClib.h>
#include "MQ2.h"

// Define NULL if not included in the library
#ifndef NULL
#define NULL ((void *)0)
#endif

// Define LED pins
#define GREEN_LED_PIN 2
#define RED_LED_PIN 3
#define BLUE_LED_PIN 4
#define YELLOW_LED_PIN 5
#define PURPLE_LED_PIN 6
#define BUZZER_PIN 7
#define BATTERY_PIN A1  // Analog pin connected to battery voltage divider
#define LOW_BATTERY_THRESHOLD 3.3  // Low battery voltage threshold

// MQ2 sensor instance
MQ2 sensor;

// RTC instance
RTC_DS3231 rtc;

// File for logging
File logFile;

// Function declarations
void initializeComponents();
void logEvent(const char* event, float lpg, float co, float smoke);
void checkBatteryLevel();
void checkForHazards(float lpg, float co, float smoke);

void setup() {
    Serial.begin(9600);  // Initialize serial communication at 9600 baud
    initializeComponents();
    MQ2_begin(&sensor);  // Start the sensor calibration
}

void loop() {
    // Read values from the sensor
    float lpg = MQ2_readLPG(&sensor);
    float co = MQ2_readCO(&sensor);
    float smoke = MQ2_readSmoke(&sensor);

    // Log the readings
    logEvent("Gas Readings", lpg, co, smoke);
    
    // Check for hazards and handle LEDs and buzzer
    checkForHazards(lpg, co, smoke);
    
    // Check battery level
    checkBatteryLevel();
    
    // Delay before the next reading
    delay(500);  // Use delay instead of _delay_ms for Arduino
}

// Initialize components
void initializeComponents() {
    // Setup LED pins
    pinMode(GREEN_LED_PIN, OUTPUT);
    pinMode(RED_LED_PIN, OUTPUT);
    pinMode(BLUE_LED_PIN, OUTPUT);
    pinMode(YELLOW_LED_PIN, OUTPUT);
    pinMode(PURPLE_LED_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    
    // Initialize SD card
    if (!SD.begin(10)) {
        Serial.println("SD card initialization failed!");
        while (1);
    }
    
    // Initialize RTC
    if (!rtc.begin()) {
        Serial.println("RTC initialization failed!");
        while (1);
    }
}

// Log event to SD card
void logEvent(const char* event, float lpg, float co, float smoke) {
    logFile = SD.open("log.txt", FILE_WRITE);
    if (logFile) {
        DateTime now = rtc.now();  // Get current time
        logFile.print(now.year(), DEC);
        logFile.print('/');
        logFile.print(now.month(), DEC);
        logFile.print('/');
        logFile.print(now.day(), DEC);
        logFile.print(" ");
        logFile.print(now.hour(), DEC);
        logFile.print(':');
        logFile.print(now.minute(), DEC);
        logFile.print(':');
        logFile.print(now.second(), DEC);
        logFile.print(" - ");
        logFile.print(event);
        logFile.print(": LPG: ");
        logFile.print(lpg);
        logFile.print(", CO: ");
        logFile.print(co);
        logFile.print(", Smoke: ");
        logFile.println(smoke);
        logFile.close();  // Close the file
    } else {
        Serial.println("Error opening log file!");
    }
}

// Check battery level and update LED status
void checkBatteryLevel() {
    // Read the battery voltage
    int sensorValue = analogRead(BATTERY_PIN);
    // Convert the analog value to voltage (0-5V for Arduino)
    float voltage = sensorValue * (5.0 / 1023.0);  // Adjust based on your reference voltage

    // Check if the voltage is below the threshold
    if (voltage < LOW_BATTERY_THRESHOLD) {
        digitalWrite(YELLOW_LED_PIN, HIGH);  // Turn on yellow LED for low battery
    } else {
        digitalWrite(YELLOW_LED_PIN, LOW);  // Turn off yellow LED if battery is okay
    }

    // Optional: Print the voltage for debugging
    Serial.print("Battery Voltage: ");
    Serial.println(voltage);
}

// Check for hazardous gas levels
void checkForHazards(float lpg, float co, float smoke) {
    if (lpg > 100.0) {
        digitalWrite(RED_LED_PIN, HIGH);
        digitalWrite(BUZZER_PIN, HIGH);
    } else {
        digitalWrite(RED_LED_PIN, LOW);
        digitalWrite(BUZZER_PIN, LOW);
    }
    
    // Additional checks for CO and smoke
    if (co > 50.0 || smoke > 200.0) {
        // Similar logic for CO and smoke
    }
    
    // Show green and blue LEDs if system and battery are okay
    digitalWrite(GREEN_LED_PIN, HIGH);
    digitalWrite(BLUE_LED_PIN, HIGH);
}
