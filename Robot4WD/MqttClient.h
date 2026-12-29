#pragma once

#include "Config.h"
#include "Drive.h"
#include "Sensors.h"

#include <ArduinoJson.h>

class MqttClient
{
private:
  PicoMQTT::Client &_client;
  Drive &_drive;
  Sensors &_sensors;

public:
  MqttClient(PicoMQTT::Client &client, Drive &drive, Sensors &sensors) : _client(client), _drive(drive), _sensors(sensors)
  {
  }

  uint32_t defaultSpeed = 255;
  uint32_t defaultDuration = 250;

  void PublishDiscovery()
  {
    JsonDocument doc;

    doc["ip"] = WiFi.localIP().toString();
    doc["upTime"] = millis() / 1000;
    doc["deviceName"] = DeviceName;
    doc["mqttBroker"] = MqttBroker;
    doc["mqttUser"] = MqttUser;
    doc["carNr"] = CarNr;

    String output;
    serializeJson(doc, output);

    _client.publish(MQTT_DISCOVERY + "/config", output.c_str());
  }

  bool GoOrDrive(const char *msg, const String &payload, uint16_t &direction, uint32_t &duration, uint8_t &speed, uint &id, float &time)
  {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);

    if (error)
    {
      Serial.print(F("deserializeJson() failed: "));
      Serial.println(error.f_str());
      return false;
    }

    direction = doc["direction"] | 0;
    duration = doc["duration"] | defaultDuration;
    speed = doc["speed"] | defaultSpeed;
    id = doc["id"] | 0;
    time = doc["time"] | 0.0;

    // char buffer[128];
    // snprintf(buffer, sizeof(buffer), "ROBOT: %s: direction=%u, speed=%u, duration=%u", msg, (uint)direction, speed, duration);

    return true;
  }

  // Compare the timestamp of the sender with our time.
  // The clocks are not in sync => the fastest message defines "0 ms late".
  void CheckLate(uint id, float time)
  {
    static bool first = true;
    static int32_t minOffset;
    static uint32_t lastAdjust;

    if (time <= 0.0)
    {
      return; // no timestamp
    }

    uint32_t now = millis();
    int32_t offset = (int32_t)(now - (uint32_t)(time * 1000.0));
    int32_t late = offset - minOffset;

    if (first || late < 0 || late > 10000) // > 10 sec: sender restarted
    {
      first = false;
      minOffset = offset;
      lastAdjust = now;
      return;
    }

    if (now - lastAdjust > 10000) // compensate clock drift
    {
      minOffset++;
      lastAdjust = now;
    }

    if (late > 100)
    {
      Serial.printf("MQTT: id=%u is %d ms late, rssi=%d dBm\n", id, (int)late, (int)WiFi.RSSI());
    }
  }

  void onConnectionEstablished()
  {
    _client.subscribe(MQTT_CMND + "/reset", [](const String &) {
      // setupWiFi.LeaveNetwork();
      Serial.println("Reset WiFi connection: please reboot");
    });

    _client.subscribe(MQTT_CMND + "/drive", [&](const String &payload) {
      uint16_t direction;
      uint32_t duration;
      uint8_t speed;
      uint id;
      float time;

      if (this->GoOrDrive("drive", payload, direction, duration, speed, id, time))
      {
        this->_drive.Queue(direction, duration, speed, id, time);
      }
    });

    _client.subscribe(MQTT_CMND + "/go", [&](const String &payload) {
      uint16_t direction;
      uint32_t duration;
      uint8_t speed;
      uint id;
      float time;

      if (this->GoOrDrive("drive", payload, direction, duration, speed, id, time))
      {
        this->CheckLate(id, time);
        this->_drive.Go(direction, duration, speed, id, time);
      }
    });

    _client.subscribe(MQTT_CMND + "/stop", [&](const String &payload) { this->_drive.Go(0, 0, 0, 0, 0.0); });

#if defined(PIN_UWB_CS)
    _client.subscribe(MQTT_DISCOVERY_ALL, [this](const String &payload) { _sensors.OnDiscovery(payload); });
#endif

    PublishDiscovery();
  }

  // robot/stat/xxx/position: x, y, posError, age (UWB), angle (MPU6050), only available values
  // every POSITION_INTERVAL if changed, at least every POSITION_MAX_INTERVAL
  void PublishPosition()
  {
    static uint32_t lastCheck = 0;
    static uint32_t lastPublish = 0;

    uint32_t now = millis();
    if (now - lastCheck < POSITION_INTERVAL)
    {
      return;
    }
    lastCheck = now;

    JsonDocument doc;
    bool isChanged = _sensors.AddPosition(doc);

    if (doc.size() == 0 || (!isChanged && now - lastPublish < POSITION_MAX_INTERVAL) || !_client.connected())
    {
      return;
    }
    lastPublish = now;

    doc["time"] = now; // ms since start of the car

    String output;
    serializeJson(doc, output);
    _client.publish(MQTT_STAT + "/position", output.c_str());
  }

  void MqttClientloop(void)
  {
    static uint32_t until = 0;

    _client.loop();

    PublishPosition();

    if (until <= millis())
    {
      until = millis() + 60000;
      Serial.println("wait ...");
      PublishDiscovery();
    }
  }
};