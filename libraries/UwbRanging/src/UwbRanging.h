#pragma once

////////////////////////////////////////////////////////
// Distance measurement with DWM1000 modules, used by the robot (tag) and the anchors.
// Both sides must use the same settings => everything common is implemented here.
//
// The DW1000 headers define macros like TAG, POLL, RANGE => include them only in the cpp file.

#include <Arduino.h>

class UwbRanging
{
public:
  static const uint8_t MaxAnchors = 4; // limit of the DW1000 library (MAX_DEVICES)
  static const uint8_t TagId = 0x7D;

  // Typical value. +1 on one of the two devices => distance is 4.7 mm shorter
  static const uint16_t DefaultAntennaDelay = 16436;

  struct Pins
  {
    uint8_t cs;
    uint8_t irq;
    uint8_t rst;
    int8_t sck; // sck, miso, mosi: ignored on ESP8266 (fixed pins)
    int8_t miso;
    int8_t mosi;
  };

  typedef void (*RangeHandler)(uint16_t id, float distance, float rxPower); // distance in m, power in dBm
  typedef void (*DeviceHandler)(uint16_t id, bool isActive);

  // return false if no DWM1000 is connected
  static bool BeginTag(const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  // an anchor measures the distances to the other anchors, call BeginAnchor() again when finished
  static bool BeginSurvey(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  static bool BeginAnchor(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);

  // must be called at least every 1-2 ms, always from the same task
  static void Loop();

private:
  static bool BeginAsTag(uint8_t id, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  static bool Begin(const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
};
