#pragma once

//////////////////////////////////////////

#include "Anchor.h"
#include "Config.h"

#include <AnchorGeometry.h>
#include <ArduinoJson.h>
#include <WiFiSetupHal.h>

//////////////////////////////////////////
// Position of this anchor, see AnchorGeometry.h
//
// - anchor 1 is the origin
// - all others measure the distances to the anchors with a lower id and calculate the position.
//   The positions of these anchors are received with the MQTT discovery
//   => the anchors are measured one after the other: 2, 3, 4

class AnchorPosition
{
public:
  AnchorPosition(Anchor &anchor) : _anchor(anchor)
  {
  }

  bool GetPosition(float &x, float &y) const
  {
    x = _x;
    y = _y;
    return _hasPosition;
  }

  // state for the discovery, empty: ok
  const String &GetInfo() const
  {
    return _info;
  }

  // position of another anchor, return false: not known
  bool GetReference(uint8_t id, float &x, float &y) const
  {
    auto &ref = _references[id - 1];
    x = ref.x;
    y = ref.y;
    return ref.isKnown;
  }

  // measure and calculate the position again, return false: not possible now
  bool Restart()
  {
    if (_isMeasuring || _anchor.GetState() != Anchor::Running)
    {
      return false;
    }
    Invalidate();
    return true;
  }

  // the current position (or measurement) is not valid any more => measure as soon as possible
  void Invalidate()
  {
    _hasPosition = false;
    _hasFailed = false;
    _isDiscarded = _isMeasuring;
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
    if (id < 1 || id > UwbRanging::MaxAnchors)
    {
      return; // no anchor
    }

    if (id == AnchorId)
    {
      String ip = doc["ip"] | "";
      if (ip != WiFi.localIP().toString())
      {
        _isIdUsedTwice = true;
        _idUsedTwiceTime = millis();
      }
      return;
    }

    if (id > AnchorId || !doc["x"].is<float>() || !doc["y"].is<float>())
    {
      return;
    }

    float x = doc["x"];
    float y = doc["y"];
    auto &ref = _references[id - 1];

    if (ref.isKnown && fabsf(ref.x - x) + fabsf(ref.y - y) > MOVED_DISTANCE)
    {
      _hasPosition = false; // the other anchor was moved => measure again
    }

    ref.isKnown = true;
    ref.x = x;
    ref.y = y;
  }

  // return true: position or info has changed
  bool Loop()
  {
    bool hadPosition = _hasPosition;
    String oldInfo = _info;

    Update();

    return hadPosition != _hasPosition || oldInfo != _info;
  }

private:
  static constexpr float MOVED_DISTANCE = 0.3f; // m
  static const uint32_t RETRY_INTERVAL = 10000;
  static const uint32_t ID_CONFLICT_TIME = 30000; // > discovery interval of the other anchor

  struct Reference
  {
    bool isKnown = false;
    float x = 0;
    float y = 0;
  };

  Anchor &_anchor;

  Reference _references[UwbRanging::MaxAnchors];

  bool _hasPosition = false;
  float _x = 0;
  float _y = 0;

  bool _isIdUsedTwice = false;
  uint32_t _idUsedTwiceTime = 0;
  bool _isMeasuring = false;
  bool _isDiscarded = false; // ignore the result of the active measurement
  bool _hasFailed = false;
  uint32_t _failedTime = 0;

  String _info;

  void Update()
  {
    auto state = _anchor.GetState();

    if (state == Anchor::NotFound)
    {
      _isMeasuring = false;
      _info = "ERROR: DWM1000 not found";
      return;
    }

    if (_isIdUsedTwice && millis() - _idUsedTwiceTime >= ID_CONFLICT_TIME)
    {
      _isIdUsedTwice = false; // the other anchor was changed or is off
    }

    if (_isIdUsedTwice)
    {
      _hasPosition = false;
      _info = "ERROR: Anchor-Id is used twice";
      return;
    }

    if (_isMeasuring)
    {
      if (!_anchor.IsSurveyActive())
      {
        _isMeasuring = false;
        if (_isDiscarded)
        {
          _isDiscarded = false; // start again
        }
        else
        {
          Calculate();
        }
      }
      return;
    }

    if (_hasPosition)
    {
      _info = "";
      return;
    }

    if (state != Anchor::Running)
    {
      return;
    }

    for (uint8_t id = 1; id < AnchorId; id++)
    {
      if (!_references[id - 1].isKnown)
      {
        _info = "waiting for the position of anchor " + String(id);
        return;
      }
    }

    // different time for each anchor: only one can measure at the same time
    if (_hasFailed && millis() - _failedTime < RETRY_INTERVAL * AnchorId)
    {
      return;
    }

    if (AnchorId == 1)
    {
      Calculate();
    }
    else if (_anchor.StartSurvey(AnchorId - 1))
    {
      _isMeasuring = true;
      _info = "measuring the distances to the other anchors";
    }
  }

  void Calculate()
  {
    RangePoint points[UwbRanging::MaxAnchors];

    for (uint8_t id = 1; id < AnchorId; id++)
    {
      auto &ref = _references[id - 1];
      points[id - 1] = {ref.x, ref.y, _anchor.GetDistance(id)};
      if (points[id - 1].distance <= 0.0f)
      {
        Failed("ERROR: no distance to anchor " + String(id));
        return;
      }
    }

    if (!CalcAnchorPosition(AnchorId, points, _x, _y))
    {
      Failed("ERROR: position not possible, anchors in one line, too close or wrong distances");
      return;
    }

    _hasPosition = true;
    _hasFailed = false;
    _info = "";
    Serial.printf("UWB: position x=%.2f, y=%.2f\n", _x, _y);
  }

  void Failed(const String &info)
  {
    _info = info;
    _hasFailed = true;
    _failedTime = millis();
    Serial.println(info);
  }
};
