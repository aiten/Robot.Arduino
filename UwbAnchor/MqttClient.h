#pragma once

#include "Config.h"

#include <ArduinoJson.h>
#include <WiFiSetupHal.h>

class MqttClient
{
private:
  PicoMQTT::Client &_client;

  String _info;
  bool _publishNow = true;
  uint32_t _lastPublish = 0;

  static const uint32_t DISCOVERY_INTERVAL = 60000;

public:
  MqttClient(PicoMQTT::Client &client) : _client(client)
  {
  }

  void SetInfo(String info)
  {
    _info = info;
  }

  String GetInfo()
  {
    return _info;
  }

  void Setup()
  {
    // also after a reconnect
    _client.connected_callback = [this]() { _publishNow = true; };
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

    if (!_info.isEmpty())
    {
      doc["info"] = _info;
    }

    String output;
    serializeJson(doc, output);

    _client.publish(MQTT_DISCOVERY + "/config", output.c_str());
  }

  void MqttClientloop(void)
  {
    _client.loop();

    if (_publishNow || millis() - _lastPublish >= DISCOVERY_INTERVAL)
    {
      _publishNow = false;
      _lastPublish = millis();
      PublishDiscovery();
    }
  }
};
