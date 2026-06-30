#include <Arduino.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>

// Provide the token generation process info.
#include "addons/TokenHelper.h"
// Provide the RTDB helper.
#include "addons/RTDBHelper.h"

// --- CONFIGURATION ---
const char* WIFI_SSID = "wla4b00b7- 4g";
const char* WIFI_PASSWORD = "91194479";
const char* FIREBASE_URL = "https://ai-careon-first-version-default-rtdb.europe-west1.firebasedatabase.app/";
const char* FIREBASE_AUTH = "RoaVDOfdaQsoZ38bedaU4IjmaMGaFnEzA6HrqVVQ";

// --- CLINICAL THRESHOLDS ---
const float PRESSURE_THRESHOLD = 32.0; // mmHg (Capillary Closing Pressure)
const unsigned long TIME_CAUTION = 10;   // 10 sec for demo (Real: 60 min)
const unsigned long TIME_DANGER  = 20;   // 20 sec for demo (Real: 120 min)
const unsigned long TIME_CRITICAL = 30;  // 30 sec for demo (Real: 180 min)

// --- TIMERS (Schedules) ---
unsigned long prevMillisSensing = 0;
const long intervalSensing = 1000;    // 1 second
unsigned long prevMillisLogic = 0;
const long intervalLogic = 5000;     // 5 seconds
unsigned long prevMillisCloud = 0;
const long intervalCloud = 10000;    // 10 seconds (Faster for testing)

// --- SYSTEM STATE ---
float simPressure = 30.0; 
float simHumidity = 65.0; 
String currentRisk = "SAFE";
unsigned long ischemiaStartTime = 0; 
bool pumpActive = false;

// Firebase Objects
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// --- FUNCTION PROTOTYPES ---
void readSensors();
void evaluateRisk();
void updateCloud();
void handleActuators();

void setup() {
    Serial.begin(115200);
    
    Serial.print("Connecting to WiFi");
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    Serial.println("\nWiFi Connected!");

    // Firebase Setup
    config.database_url = FIREBASE_URL;
    config.signer.tokens.legacy_token = FIREBASE_AUTH;
    Firebase.begin(&config, &auth);
    Firebase.reconnectWiFi(true);
    
    Serial.println("System Ready. Monitoring Patient...");
}

void loop() {
    unsigned long currentMillis = millis();

    if (currentMillis - prevMillisSensing >= intervalSensing) {
        prevMillisSensing = currentMillis;
        readSensors();
    }

    if (currentMillis - prevMillisLogic >= intervalLogic) {
        prevMillisLogic = currentMillis;
        evaluateRisk();
    }

    if (currentMillis - prevMillisCloud >= intervalCloud) {
        prevMillisCloud = currentMillis;
        updateCloud();
    }

    handleActuators();
}

void readSensors() {
    // SIMULATION: Fluctuates pressure to test all risk levels
    simPressure += random(2, 4); 
    if(simPressure < 0) simPressure = 0;
    if(simPressure > 80) simPressure = 80;
    
    Serial.printf("Sensing -> Pressure: %.2f mmHg | Hum: %.2f%%\n", simPressure, simHumidity);
}

void evaluateRisk() {
    Serial.println("--- Evaluating Risk ---");

    if (simPressure > PRESSURE_THRESHOLD) {
        if (ischemiaStartTime == 0) {
            ischemiaStartTime = millis(); 
            Serial.println("Ischemia detected! Timer started.");
        }

        unsigned long elapsedSeconds = (millis() - ischemiaStartTime) / 1000;
        Serial.printf("Time under pressure: %lu seconds\n", elapsedSeconds);

        if (elapsedSeconds >= TIME_CRITICAL) {
            currentRisk = "CRITICAL";
        } else if (elapsedSeconds >= TIME_DANGER) {
            currentRisk = "DANGER";
        } else if (elapsedSeconds >= TIME_CAUTION) {
            currentRisk = "CAUTION";
        } else {
            currentRisk = "SAFE (Wait for duration)";
        }
    } else {
        ischemiaStartTime = 0;
        currentRisk = "SAFE";
        Serial.println("Pressure safe. Timer reset.");
    }
    Serial.printf("Final State: %s\n", currentRisk.c_str());
    Serial.println("-----------------------");
}

void updateCloud() {
    if (Firebase.ready()) {
        Serial.println("Pushing data to Firebase...");
        
        // MATCHING THE WEBSITE KEYS EXACTLY:
        
        // 1. Risk -> risk_score (We map the label to a number for the gauge)
        float score = 0;
        if (currentRisk == "CRITICAL") score = 90;
        else if (currentRisk == "DANGER") score = 70;
        else if (currentRisk == "CAUTION") score = 45;
        else score = 15;
        
        Firebase.RTDB.setFloat(&fbdo, "/patients/patient_001/latest/risk_score", score);
        
        // 2. Pressure -> fsr_raw
        Firebase.RTDB.setFloat(&fbdo, "/patients/patient_001/latest/fsr_raw", simPressure);
        
        // 3. Humidity -> humidity
        Firebase.RTDB.setFloat(&fbdo, "/patients/patient_001/latest/humidity", simHumidity);
        
        // 4. Timestamp
        Firebase.RTDB.setInt(&fbdo, "/patients/patient_001/latest/timestamp", millis());
        
        Serial.println("Cloud Update Successful!");
    }
}

void handleActuators() {
    if (currentRisk == "DANGER" || currentRisk == "CRITICAL") {
        pumpActive = true;
    } else {
        pumpActive = false;
    }
}
