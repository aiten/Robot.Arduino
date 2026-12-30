// Fixed UWB station (DWM1000) to measure the distance to the car (Robot4WD).
// At least 3 anchors, not in one line, are required to calculate the position.
// WiFi is used for the configuration, OTA and the MQTT discovery (position of the anchor),
// not for the measurement.

#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <EepromConfig.h>
#include <SetupWiFi.h>
#include <StatusLed.h>
#include <WiFiSetupHal.h>

#include "Config.h"
#include "Anchor.h"
#include "AnchorPosition.h"
#include "Calibration.h"
#include "MqttClient.h"
#include "SetupPage.h"
#include "StatusPage.h"

String eepromStringBuffer[EConfigEEpromIdx::SizeIdx];

String DeviceName;
String MqttBroker;
String MqttUser;
String MqttPwd;
uint8_t AnchorId = DEFAULT_ANCHOR_ID;
uint16_t AntennaDelay = DEFAULT_ANTENNA_DELAY;

EepromConfig eepromConfig(EConfigEEpromIdx::SizeIdx, 0, eepromStringBuffer);

SetupWebServer server(80);
SetupPage setupWiFi("UwbAnchor", eepromConfig, server, STATUS_LED_PIN);

StatusLed statusLed(STATUS_LED_PIN, 500);

PicoMQTT::Client espMQTTClient;

Anchor anchor;
AnchorPosition anchorPosition(anchor);

Calibration calibration(espMQTTClient, eepromConfig, anchor, anchorPosition);
MqttClient mqttClient(espMQTTClient, anchorPosition, calibration);
StatusPage statusPage(server, espMQTTClient, anchor, anchorPosition, calibration);

void setup(void)
{
  Serial.begin(115200);

  EEPROM.begin(512);

  auto configString = eepromConfig.ReadStrings();

  DeviceName = configString[EConfigEEpromIdx::DeviceNameIdx];
  MqttBroker = configString[EConfigEEpromIdx::MqttBrokerIdx];
  MqttUser = configString[EConfigEEpromIdx::MqttUserIdx];
  MqttPwd = configString[EConfigEEpromIdx::MqttPwdIdx];
  AnchorId = ToAnchorId(configString[EConfigEEpromIdx::AnchorIdIdx]);
  AntennaDelay = ToAntennaDelay(configString[EConfigEEpromIdx::AntennaDelayIdx]);

  if (DeviceName.isEmpty())
  {
    DeviceName = "UwbAnchor" + String(AnchorId);
  }

  anchor.Setup(); // before WiFi: setupWiFi.Setup() waits until WiFi is connected

  statusPage.Setup(); // before setupWiFi.Setup(): also available in AP mode
  setupWiFi.Setup();

  ArduinoOTA.setHostname(DeviceName.c_str());
  ArduinoOTA.setPassword("Robot");
  ArduinoOTA.begin();

  espMQTTClient.host = MqttBroker.c_str();
  espMQTTClient.username = MqttUser.c_str();
  espMQTTClient.password = MqttPwd.c_str();
  espMQTTClient.client_id = DeviceName.c_str();
  mqttClient.Setup();
  espMQTTClient.begin();
}

// very fast: no DWM1000, fast: no position, slow: ok
void ShowState()
{
  float x, y;
  if (anchor.GetState() == Anchor::NotFound)
  {
    statusLed.SetOnOffTime(50);
  }
  else
  {
    statusLed.SetOnOffTime(anchorPosition.GetPosition(x, y) ? 1000 : 250);
  }
}

void loop(void)
{
  mqttClient.MqttClientloop();
  server.handleClient();
  ShowState();
  statusLed.Loop();
  ArduinoOTA.handle();
}
