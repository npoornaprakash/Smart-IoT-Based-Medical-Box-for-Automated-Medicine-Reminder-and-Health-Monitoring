// Smart Medicine Box - Send Data Only on Change
// Board: Arduino Nano

#include <SoftwareSerial.h>
SoftwareSerial espSerial(2, 3); // RX, TX (Nano pins 2=RX, 3=TX)

const int dayPins[7] = {A0, A1, A2, A3, A4, A5, A6};

// Expected analog ranges for each compartment (adjust after calibration)
struct Compartment {
  int minVal;
  int maxVal;
};

Compartment compartments[3] = {
  {800, 1023}, // Morning (220Ω)
  {450, 650},  // Afternoon (10kΩ)
  {150, 300}   // Night (47kΩ)
};

String lastSent = ""; // Stores last sent data

void setup() {
  Serial.begin(9600);     // For debugging on PC
  espSerial.begin(9600);  // For ESP communication
  Serial.println("Smart Medicine Box Started...");
}

void loop() {
  int activeDays = 0;
  String codeToSend = "";

  // Scan all 7 days
  for (int i = 0; i < 7; i++) {
    int val = analogRead(dayPins[i]);

    if (val > 50) { // ignore noise
      for (int j = 0; j < 3; j++) {
        if (val >= compartments[j].minVal && val <= compartments[j].maxVal) {
          activeDays++;
          if (activeDays == 1) {
            codeToSend = String(i) + "-" + String(j); 
            // Example: "0-0" (Sunday Morning), "6-2" (Saturday Night)
          }
        }
      }
    }
  }

  // Decide what to send
  String currentState;
  if (activeDays == 1) {
    currentState = codeToSend; // single compartment open
  } 
  else if (activeDays > 1) {
    currentState = "ALERT"; // multiple compartments open
  } 
  else {
    currentState = "NONE"; // no compartment open
  }

  // Only send if state changes
  if (currentState != lastSent) {
    Serial.println("Sending: " + currentState);
    espSerial.println(currentState);
    lastSent = currentState;
  }

  delay(200); // small debounce
}
