#pragma once

//////////////////////////////////////////

#include "Anchor.h"
#include "AnchorPosition.h"
#include "Config.h"

#include <AntennaCalibration.h>
#include <ArduinoJson.h>

//////////////////////////////////////////
// Calibration of the antenna delay, see AntennaCalibration.h
//
// - anchor 1: status page, sends the distances to anchor 3 (calibrates 1-3) and afterwards to anchor 4 (only itself)
// - anchor 3 and 4: measure and calculate
// - MQTT:
//   - robot/cmnd/xxx/startCalibration: {"session", "distances"}, anchor 1 => anchor 3 or 4
//   - robot/stat/xxx/calibrationState: {"session", "active", "ok", "text"}, answer: progress and result
//   - robot/cmnd/xxx/calibrate:        {"session"}, anchor 3 => anchor 2: measure the distance to anchor 1
//   - robot/stat/xxx/calibrate:        {"session", "distance", "antennaDelay"}, answer
//   - robot/cmnd/xxx/antennaDelay:     new value, is stored
//
// The MQTT callbacks only store the values, everything else is done in Loop()

static_assert(AntennaDelayTypical == UwbRanging::DefaultAntennaDelay, "different default values");

class Calibration : private AntennaCalibration::Handler
{
public:
  Calibration(PicoMQTT::Client &client, EepromConfig &config, Anchor &anchor, AnchorPosition &position)
      : _client(client), _config(config), _anchor(anchor), _position(position), _calibration(*this)
  {
  }

  void Setup()
  {
    _client.subscribe(MQTT_CMND + "/calibrate", [this](const String &payload) {
      JsonDocument doc;
      if (!deserializeJson(doc, payload) && doc["session"].is<uint32_t>())
      {
        _measureSession = doc["session"];
        _measureState = Requested;
        _measureTime = millis();
      }
    });

    _client.subscribe(MQTT_CMND + "/antennaDelay", [this](const String &payload) {
      long antennaDelay = payload.toInt();
      if (IsAntennaDelayValid(antennaDelay))
      {
        _receivedDelay = antennaDelay;
      }
    });

    _client.subscribe(MQTT_STAT_ALL + "/calibrate", [this](const String &payload) {
      JsonDocument doc;
      if (!deserializeJson(doc, payload))
      {
        _calibration.OnMeasured(doc["session"] | 0u, doc["distance"] | 0.0f, doc["antennaDelay"] | 0);
      }
    });

    _client.subscribe(MQTT_CMND + "/startCalibration", [this](const String &payload) {
      JsonDocument doc;
      if (!deserializeJson(doc, payload) && doc["session"].is<uint32_t>())
      {
        _startSession = doc["session"];
        for (uint8_t i = 0; i < 3; i++)
        {
          _startDistances[i] = doc["distances"][i] | 0.0f;
        }
        _isStartRequested = true;
      }
    });

    _client.subscribe(MQTT_STAT_ALL + "/calibrationState", [this](const String &payload) {
      JsonDocument doc;
      if (_masterState == WaitResult && !deserializeJson(doc, payload) && (doc["session"] | 0u) == _masterSession)
      {
        _masterTime = millis();
        SetMasterText(doc["text"] | "");
        if (!(doc["active"] | false))
        {
          _masterState = (doc["ok"] | false) ? ResultOk : MasterIdle;
        }
      }
    });
  }

  // only anchor 1, distances in m: 1-2, 1-3, 2-3, 1-4
  // 1-2, 1-3, 2-3 = 0: calibrate only anchor 4, 1-4 = 0: do not calibrate anchor 4
  bool Start(const float *distances)
  {
    memcpy(_masterDistances, distances, sizeof(_masterDistances));

    if (distances[0] != 0.0f || distances[1] != 0.0f || distances[2] != 0.0f)
    {
      // check it now, not after the calibration of the other anchors
      if (distances[3] != 0.0f && _names[3].isEmpty())
      {
        _masterText = "ERROR: anchor 4 is not available (MQTT)";
        return false;
      }
      return StartTarget(3);
    }
    if (distances[3] != 0.0f)
    {
      return StartTarget(4);
    }
    _masterText = "ERROR: no distances";
    return false;
  }

  bool IsActive() const
  {
    return _masterState != MasterIdle || _calibration.IsActive();
  }

  String GetText() const
  {
    return AnchorId == 1 ? _masterText : String(_calibration.GetText());
  }

  // discovery of any device
  void OnDiscovery(const String &payload)
  {
    JsonDocument doc;
    if (deserializeJson(doc, payload))
    {
      return;
    }

    uint8_t id = doc["anchorId"] | 0;
    if (id >= 1 && id <= UwbRanging::MaxAnchors && id != AnchorId)
    {
      _names[id - 1] = doc["deviceName"] | "";
      _calibration.OnAnchor(id, doc["antennaDelay"] | 0, doc["x"].is<float>());

      if (id == 3 && _masterState == WaitPosition3 && doc["x"].is<float>())
      {
        _masterState = Position3Ok;
      }
    }
  }

  // return true: the antenna delay has changed => publish the discovery
  bool Loop()
  {
    _isChanged = false;

    if (_receivedDelay != 0)
    {
      uint16_t antennaDelay = _receivedDelay;
      _receivedDelay = 0;
      SetAntennaDelay(antennaDelay);
      RestartPosition();
    }

    Measure();
    StartRequested();
    _calibration.Loop(millis());
    PublishState();
    MasterLoop();

    return _isChanged;
  }

private:
  static const uint32_t MEASURE_TIMEOUT = 60000;
  static const uint32_t STATE_INTERVAL = 2000;
  static const uint32_t STATE_TIMEOUT = 15000;
  static const uint32_t POSITION_TIMEOUT = 90000;

  // anchor 1
  enum EMasterState
  {
    MasterIdle = 0,
    WaitResult,    // anchor 3 or 4 is active
    ResultOk,      //
    WaitPosition3, // anchor 3 measures its position, only one can measure => wait before anchor 4 is started
    Position3Ok
  };

  enum EMeasureState
  {
    None = 0,
    Requested,
    Active
  };

  PicoMQTT::Client &_client;
  EepromConfig &_config;
  Anchor &_anchor;
  AnchorPosition &_position;
  AntennaCalibration _calibration;

  String _names[UwbRanging::MaxAnchors]; // MQTT names, index = id - 1

  // anchor 1
  EMasterState _masterState = MasterIdle;
  uint8_t _masterTarget = 0;
  uint32_t _masterSession = 0;
  uint32_t _masterTime = 0;
  float _masterDistances[4] = {}; // 1-2, 1-3, 2-3, 1-4
  String _masterText;

  // anchor 3 and 4
  bool _isStartRequested = false;
  uint32_t _startSession = 0;
  float _startDistances[3] = {};
  bool _isReporting = false;
  uint32_t _reportSession = 0;
  uint32_t _reportTime = 0;
  AntennaCalibration::EState _reportState = AntennaCalibration::Idle;

  uint16_t _receivedDelay = 0; // 0: nothing received
  bool _isChanged = false;

  EMeasureState _measureState = None;
  uint32_t _measureSession = 0;
  uint32_t _measureTime = 0;

  // anchor 1: control anchor 3 and 4

  void SetMasterText(const String &text)
  {
    _masterText = (_masterTarget == 3 ? "Anchors 1-3: " : "Anchor 4: ") + text;
  }

  bool StartTarget(uint8_t id)
  {
    _masterTarget = id;

    if (_names[id - 1].isEmpty())
    {
      _masterState = MasterIdle;
      _masterText = "ERROR: anchor " + String(id) + " is not available (MQTT)";
      return false;
    }

    _masterSession = esp_random();
    _masterTime = millis();
    _masterState = WaitResult;
    SetMasterText("started");

    JsonDocument doc;
    doc["session"] = _masterSession;
    auto distances = doc["distances"].to<JsonArray>();
    if (id == 3)
    {
      distances.add(_masterDistances[0]);
      distances.add(_masterDistances[1]);
      distances.add(_masterDistances[2]);
    }
    else
    {
      distances.add(_masterDistances[3]);
    }

    String output;
    serializeJson(doc, output);
    _client.publish("robot/cmnd/" + _names[id - 1] + "/startCalibration", output.c_str());
    return true;
  }

  void MasterLoop()
  {
    switch (_masterState)
    {
      case WaitResult:
        if (millis() - _masterTime >= STATE_TIMEOUT)
        {
          _masterState = MasterIdle;
          SetMasterText("ERROR: no answer, see the status page of anchor " + String(_masterTarget));
        }
        break;

      case ResultOk:
        if (_masterTarget == 3 && _masterDistances[3] != 0.0f)
        {
          _masterState = WaitPosition3;
          _masterTime = millis();
          SetMasterText("calibrated, anchor 3 calculates its position");
        }
        else
        {
          _masterState = MasterIdle;
          if (_masterTarget == 4 && _masterDistances[0] != 0.0f)
          {
            _masterText = "Anchors 1-4: calibrated";
          }
        }
        break;

      case WaitPosition3:
        if (millis() - _masterTime >= POSITION_TIMEOUT)
        {
          _masterState = MasterIdle;
          SetMasterText("calibrated, ERROR: anchor 3 has no position => anchor 4 is not calibrated");
        }
        break;

      case Position3Ok:
        StartTarget(4);
        break;

      default:
        break;
    }
  }

  // anchor 3 and 4: controlled by anchor 1

  void StartRequested()
  {
    if (!_isStartRequested)
    {
      return;
    }
    _isStartRequested = false;

    if (_calibration.IsActive())
    {
      PublishState(_startSession, false, false, "ERROR: calibration is already active");
      return;
    }

    _calibration.Start(AnchorId, _startDistances, esp_random(), millis());
    _isReporting = true;
    _reportSession = _startSession;
    _reportState = AntennaCalibration::Idle; // publish now
  }

  // every change and every STATE_INTERVAL
  void PublishState()
  {
    auto state = _calibration.GetState();
    if (_isReporting && (state != _reportState || millis() - _reportTime >= STATE_INTERVAL))
    {
      _reportState = state;
      _reportTime = millis();
      _isReporting = _calibration.IsActive();
      PublishState(_reportSession, _isReporting, state == AntennaCalibration::Done, _calibration.GetText());
    }
  }

  void PublishState(uint32_t session, bool isActive, bool isOk, const char *text)
  {
    JsonDocument doc;
    doc["session"] = session;
    doc["active"] = isActive;
    doc["ok"] = isOk;
    doc["text"] = text;

    String output;
    serializeJson(doc, output);
    _client.publish(MQTT_STAT + "/calibrationState", output.c_str());
  }

  // anchor 2: measure the distance to anchor 1 for anchor 3
  void Measure()
  {
    if (_measureState == Requested)
    {
      if (AnchorId != 2 || millis() - _measureTime >= MEASURE_TIMEOUT)
      {
        _measureState = None;
      }
      else if (_anchor.StartSurvey(1))
      {
        _measureState = Active;
      }
    }
    else if (_measureState == Active && !_anchor.IsSurveyActive())
    {
      _measureState = None;

      JsonDocument doc;
      doc["session"] = _measureSession;
      doc["distance"] = _anchor.GetDistance(1);
      doc["antennaDelay"] = AntennaDelay;

      String output;
      serializeJson(doc, output);
      _client.publish(MQTT_STAT + "/calibrate", output.c_str());
    }
  }

  // AntennaCalibration::Handler

  void RequestMeasure(uint32_t session) override
  {
    JsonDocument doc;
    doc["session"] = session;

    String output;
    serializeJson(doc, output);
    _client.publish("robot/cmnd/" + _names[1] + "/calibrate", output.c_str());
  }

  bool StartSurvey(uint8_t count) override
  {
    return _anchor.StartSurvey(count);
  }

  bool IsSurveyActive() override
  {
    return _anchor.IsSurveyActive();
  }

  float GetDistance(uint8_t id) override
  {
    return _anchor.GetDistance(id);
  }

  void SendAntennaDelay(uint8_t id, uint16_t antennaDelay) override
  {
    Serial.printf("UWB: antenna delay of anchor %u: %u\n", (uint)id, (uint)antennaDelay);
    _client.publish("robot/cmnd/" + _names[id - 1] + "/antennaDelay", String(antennaDelay).c_str());
  }

  uint16_t GetAntennaDelay() override
  {
    return AntennaDelay;
  }

  void SetAntennaDelay(uint16_t antennaDelay) override
  {
    Serial.printf("UWB: antenna delay: %u => %u\n", (uint)AntennaDelay, (uint)antennaDelay);

    if (antennaDelay != AntennaDelay)
    {
      AntennaDelay = antennaDelay;

      auto configString = _config.ReadStrings();
      configString[EConfigEEpromIdx::AntennaDelayIdx] = String(antennaDelay);
      _config.WriteStrings(configString);

      _anchor.Restart();
    }
    _isChanged = true;
  }

  void RestartPosition() override
  {
    _position.Invalidate();
  }
};
