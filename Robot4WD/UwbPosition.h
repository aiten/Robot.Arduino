#pragma once

//////////////////////////////////////////

#include "Config.h"
#include "Trilateration.h"
#include <UwbRanging.h>

//////////////////////////////////////////
// DWM1000: calculates the position from the distances to the anchors (Sketch UwbAnchor)
//
// - runs in its own task: the messages must be answered within some ms
// - optional: if no DWM1000 is found, IsPresent() returns false

class UwbPosition
{
public:
  bool Setup()
  {
    _instance = this;

    static const UwbRanging::Pins pins = {PIN_UWB_CS, PIN_UWB_IRQ, PIN_UWB_RST, PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI};

    _isPresent = UwbRanging::BeginTag(
        pins, UWB_ANTENNA_DELAY,                                                       //
        [](uint16_t id, float distance, float) { _instance->OnRange(id, distance); }, //
        [](uint16_t id, bool isActive) { Serial.printf("UWB: anchor %u %s\n", id, isActive ? "found" : "lost"); });

    Serial.println(_isPresent ? "UWB: DWM1000 found" : "UWB: no DWM1000 found");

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

  // x, y in m, error: mean deviation of the distances in m
  // return false: not present or no current position (at least 3 anchors are required)
  bool GetPosition(float &x, float &y, float &error)
  {
    portENTER_CRITICAL(&_lock);
    x = _x;
    y = _y;
    error = _error;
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
        Serial.printf(" %u=%.2fm", _anchors[i].id, (float)_distance[i]);
      }
    }
  }

private:
  struct Anchor
  {
    uint8_t id;
    float x;
    float y;
    float z;
  };

  static constexpr Anchor _anchors[] = UWB_ANCHORS;
  static const uint8_t AnchorCount = sizeof(_anchors) / sizeof(_anchors[0]);
  static_assert(sizeof(_anchors) / sizeof(_anchors[0]) <= UwbRanging::MaxAnchors, "UWB_ANCHORS: too many anchors");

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

    bool found = false;
    for (uint8_t i = 0; i < AnchorCount; i++)
    {
      if (_anchors[i].id == id)
      {
        _distance[i] = max(distance, 0.0f);
        _distanceTime[i] = millis();
        found = true;
      }
    }
    if (!found)
    {
      return; // not in UWB_ANCHORS
    }

    RangePoint points[AnchorCount];
    uint8_t count = 0;
    for (uint8_t i = 0; i < AnchorCount; i++)
    {
      if (IsCurrent(i))
      {
        // the anchors are mounted higher than the car => horizontal distance
        float height = _anchors[i].z - UWB_TAG_HEIGHT;
        float d = _distance[i];
        points[count++] = {_anchors[i].x, _anchors[i].y, sqrtf(max(d * d - height * height, 0.0f))};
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
