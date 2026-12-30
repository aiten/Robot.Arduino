#pragma once

//////////////////////////////////////////

#include <stdint.h>

//////////////////////////////////////////
// Calculate the antenna delays of the anchors from known (measured with a tape) distances.
//
// A wrong antenna delay adds a constant error to all distances of a device:
//   measured distance i-j = real distance + error i + error j
// => 3 anchors with 3 known distances: the error of each anchor can be calculated
//
// - anchor 3 calibrates the anchors 1, 2 and 3:
//   - anchor 2 measures 1-2, afterwards anchor 3 measures 1-3 and 2-3 (only one can measure at the same time)
//   - the new delays are sent one after the other: anchor 2 has to measure its position with the new delay of
//     anchor 1, anchor 3 with the new delays of anchor 1 and 2
// - anchor 4 calibrates only itself with the distance to the (already calibrated) anchor 1
//
// No dependency to Arduino => can be tested on a PC

//////////////////////////////////////////

static constexpr float AntennaDelayStep = 0.0046917640f; // m, +1 on one device => distance is shorter
static constexpr uint16_t AntennaDelayTypical = 16436;
static constexpr uint16_t AntennaDelayMaxDeviation = 400; // 1.9 m, more: wrong distances or wrong anchors

inline bool IsAntennaDelayValid(long antennaDelay)
{
  return antennaDelay >= AntennaDelayTypical - AntennaDelayMaxDeviation && antennaDelay <= AntennaDelayTypical + AntennaDelayMaxDeviation;
}

// error: measured - real distance in m, caused by this device
inline bool CalcAntennaDelay(uint16_t oldDelay, float error, uint16_t &newDelay)
{
  float value = oldDelay + error / AntennaDelayStep;
  if (!(value > 0.0f && value < 65535.0f))
  {
    return false;
  }
  newDelay = (uint16_t)(value + 0.5f);
  return IsAntennaDelayValid(newDelay);
}

// distances: 1-2, 1-3, 2-3
inline bool CalcAntennaDelays(const float *measured, const float *real, const uint16_t *oldDelay, uint16_t *newDelay)
{
  float e12 = measured[0] - real[0];
  float e13 = measured[1] - real[1];
  float e23 = measured[2] - real[2];

  bool ok1 = CalcAntennaDelay(oldDelay[0], (e12 + e13 - e23) / 2, newDelay[0]);
  bool ok2 = CalcAntennaDelay(oldDelay[1], (e12 + e23 - e13) / 2, newDelay[1]);
  bool ok3 = CalcAntennaDelay(oldDelay[2], (e13 + e23 - e12) / 2, newDelay[2]);
  return ok1 && ok2 && ok3;
}

//////////////////////////////////////////

class AntennaCalibration
{
public:
  enum EState
  {
    Idle = 0,
    WaitMeasure2,  // anchor 2 measures the distance to anchor 1
    StartMeasure,  // wait until this anchor can measure
    Measuring,     // this anchor measures
    WaitDelay1,    // new delay sent, wait for the confirmation (discovery)
    WaitDelay2,    //
    WaitPosition2, // anchor 2 calculates its position again
    Done,
    Failed
  };

  enum EError
  {
    NoError = 0,
    WrongAnchor,
    WrongDistance,
    NoTriangle,
    AnchorMissing,
    NoMeasurement,
    WrongResult,
    Timeout
  };

  // access to the hardware and to the other anchors
  class Handler
  {
  public:
    virtual void RequestMeasure(uint32_t session) = 0; // anchor 2 => OnMeasured()
    virtual bool StartSurvey(uint8_t count) = 0;
    virtual bool IsSurveyActive() = 0;
    virtual float GetDistance(uint8_t id) = 0; // 0: no result
    virtual void SendAntennaDelay(uint8_t id, uint16_t antennaDelay) = 0;
    virtual uint16_t GetAntennaDelay() = 0;
    virtual void SetAntennaDelay(uint16_t antennaDelay) = 0; // store it
    virtual void RestartPosition() = 0;
  };

  AntennaCalibration(Handler &handler) : _handler(handler)
  {
  }

  // anchorId 3: distances 1-2, 1-3, 2-3. anchorId 4: distance 1-4
  // session: different for each start
  bool Start(uint8_t anchorId, const float *distances, uint32_t session, uint32_t now)
  {
    if (IsActive())
    {
      return false;
    }

    uint8_t count = anchorId == 3 ? 3 : 1;

    if (anchorId != 3 && anchorId != 4)
    {
      return Fail(WrongAnchor);
    }

    for (uint8_t i = 0; i < count; i++)
    {
      if (!(distances[i] >= MinDistance && distances[i] <= MaxDistance))
      {
        return Fail(WrongDistance);
      }
      _real[i] = distances[i];
    }

    if (anchorId == 3 && !IsTriangle())
    {
      return Fail(NoTriangle);
    }

    if (!_anchors[0].isKnown || (anchorId == 3 && !_anchors[1].isKnown))
    {
      return Fail(AnchorMissing);
    }

    _anchorId = anchorId;
    _session = session;
    _error = NoError;
    _hasMeasured2 = false;

    if (anchorId == 3)
    {
      SetState(WaitMeasure2, now);
      _handler.RequestMeasure(session);
    }
    else
    {
      SetState(StartMeasure, now);
    }
    return true;
  }

  // answer of anchor 2: distance to anchor 1, antennaDelay: used for the measurement
  void OnMeasured(uint32_t session, float distance, uint16_t antennaDelay)
  {
    if (_state == WaitMeasure2 && session == _session)
    {
      _measured[0] = distance;
      _delay2 = antennaDelay;
      _hasMeasured2 = true;
    }
  }

  // discovery of another anchor
  void OnAnchor(uint8_t id, uint16_t antennaDelay, bool hasPosition)
  {
    if (id == 1 || id == 2)
    {
      _anchors[id - 1] = {true, hasPosition, antennaDelay};
    }
  }

  void Loop(uint32_t now)
  {
    if (!IsActive())
    {
      return;
    }

    if (now - _stateTime >= StepTimeout)
    {
      Fail(Timeout);
      return;
    }

    switch (_state)
    {
      case WaitMeasure2:
        if (_hasMeasured2)
        {
          if (!(_measured[0] > 0.0f))
          {
            Fail(NoMeasurement);
          }
          else
          {
            SetState(StartMeasure, now);
          }
        }
        break;

      case StartMeasure:
        if (_handler.StartSurvey(_anchorId - 1))
        {
          SetState(Measuring, now);
        }
        break;

      case Measuring:
        if (!_handler.IsSurveyActive())
        {
          Calculate(now);
        }
        break;

      case WaitDelay1:
        if (IsConfirmed(1))
        {
          Send(2, WaitDelay2, now);
        }
        break;

      case WaitDelay2:
        if (IsConfirmed(2))
        {
          _handler.SetAntennaDelay(_newDelay[2]);
          SetState(WaitPosition2, now);
        }
        break;

      case WaitPosition2:
        if (IsConfirmed(2) && _anchors[1].hasPosition)
        {
          _handler.RestartPosition();
          SetState(Done, now);
        }
        break;

      default:
        break;
    }
  }

  bool IsActive() const
  {
    return _state != Idle && _state != Done && _state != Failed;
  }

  EState GetState() const
  {
    return _state;
  }

  EError GetError() const
  {
    return _error;
  }

  const char *GetText() const
  {
    switch (_state)
    {
      case WaitMeasure2: return "anchor 2 measures the distance to anchor 1";
      case StartMeasure:
      case Measuring: return "measuring the distances";
      case WaitDelay1: return "set the antenna delay of anchor 1";
      case WaitDelay2: return "set the antenna delay of anchor 2";
      case WaitPosition2: return "anchor 2 calculates its position";
      case Done: return "calibrated";
      case Failed: break;
      default: return "";
    }

    switch (_error)
    {
      case WrongAnchor: return "ERROR: use anchor 3 or 4";
      case WrongDistance: return "ERROR: distances must be 0.3 to 100 m";
      case NoTriangle: return "ERROR: distances do not fit together (no triangle)";
      case AnchorMissing: return "ERROR: anchor 1 or 2 is not available (MQTT)";
      case NoMeasurement: return "ERROR: no UWB distance to anchor 1 or 2";
      case WrongResult: return "ERROR: result not plausible, check the distances and the Anchor-Ids";
      case Timeout: return "ERROR: no answer from anchor 1 or 2, please start again";
      default: return "ERROR";
    }
  }

private:
  static constexpr float MinDistance = 0.3f;
  static constexpr float MaxDistance = 100.0f;
  static constexpr uint32_t StepTimeout = 90000; // a survey needs max. 30 sec, another one may be active

  struct AnchorInfo
  {
    bool isKnown;
    bool hasPosition;
    uint16_t antennaDelay;
  };

  Handler &_handler;

  EState _state = Idle;
  EError _error = NoError;
  uint32_t _stateTime = 0;

  uint8_t _anchorId = 0;
  uint32_t _session = 0;
  float _real[3] = {};
  float _measured[3] = {}; // 1-2, 1-3, 2-3
  bool _hasMeasured2 = false;
  uint16_t _delay2 = 0;
  uint16_t _newDelay[3] = {};

  AnchorInfo _anchors[2] = {}; // anchor 1 and 2

  void SetState(EState state, uint32_t now)
  {
    _state = state;
    _stateTime = now;
  }

  bool Fail(EError error)
  {
    _state = Failed;
    _error = error;
    return false;
  }

  // 2 %: accuracy of the tape
  bool IsTriangle() const
  {
    float sum = _real[0] + _real[1] + _real[2];
    for (uint8_t i = 0; i < 3; i++)
    {
      if (_real[i] > (sum - _real[i]) * 1.02f)
      {
        return false;
      }
    }
    return true;
  }

  // only a discovery received after sending is a confirmation
  void Send(uint8_t id, EState state, uint32_t now)
  {
    _anchors[id - 1].isKnown = false;
    SetState(state, now);
    _handler.SendAntennaDelay(id, _newDelay[id - 1]);
  }

  bool IsConfirmed(uint8_t id) const
  {
    return _anchors[id - 1].isKnown && _anchors[id - 1].antennaDelay == _newDelay[id - 1];
  }

  void Calculate(uint32_t now)
  {
    float distance1 = _handler.GetDistance(1);

    if (_anchorId == 4)
    {
      uint16_t newDelay;
      if (!(distance1 > 0.0f))
      {
        Fail(NoMeasurement);
      }
      else if (!CalcAntennaDelay(_handler.GetAntennaDelay(), distance1 - _real[0], newDelay))
      {
        Fail(WrongResult);
      }
      else
      {
        _handler.SetAntennaDelay(newDelay);
        _handler.RestartPosition();
        SetState(Done, now);
      }
      return;
    }

    _measured[1] = distance1;
    _measured[2] = _handler.GetDistance(2);
    if (!(_measured[1] > 0.0f) || !(_measured[2] > 0.0f))
    {
      Fail(NoMeasurement);
      return;
    }

    const uint16_t oldDelay[3] = {_anchors[0].antennaDelay, _delay2, _handler.GetAntennaDelay()};
    if (!CalcAntennaDelays(_measured, _real, oldDelay, _newDelay))
    {
      Fail(WrongResult);
      return;
    }
    Send(1, WaitDelay1, now);
  }
};
