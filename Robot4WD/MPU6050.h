#pragma once

//////////////////////////////////////////

#include "Config.h"
#include <Wire.h>

//////////////////////////////////////////
// MPU6050: calculates the angle (yaw) of the car by integrating the gyro.
//
// - runs in its own task: loop() may block (e.g. MQTT reconnect)
// - the car must stand still for about 1 sec after power on (calibration)
// - angle 0 = direction at the end of the calibration, clockwise, 0..360 (same as "direction" of the drive)
// - any mounting position is possible: the vertical axis is taken from the accelerometer
// - optional: if no MPU6050 is found, IsPresent() returns false

class MPU6050
{
public:
  bool Setup()
  {
    Serial.println("MPU6050: MPU6050 setup");
    Wire.begin(PIN_MPU6050_SDA, PIN_MPU6050_SCL, 400000);

    _isPresent = Init();
    Serial.println(_isPresent ? "MPU6050: MPU6050 found, calibrating: do not move" : "MPU6050: no MPU6050 found");

    if (_isPresent)
    {
      // higher priority than loop() (1), same core => WiFi (core 0) is not disturbed
      xTaskCreatePinnedToCore([](void *param) { ((MPU6050 *)param)->Task(); }, "mpu6050", 4096, this, 3, nullptr, 1);
    }
    return _isPresent;
  }

  bool IsPresent() const
  {
    return _isPresent;
  }

  // return false: not present, not calibrated or connection lost
  bool GetAngle(float &angle) const
  {
    angle = _angle;
    return _isCalibrated;
  }

private:
  static const uint8_t I2cAddress = 0x68;
  static const uint8_t WindowSize = 100;                 // samples => 1 sec
  static constexpr float GyroScale = 1.0f / 32.8f;       // +-1000 deg/s
  static constexpr float AccScale = 1.0f / 8192.0f;      // +-4 g
  static constexpr float StillMaxSpread = 1.5f;          // deg/s, max-min within the window
  static constexpr float StillMaxDrift = 1.0f;           // deg/s

  bool _isPresent = false;
  volatile bool _isCalibrated = false;
  volatile float _angle = 0;

  float _bias[3] = {0, 0, 0};
  float _up[3] = {0, 0, 1};

  // current window, used to detect that the car stands still
  uint8_t _count = 0;
  float _min[3], _max[3], _sum[3], _accSum[3];

  static bool Write(uint8_t reg, uint8_t value)
  {
    Wire.beginTransmission(I2cAddress);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
  }

  static bool Read(uint8_t reg, uint8_t *data, uint8_t size)
  {
    Wire.beginTransmission(I2cAddress);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(I2cAddress, size) != size)
    {
      return false;
    }
    for (uint8_t i = 0; i < size; i++)
    {
      data[i] = Wire.read();
    }
    return true;
  }

  static bool Init()
  {
    uint8_t id;
    if (!Read(0x75, &id, 1)) // WHO_AM_I
    {
      return false;
    }

    Serial.printf("MPU6050: chip id=%02X\n", id);
    if (id != 0x68 && id != 0x70 && id != 0x71 && id != 0x73 && id != 0x98) // MPU6050 and compatible (MPU6500, ...)
    {
      return false;
    }

    if (!Write(0x6B, 0x80)) // PWR_MGMT_1: reset
    {
      return false;
    }
    delay(100);

    bool ok = Write(0x6B, 0x01); // clock = gyro
    delay(50);
    ok = Write(0x1A, 0x03) && ok;        // CONFIG: low pass filter 42 Hz
    ok = Write(0x1B, 0x10) && ok;        // MPU6050_CONFIG: +-1000 deg/s
    return Write(0x1C, 0x08) && ok;      // ACCEL_CONFIG: +-4 g
  }

  static bool ReadSample(float *gyro, float *acc)
  {
    uint8_t data[14];
    if (!Read(0x3B, data, sizeof(data)))
    {
      return false;
    }
    for (uint8_t i = 0; i < 3; i++)
    {
      acc[i] = (int16_t)(data[2 * i] << 8 | data[2 * i + 1]) * AccScale;
      gyro[i] = (int16_t)(data[2 * i + 8] << 8 | data[2 * i + 9]) * GyroScale;
    }
    return true;
  }

  // The gyro has an offset, depending on the temperature => measure it whenever the car stands still
  void CheckStill(const float *gyro, const float *acc)
  {
    for (uint8_t i = 0; i < 3; i++)
    {
      if (_count == 0)
      {
        _min[i] = _max[i] = gyro[i];
        _sum[i] = _accSum[i] = 0;
      }
      _min[i] = min(_min[i], gyro[i]);
      _max[i] = max(_max[i], gyro[i]);
      _sum[i] += gyro[i];
      _accSum[i] += acc[i];
    }

    if (++_count < WindowSize)
    {
      return;
    }
    _count = 0;

    for (uint8_t i = 0; i < 3; i++)
    {
      if (_max[i] - _min[i] > StillMaxSpread || (_isCalibrated && fabsf(_sum[i] / WindowSize - _bias[i]) > StillMaxDrift))
      {
        return; // moving
      }
    }

    if (_isCalibrated)
    {
      for (uint8_t i = 0; i < 3; i++)
      {
        _bias[i] += 0.2f * (_sum[i] / WindowSize - _bias[i]);
      }
      return;
    }

    float length = sqrtf(_accSum[0] * _accSum[0] + _accSum[1] * _accSum[1] + _accSum[2] * _accSum[2]);
    if (length < 0.5f * WindowSize)
    {
      return; // no valid gravity
    }

    for (uint8_t i = 0; i < 3; i++)
    {
      _bias[i] = _sum[i] / WindowSize;
      _up[i] = _accSum[i] / length;
    }

    _angle = 0;
    _isCalibrated = true;
    Serial.printf("MPU6050: calibrated, offset=%.2f/%.2f/%.2f deg/s, angle=0\n", _bias[0], _bias[1], _bias[2]);
  }

  void Task()
  {
    float lastRate = 0;
    uint32_t lastTime = micros();
    uint8_t errors = 0;
    TickType_t wakeTime = xTaskGetTickCount();

    while (true)
    {
      xTaskDelayUntil(&wakeTime, pdMS_TO_TICKS(10));

      float gyro[3];
      float acc[3];

      if (!ReadSample(gyro, acc))
      {
        if (++errors >= 10)
        {
          // connection lost: the angle is unknown => start again
          if (_isCalibrated)
          {
            Serial.println("MPU6050: connection lost");
          }
          _isCalibrated = false;
          _count = 0;
          vTaskDelay(pdMS_TO_TICKS(1000));
          if (Init())
          {
            errors = 0;
          }
          lastRate = 0;
          lastTime = micros();
          wakeTime = xTaskGetTickCount();
        }
        continue;
      }
      errors = 0;

      uint32_t now = micros();
      float dt = (now - lastTime) / 1000000.0f;
      lastTime = now;

      if (_isCalibrated)
      {
        // rotation around the vertical axis, gyro: counterclockwise => negate
        float rate = 0;
        for (uint8_t i = 0; i < 3; i++)
        {
          rate -= (gyro[i] - _bias[i]) * _up[i];
        }

        float angle = fmodf(_angle + (rate + lastRate) / 2 * dt, 360.0f);
        _angle = angle < 0 ? angle + 360.0f : angle;
        lastRate = rate;
      }

      CheckStill(gyro, acc);
    }
  }
};
