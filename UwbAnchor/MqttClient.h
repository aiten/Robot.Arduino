#pragma once

#include "AnchorPosition.h"
#include "Calibration.h"
#include "Config.h"

#include <ArduinoJson.h>
#include <WiFiSetupHal.h>

class MqttClient
{
private:
  PicoMQTT::Client &_client;
  AnchorPosition &_position;
  Calibration &_calibration;

  bool _publishNow = true;
  uint32_t _lastPublish = 0;

  // the car and the other anchors need the position soon after they are started
  static const uint32_t DISCOVERY_INTERVAL = 10000;

public:
  MqttClient(PicoMQTT::Client &client, AnchorPosition &position, Calibration &calibration) : _client(client), _position(position), _calibration(calibration)
  {
  }

  void Setup()
  {
    // also after a reconnect
    _client.connected_callback = [this]() { _publishNow = true; };

    // position of the other anchors
    _client.subscribe(MQTT_DISCOVERY_ALL, [this](const String &payload) {
      _position.OnDiscovery(payload);
      _calibration.OnDiscovery(payload);
    });

    _calibration.Setup();
  }

  void PublishDiscovery()
  {
    JsonDocument doc;

    doc["ip"] = WiFi.localIP().toString();
    doc["upTime"] = millis() / 1000;
    doc["deviceName"] = DeviceName;
    doc["mqttBroker"] = MqttBroker;
    doc["mqttUser"] = MqttUser;
    doc["anchorId"] = AnchorId;
    doc["antennaDelay"] = AntennaDelay;

    float x, y;
    if (_position.GetPosition(x, y))
    {
      doc["x"] = Round(x);
      doc["y"] = Round(y);
      doc["z"] = 0; // same height as anchor 1
    }

    if (!_position.GetInfo().isEmpty())
    {
      doc["info"] = _position.GetInfo();
    }

    String output;
    serializeJson(doc, output);

    _client.publish(MQTT_DISCOVERY + "/config", output.c_str());
  }

  void MqttClientloop(void)
  {
    _client.loop();

    if (_calibration.Loop())
    {
      _publishNow = true;
    }

    if (_position.Loop())
    {
      _publishNow = true;
    }

    if (_publishNow || millis() - _lastPublish >= DISCOVERY_INTERVAL)
    {
      _publishNow = false;
      _lastPublish = millis();
      PublishDiscovery();
    }
  }

private:
  static double Round(float value) // cm
  {
    return round((double)value * 100) / 100;
  }
};
