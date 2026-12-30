#pragma once

//////////////////////////////////////////

#include "Config.h"
#include <SetupWiFi.h>

//////////////////////////////////////////

class SetupPage : public SetupWiFi
{
private:
  typedef SetupWiFi super;

public:
  SetupPage(const char *nameSID, EepromConfig &config, SetupWebServer &server, uint8_t statusPin) : super(nameSID, config, server, statusPin)
  {
  }

protected:
  virtual String ConfigureAddValues() override
  {
    auto configString = GetConfig().ReadStrings();
    String deviceName = configString[EConfigEEpromIdx::DeviceNameIdx];
    String mqttBroker = configString[EConfigEEpromIdx::MqttBrokerIdx];
    String mqttUser = configString[EConfigEEpromIdx::MqttUserIdx];
    String mqttPwd = configString[EConfigEEpromIdx::MqttPwdIdx];
    String anchorId(ToAnchorId(configString[EConfigEEpromIdx::AnchorIdIdx]));
    String antennaDelay(ToAntennaDelay(configString[EConfigEEpromIdx::AntennaDelayIdx]));

    return "<label>Name:</label><input name='name'  value=\"" + deviceName +
           "\" maxlength=32><br />"
           "<label>Mqtt-Broker:</label><input name='mqttBroker' value=\"" +
           mqttBroker +
           "\" maxlength=32><br />"
           "<label>Mqtt-User:</label><input name='mqttUser' value=\"" +
           mqttUser +
           "\" maxlength=32><br />"
           "<label>Mqtt-Pwd:</label><input type=\"password\" name='mqttPwd' value=\"" +
           mqttPwd +
           "\" maxlength=32><br />"
           "<label>Anchor-Id:</label><input type=\"number\" name='anchorId' min=1 max=" +
           String(UwbRanging::MaxAnchors + 0) + " value=\"" +
           anchorId +
           "\"><br />"
           "<label>Antenna-Delay:</label><input type=\"number\" name='antennaDelay' min=1 max=65535 value=\"" +
           antennaDelay + "\"><br />"
           "<a href='/status'>Status</a><br />";
  }

  virtual bool StoreValues(String *configString) override
  {
    if (!super::StoreValues(configString))
    {
      return false;
    }

    configString[EConfigEEpromIdx::DeviceNameIdx] = GetServer().arg("name");
    configString[EConfigEEpromIdx::MqttBrokerIdx] = GetServer().arg("mqttBroker");
    configString[EConfigEEpromIdx::MqttUserIdx] = GetServer().arg("mqttUser");
    configString[EConfigEEpromIdx::MqttPwdIdx] = GetServer().arg("mqttPwd");
    configString[EConfigEEpromIdx::AnchorIdIdx] = String(ToAnchorId(GetServer().arg("anchorId")));
    configString[EConfigEEpromIdx::AntennaDelayIdx] = String(ToAntennaDelay(GetServer().arg("antennaDelay")));
    return true;
  }
};
