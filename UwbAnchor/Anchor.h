#pragma once

//////////////////////////////////////////

#include "Config.h"

//////////////////////////////////////////
// DWM1000: answers the messages of the car
//
// UwbRanging::Loop() must be called every 1-2 ms
// => own task: WiFi, MQTT and the setup page do not disturb, works also without WiFi

class Anchor
{
public:
  enum EState
  {
    Starting = 0,
    NotFound, // no DWM1000, try again every RETRY_INTERVAL
    Running
  };

  void Setup()
  {
    // same core as loop() (priority 1), but higher priority
    xTaskCreatePinnedToCore(
        [](void *param) {
          while (true)
          {
            ((Anchor *)param)->Poll();
            vTaskDelay(1);
          }
        },
        "uwb", 4096, this, 2, nullptr, 1);
  }

  EState GetState() const
  {
    return _state;
  }

private:
  static const uint32_t RETRY_INTERVAL = 2000;

  volatile EState _state = Starting;
  uint32_t _lastTry = 0;

  void Poll()
  {
    if (_state == Running)
    {
      UwbRanging::Loop();
    }
    else if (_state == Starting || millis() - _lastTry >= RETRY_INTERVAL)
    {
      _lastTry = millis();
      Begin();
    }
  }

  void Begin()
  {
    static const UwbRanging::Pins pins = {PIN_UWB_CS, PIN_UWB_IRQ, PIN_UWB_RST, PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI};

    if (UwbRanging::BeginAnchor(AnchorId, pins, AntennaDelay, OnRange, OnDevice))
    {
      Serial.printf("UWB: anchor %u started\n", (uint)AnchorId);
      _state = Running;
    }
    else
    {
      Serial.println("UWB: no DWM1000 found");
      _state = NotFound;
    }
  }

  // called from the uwb task => do not use MQTT here

  static void OnRange(uint16_t, float distance, float rxPower)
  {
    Serial.printf("UWB: anchor=%u, distance=%.2f m, power=%.1f dBm\n", (uint)AnchorId, distance, rxPower);
  }

  static void OnDevice(uint16_t, bool isActive)
  {
    Serial.printf("UWB: car %s\n", isActive ? "found" : "lost");
  }
};
