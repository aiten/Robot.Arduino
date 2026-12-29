#pragma once

////////////////////////////////////////////////////////
// Distance measurement with DWM1000 modules, used by the robot (tag) and the anchors.
// Both sides must use the same settings => everything common is implemented here.
//
// The DW1000 headers define macros like TAG, POLL, RANGE => include them only in the cpp file.
//
// More than one car: each car has its own number (1..MaxCars) => own tag id and own time slot.
// One ranging round of a car must not overlap with the round of another car,
// because an anchor can only handle one round at a time.
// All cars use the same clock: the TSF timer of the WiFi access point (synchronized by the beacons),
// see SetTimeSlot(). Without WiFi the car uses its own clock => collisions are possible.

#include <Arduino.h>

////////////////////////////////////////////////////////
// Settings: must be the same for the cars and the anchors (all sketches use this file)

// Number of time slots = max. number of cars driving at the same time.
// Fewer slots => more positions per second for each car.
#ifndef UWB_MAX_CARS
#define UWB_MAX_CARS 4
#endif

// 0: 110 kbit/s, long range, robust (default of the DW1000 examples)
// 1: 6.8 Mbit/s, shorter messages => shorter time slots => more positions per second (not tested yet!)
#ifndef UWB_FAST_MODE
#define UWB_FAST_MODE 0
#endif

////////////////////////////////////////////////////////

class UwbRanging
{
public:
  static const uint8_t MaxAnchors = 4; // limit of the DW1000 library (MAX_DEVICES)
  static const uint8_t MaxCars = UWB_MAX_CARS;

  // id (first byte of the address): anchors 1..MaxAnchors, cars FirstCarId..
  static const uint8_t FirstCarId = 0x11;

  // Typical value. +1 on one of the two devices => distance is 4.7 mm shorter
  static const uint16_t DefaultAntennaDelay = 16436;

  // One round: POLL, 4 x POLL_ACK, RANGE, 4 x RANGE_REPORT.
  // The answers of the anchors must not overlap: step > duration of a message + reaction time (1-2 ms, polled)
#if UWB_FAST_MODE
  // message (90 bytes) ~0.3 ms => round with 4 anchors ~25 ms
  static const uint16_t ReplyFirstUs = 2000;
  static const uint16_t ReplyStepUs = 2000;
  static const uint16_t SlotTimeMs = 30;
#else
  // message (90 bytes, preamble 2048) ~10 ms => round with 4 anchors ~150 ms
  // same timing as the original DW1000 library
  static const uint16_t ReplyFirstUs = 7000;
  static const uint16_t ReplyStepUs = 14000;
  static const uint16_t SlotTimeMs = 160;
#endif

  // one round of all cars: each car gets 1000 / FrameTimeMs positions per second
  static const uint16_t FrameTimeMs = SlotTimeMs * MaxCars;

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
  typedef uint64_t (*ClockUs)(); // common clock of all cars in us

  static bool IsCar(uint16_t id)
  {
    return id >= FirstCarId && id < FirstCarId + MaxCars;
  }

  // 1..MaxCars
  static uint8_t ToCarNr(uint16_t id)
  {
    return id - FirstCarId + 1;
  }

  // carNr: 1..MaxCars, clock: common clock for the time slots
  // return false if no DWM1000 is connected
  static bool BeginTag(uint8_t carNr, ClockUs clock, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  // an anchor measures the distances to the other anchors, call BeginAnchor() again when finished
  static bool BeginSurvey(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  static bool BeginAnchor(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);

  // must be called at least every 1-2 ms, always from the same task
  static void Loop();

private:
  static bool BeginAsTag(uint8_t id, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  static bool Begin(const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice);
  static void PollTimeSlot();
};
