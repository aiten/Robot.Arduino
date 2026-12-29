#pragma once

//////////////////////////////////////////

#include "Config.h"
#include <ArduinoJson.h>

#if defined(PIN_MPU6050_SDA)
#include "MPU6050.h"
#endif

#if defined(PIN_UWB_CS)
#include "UwbPosition.h"
#endif

//////////////////////////////////////////
// Optional sensors: gyro (angle) and UWB (position).
// Without pins in Config.h they are not compiled, with pins they are detected at startup.

class Sensors
{
private:
#if defined(PIN_MPU6050_SDA)
  MPU6050 _mpu6050;
#endif
#if defined(PIN_UWB_CS)
  UwbPosition _uwb;
#endif

public:
  void Setup()
  {
#if defined(PIN_MPU6050_SDA)
    _mpu6050.Setup();
#endif
#if defined(PIN_UWB_CS)
    _uwb.Setup();
#endif
  }

#if defined(PIN_UWB_CS)
  // discovery of any device: only the position of the UWB anchors is used
  void OnDiscovery(const String &payload)
  {
    JsonDocument doc;
    if (deserializeJson(doc, payload))
    {
      return;
    }

    uint8_t id = doc["anchorId"] | 0;
    if (id != 0 && doc["x"].is<float>() && doc["y"].is<float>())
    {
      _uwb.SetAnchor(id, doc["x"], doc["y"], doc["z"] | 0.0f);
    }
  }
#endif

  // add only values which are available
  // angle: degree, clockwise, 0 = direction at startup
  // x, y, posError: m
  void AddValues(JsonDocument &doc)
  {
#if defined(PIN_MPU6050_SDA)
    float angle;
    if (_mpu6050.GetAngle(angle))
    {
      doc["angle"] = Round(angle, 10);
    }
#endif
#if defined(PIN_UWB_CS)
    float x, y, error;
    if (_uwb.GetPosition(x, y, error))
    {
      doc["x"] = Round(x, 100);
      doc["y"] = Round(y, 100);
      doc["posError"] = Round(error, 100);
    }
#endif
  }

  // debug output every 5 sec
  void Loop()
  {
#if defined(PIN_MPU6050_SDA) || defined(PIN_UWB_CS)
    static uint32_t last = 0;
    if (millis() - last < 5000)
    {
      return;
    }
    last = millis();
#endif

#if defined(PIN_MPU6050_SDA)
    float angle;
    if (_mpu6050.GetAngle(angle))
    {
      Serial.printf("MPU6050: angle=%.1f\n", angle);
    }
    else if (_mpu6050.IsPresent())
    {
      Serial.println("MPU6050: not calibrated, do not move");
    }
#endif
#if defined(PIN_UWB_CS)
    if (_uwb.IsPresent())
    {
      float x, y, error;
      Serial.print("UWB:");
      _uwb.PrintDistances();
      if (_uwb.GetPosition(x, y, error))
      {
        Serial.printf(" => x=%.2f, y=%.2f, error=%.2f\n", x, y, error);
      }
      else
      {
        Serial.println(" no position");
      }
    }
#endif
  }

private:
  static double Round(float value, int factor)
  {
    return round((double)value * factor) / factor;
  }
};
