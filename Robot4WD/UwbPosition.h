#pragma once

//////////////////////////////////////////

#include "Config.h"
#include <Trilateration.h>
#include <UwbRanging.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <esp_wifi.h>

//////////////////////////////////////////
// DWM1000: calculates the position from the distances to the anchors (Sketch UwbAnchor)
//
// - runs in its own task: the messages must be answered within some ms
// - the anchors send their position with the MQTT discovery => SetAnchor()
// - optional: if no DWM1000 is found, IsPresent() returns false
// - more than one car: each car needs its own number (setup page) => time slot, see UwbRanging.h

class UwbPosition
{
public:
  // carNr: 1..UwbRanging::MaxCars
  bool Setup(uint8_t carNr)
  {
    _instance = this;

    static const UwbRanging::Pins pins = {PIN_UWB_CS, PIN_UWB_IRQ, PIN_UWB_RST, PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI};

    _isPresent = UwbRanging::BeginTag(
        carNr, CommonClockUs,                                                          //
        pins, UWB_ANTENNA_DELAY,                                                       //
        [](uint16_t id, float distance, float) { _instance->OnRange(id, distance); }, //
        [](uint16_t id, bool isActive) { Serial.printf("UWB: anchor %u %s\n", id, isActive ? "found" : "lost"); });

    if (_isPresent)
    {
      Serial.printf("UWB: DWM1000 found, car %u: time slot %u of %u, %u ms\n", (uint)carNr, (uint)carNr, (uint)UwbRanging::MaxCars, (uint)UwbRanging::SlotTimeMs);
    }
    else
    {
      Serial.println("UWB: no DWM1000 found");
    }

    if (_isPresent)
    {
      // same core as loop() (priority 1), but higher priority
      xTaskCreatePinnedToCore(
          [](void *) {
            while (true)
            {
              UwbRanging::Loop();
              vTaskDelay(1);
            }
          },
          "uwb", 4096, nullptr, 2, nullptr, 1);
    }
    return _isPresent;
  }

  bool IsPresent() const
  {
    return _isPresent;
  }

  // position of an anchor in m, z: relative to anchor 1
  void SetAnchor(uint8_t id, float x, float y, float z)
  {
    if (id < 1 || id > AnchorCount)
    {
      return;
    }

    Anchor anchor = {true, x, y, z};

    portENTER_CRITICAL(&_lock);
    auto &old = _anchors[id - 1];
    bool isChanged = !old.isKnown || old.x != x || old.y != y || old.z != z;
    old = anchor;
    portEXIT_CRITICAL(&_lock);

    if (isChanged)
    {
      Serial.printf("UWB: position of anchor %u: x=%.2f, y=%.2f, z=%.2f\n", (uint)id, x, y, z);
    }
  }

  // x, y in m, error: mean deviation of the distances in m
  // return false: not present or no current position (at least 3 anchors are required)
  bool GetPosition(float &x, float &y, float &error)
  {
    uint32_t time;
    return GetPosition(x, y, error, time);
  }

  // time: millis() of the calculation => detect a new position
  bool GetPosition(float &x, float &y, float &error, uint32_t &time)
  {
    portENTER_CRITICAL(&_lock);
    x = _x;
    y = _y;
    error = _error;
    time = _positionTime;
    bool isValid = _hasPosition && millis() - _positionTime < MaxAge;
    portEXIT_CRITICAL(&_lock);
    return isValid;
  }

  void PrintDistances()
  {
    for (uint8_t i = 0; i < AnchorCount; i++)
    {
      if (IsCurrent(i))
      {
        Serial.printf(" %u=%.2fm%s", (uint)(i + 1), (float)_distance[i], _anchors[i].isKnown ? "" : "(position unknown)");
      }
    }
  }

private:
  struct Anchor
  {
    bool isKnown; // position received
    float x;
    float y;
    float z;
  };

  static const uint8_t AnchorCount = UwbRanging::MaxAnchors;

  Anchor _anchors[AnchorCount] = {}; // index = id - 1, protected by _lock

  static const uint32_t MaxAge = 1000; // ms

  static inline UwbPosition *_instance = nullptr;

  bool _isPresent = false;

  volatile float _distance[AnchorCount] = {};
  volatile uint32_t _distanceTime[AnchorCount] = {}; // 0: no distance

  portMUX_TYPE _lock = portMUX_INITIALIZER_UNLOCKED;
  bool _hasPosition = false;
  float _x = 0;
  float _y = 0;
  float _error = 0;
  uint32_t _positionTime = 0;

  // Common clock of all cars: TSF timer of the WiFi, synchronized with the beacons of the access point.
  // Without WiFi: own clock (the time slots of the cars are not synchronized)
  static uint64_t CommonClockUs()
  {
    if (WiFi.status() == WL_CONNECTED)
    {
      int64_t tsf = esp_wifi_get_tsf_time(WIFI_IF_STA);
      if (tsf > 0)
      {
        return tsf;
      }
    }
    return esp_timer_get_time();
  }

  bool IsCurrent(uint8_t idx) const
  {
    return _distanceTime[idx] != 0 && millis() - _distanceTime[idx] < MaxAge;
  }

  // called from the uwb task
  void OnRange(uint16_t id, float distance)
  {
    if (distance < -0.5f || distance > 200.0f)
    {
      return; // measuring error
    }

    if (id < 1 || id > AnchorCount)
    {
      return; // no anchor
    }

    _distance[id - 1] = max(distance, 0.0f);
    _distanceTime[id - 1] = millis();

    Anchor anchors[AnchorCount];
    portENTER_CRITICAL(&_lock);
    memcpy(anchors, _anchors, sizeof(anchors));
    portEXIT_CRITICAL(&_lock);

    RangePoint points[AnchorCount];
    uint8_t count = 0;
    for (uint8_t i = 0; i < AnchorCount; i++)
    {
      if (anchors[i].isKnown && IsCurrent(i))
      {
        // different height of anchor and car => horizontal distance
        float height = UWB_ANCHOR_HEIGHT + anchors[i].z - UWB_TAG_HEIGHT;
        float d = _distance[i];
        points[count++] = {anchors[i].x, anchors[i].y, sqrtf(max(d * d - height * height, 0.0f))};
      }
    }

    float x, y, error;
    if (Trilaterate(points, count, x, y, error))
    {
      portENTER_CRITICAL(&_lock);
      _x = x;
      _y = y;
      _error = error;
      _positionTime = millis();
      _hasPosition = true;
      portEXIT_CRITICAL(&_lock);
    }
  }
};
