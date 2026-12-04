// nRF24L01+ wiring test for Teensy 4.1
// Wiring: CE=9, CSN=10, SCK=13, MOSI=11, MISO=12, VCC=3.3V, GND=GND
// Needs the "RF24" library by TMRh20 (Arduino Library Manager).
// Open the Serial Monitor at 115200 baud.

#include <SPI.h>
#include <RF24.h>

RF24 radio(9, 10);  // CE, CSN

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {}  // wait for Serial Monitor (max 3 s)

  Serial.println("nRF24L01+ wiring test");

  if (!radio.begin()) {
    Serial.println("FAIL: radio.begin() - check VCC, GND, CSN, SCK, MOSI, MISO");
    return;
  }

  if (!radio.isChipConnected()) {
    Serial.println("FAIL: chip not responding over SPI");
    return;
  }

  // Write a setting and read it back: proves both MOSI and MISO work.
  radio.setChannel(42);
  if (radio.getChannel() == 42) {
    Serial.println("PASS: SPI write/read OK");
  } else {
    Serial.println("FAIL: read-back mismatch - check MOSI/MISO, try shorter wires");
    return;
  }

  radio.setPALevel(RF24_PA_MIN);  // lowest power: safest for bench testing
  radio.printPrettyDetails();     // dumps all settings
  Serial.println("Done. CE and IRQ are tested in the two-radio example next.");
}

void loop() {}