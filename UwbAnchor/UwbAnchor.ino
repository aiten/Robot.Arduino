// Fixed UWB station (DWM1000) to measure the distance to the car (Robot4WD).
// At least 3 anchors, not in one line, are required to calculate the position.
// WiFi is used for the configuration, OTA and the MQTT discovery, not for the measurement.

#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <EepromConfig.h>
#include <SetupWiFi.h>
#include <StatusLed.h>
#include <WiFiSetupHal.h>

#include "Config.h"
#include "Anchor.h"
#include "MqttClient.h"
#include "SetupPage.h"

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

MqttClient mqttClient(espMQTTClient);

Anchor anchor;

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

// report a missing DWM1000: status led and MQTT discovery
void CheckAnchorState()
{
  static auto lastState = Anchor::Starting;

  auto state = anchor.GetState();
  if (state != lastState)
  {
    lastState = state;
    bool isRunning = state == Anchor::Running;
    statusLed.SetOnOffTime(isRunning ? 1000 : 50);
    mqttClient.SetInfo(isRunning ? "" : "ERROR: DWM1000 not found");
    mqttClient.PublishDiscovery();
  }
}

void loop(void)
{
  mqttClient.MqttClientloop();
  server.handleClient();
  CheckAnchorState();
  statusLed.Loop();
  ArduinoOTA.handle();
}
