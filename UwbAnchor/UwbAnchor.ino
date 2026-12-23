// Fixed UWB station (DWM1000) to measure the distance to the car (Robot4WD).
// At least 3 anchors, not in one line, are required to calculate the position.
// No WiFi is required.

#include "Config.h"

void OnRange(uint16_t id, float distance, float rxPower)
{
  Serial.printf("UWB: anchor=%u, distance=%.2f m, power=%.1f dBm\n", (uint)ANCHOR_ID, distance, rxPower);
}

void OnDevice(uint16_t id, bool isActive)
{
  Serial.printf("UWB: car %s\n", isActive ? "found" : "lost");
}

void setup(void)
{
  Serial.begin(115200);

  static const UwbRanging::Pins pins = {PIN_UWB_CS, PIN_UWB_IRQ, PIN_UWB_RST, PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI};

  while (!UwbRanging::BeginAnchor(ANCHOR_ID, pins, UWB_ANTENNA_DELAY, OnRange, OnDevice))
  {
    Serial.println("UWB: no DWM1000 found");
    delay(2000);
  }

  Serial.printf("UWB: anchor %u started\n", (uint)ANCHOR_ID);
}

void loop(void)
{
  UwbRanging::Loop();
}
