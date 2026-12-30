#pragma once

//////////////////////////////////////////

#include "Config.h"
#include <algorithm>

//////////////////////////////////////////
// DWM1000: answers the messages of the car
//
// UwbRanging::Loop() must be called every 1-2 ms
// => own task: WiFi, MQTT and the setup page do not disturb, works also without WiFi
//
// Survey: measure the distances to the other anchors.
// The anchor works like a car for some seconds, the real car is not answered during this time.

class Anchor
{
public:
  enum EState
  {
    Starting = 0,
    NotFound, // no DWM1000, try again every RETRY_INTERVAL
    Running,
    Surveying
  };

  void Setup()
  {
    _instance = this;

    // same core as loop() (priority 1), but higher priority
    xTaskCreatePinnedToCore(
        [](void *param) {
          while (true)
          {
            ((Anchor *)param)->Poll();
            vTaskDelay(1);
          }
        },
        "uwb", 4096, this, 2, nullptr, ARDUINO_RUNNING_CORE);
  }

  EState GetState() const
  {
    return _state;
  }

  const char *GetStateName() const
  {
    switch (_state)
    {
      case NotFound: return "no DWM1000 found";
      case Running: return "running";
      case Surveying: return "measuring the distances to the other anchors";
      default: return "starting";
    }
  }

  // last measurement of a car (1..MaxCars), age in ms
  // return false: no measurement within CAR_MAX_AGE
  bool GetCar(uint8_t carNr, float &distance, float &power, uint32_t &age)
  {
    portENTER_CRITICAL(&_lock);
    Car car = _cars[carNr - 1];
    portEXIT_CRITICAL(&_lock);

    distance = car.distance;
    power = car.power;
    age = millis() - car.time;
    return car.isValid && age < CAR_MAX_AGE;
  }

  // measure the distance to the anchors 1..count
  bool StartSurvey(uint8_t count)
  {
    if (_state != Running || _surveyCount != 0 || count == 0 || count > UwbRanging::MaxAnchors)
    {
      return false;
    }
    _surveyCount = count; // last: the uwb task starts
    return true;
  }

  // use a changed AntennaDelay
  void Restart()
  {
    _isRestartRequested = true;
  }

  bool IsSurveyActive() const
  {
    return _surveyCount != 0;
  }

  // result of the last survey, 0: anchor did not answer
  float GetDistance(uint8_t id) const
  {
    return _distance[id - 1];
  }

private:
  static const uint32_t RETRY_INTERVAL = 2000;
  static const uint32_t SURVEY_TIMEOUT = 30000;
  static const uint8_t SURVEY_SAMPLES = 25;

  static const uint32_t CAR_MAX_AGE = 10000;

  struct Car
  {
    bool isValid;
    float distance;
    float power;
    uint32_t time;
  };

  static inline Anchor *_instance = nullptr;

  portMUX_TYPE _lock = portMUX_INITIALIZER_UNLOCKED;
  Car _cars[UwbRanging::MaxCars] = {}; // index = carNr - 1, protected by _lock

  volatile EState _state = Starting;
  uint32_t _lastTry = 0;

  volatile bool _isRestartRequested = false;

  volatile uint8_t _surveyCount = 0; // 0: no survey
  uint32_t _surveyStart = 0;
  float _samples[UwbRanging::MaxAnchors][SURVEY_SAMPLES];
  uint8_t _sampleCount[UwbRanging::MaxAnchors];
  float _distance[UwbRanging::MaxAnchors] = {};

  // everything below is called from the uwb task => do not use MQTT here

  void Poll()
  {
    if (_state == Running && _surveyCount != 0)
    {
      BeginSurvey();
    }
    else if (_state == Running && _isRestartRequested)
    {
      _isRestartRequested = false;
      Begin();
    }
    else if (_state == Running || _state == Surveying)
    {
      UwbRanging::Loop();

      if (_state == Surveying && (HasAllSamples() || millis() - _surveyStart >= SURVEY_TIMEOUT))
      {
        EndSurvey();
      }
    }
    else if (_state == Starting || millis() - _lastTry >= RETRY_INTERVAL)
    {
      _lastTry = millis();
      Begin();
    }
  }

  static const UwbRanging::Pins &GetPins()
  {
    static const UwbRanging::Pins pins = {PIN_UWB_CS, PIN_UWB_IRQ, PIN_UWB_RST, PIN_UWB_SCK, PIN_UWB_MISO, PIN_UWB_MOSI};
    return pins;
  }

  void Begin()
  {
    if (UwbRanging::BeginAnchor(AnchorId, GetPins(), AntennaDelay, OnRange, OnDevice))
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

  void BeginSurvey()
  {
    Serial.println("UWB: survey started");

    for (uint8_t i = 0; i < UwbRanging::MaxAnchors; i++)
    {
      _sampleCount[i] = 0;
      _distance[i] = 0;
    }
    _surveyStart = millis();

    if (UwbRanging::BeginSurvey(AnchorId, GetPins(), AntennaDelay, OnRange, OnDevice))
    {
      _state = Surveying;
    }
    else
    {
      _state = NotFound;
      _surveyCount = 0;
    }
  }

  void EndSurvey()
  {
    for (uint8_t i = 0; i < _surveyCount; i++)
    {
      if (_sampleCount[i] == SURVEY_SAMPLES)
      {
        // median: single wrong measurements have no influence
        std::sort(_samples[i], _samples[i] + SURVEY_SAMPLES);
        _distance[i] = _samples[i][SURVEY_SAMPLES / 2];
      }
      Serial.printf("UWB: survey anchor %u: %u samples, distance=%.2f m\n", (uint)(i + 1), (uint)_sampleCount[i], _distance[i]);
    }

    Begin(); // answer the car again
    _surveyCount = 0;
  }

  bool HasAllSamples() const
  {
    for (uint8_t i = 0; i < _surveyCount; i++)
    {
      if (_sampleCount[i] < SURVEY_SAMPLES)
      {
        return false;
      }
    }
    return true;
  }

  void AddSample(uint16_t id, float distance)
  {
    if (id >= 1 && id <= _surveyCount && distance > 0.0f && distance < 200.0f && _sampleCount[id - 1] < SURVEY_SAMPLES)
    {
      _samples[id - 1][_sampleCount[id - 1]++] = distance;
    }
  }

  static void OnRange(uint16_t id, float distance, float rxPower)
  {
    if (_instance->_state == Surveying)
    {
      _instance->AddSample(id, distance);
    }
    else if (UwbRanging::IsCar(id))
    {
      Car car = {true, distance, rxPower, millis()};
      portENTER_CRITICAL(&_instance->_lock);
      _instance->_cars[UwbRanging::ToCarNr(id) - 1] = car;
      portEXIT_CRITICAL(&_instance->_lock);

      Serial.printf("UWB: anchor=%u, car=%u, distance=%.2f m, power=%.1f dBm\n", (uint)AnchorId, (uint)UwbRanging::ToCarNr(id), distance, rxPower);
    }
  }

  static void OnDevice(uint16_t id, bool isActive)
  {
    if (UwbRanging::IsCar(id))
    {
      Serial.printf("UWB: car %u %s\n", (uint)UwbRanging::ToCarNr(id), isActive ? "found" : "lost");
    }
    else
    {
      Serial.printf("UWB: anchor %u %s\n", (uint)id, isActive ? "found" : "lost");
    }
  }
};
