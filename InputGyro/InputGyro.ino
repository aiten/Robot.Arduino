#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <EepromConfig.h>
#include <SetupWiFi.h>
#include <StatusLed.h>
#include <WiFiClient.h>

// https://arduinojson.org/?utm_source=meta&utm_medium=library.properties
// https://github.com/plapointe6/EspMQTTClient

#include "Config.h"
#include "MPU6050.h"
#include "SetupPage.h"

String eepromStringBuffer[EConfigEEpromIdx::SizeIdx];

String DeviceName;
String MqttBroker;
String MqttUser;
String MqttPwd;
String SendTo;

EepromConfig eepromConfig(EConfigEEpromIdx::SizeIdx, 0, eepromStringBuffer);

ESP8266WebServer server(80);
SetupPage setupWiFi("InputGyro", eepromConfig, server, STATUS_LED_PIN);

StatusLed statusLed(STATUS_LED_PIN, 500);

PicoMQTT::Client espMQTTClient;

MqttClient mqttClient(espMQTTClient);

MPU6050 mpu6050(mqttClient, statusLed);

void setup(void)
{
#if !defined(DONOTUSESERIAL) // use RX,TX on esp01
  Serial.begin(115200);      // Initialising if(DEBUG)Serial Monitor
#endif

  EEPROM.begin(512);

  setupWiFi.Setup();

  auto configString = eepromConfig.ReadStrings();

  DeviceName = configString[EConfigEEpromIdx::DeviceNameIdx];
  MqttBroker = configString[EConfigEEpromIdx::MqttBrokerIdx];
  MqttUser = configString[EConfigEEpromIdx::MqttUserIdx];
  MqttPwd = configString[EConfigEEpromIdx::MqttPwdIdx];
  SendTo = configString[EConfigEEpromIdx::SendToIdx];

  ArduinoOTA.setHostname(DeviceName.c_str());
  ArduinoOTA.setPassword("Robot");
  ArduinoOTA.begin();

  espMQTTClient.host = MqttBroker.c_str();
  espMQTTClient.username = MqttUser.c_str();
  espMQTTClient.password = MqttPwd.c_str();
  espMQTTClient.client_id = DeviceName.c_str();
  mqttClient.onConnectionEstablished();

  espMQTTClient.begin();
  // espMQTTClient.setMqttServer(MqttBroker.c_str(), MqttUser.c_str(), MqttPwd.c_str());
  // espMQTTClient.setMqttClientName(DeviceName.c_str());
  // espMQTTClient.enableDebuggingMessages(); // Enable debugging messages sent to serial output
  mpu6050.setupMPU6050();

  if (!mpu6050.IsPresent())
  {
    mqttClient.SetInfo("ERROR: MPU6050 not found");
  }
}

void loop(void)
{
  mqttClient.MqttClientloop();
  server.handleClient();
  mpu6050.loopMPU6050();
  statusLed.Loop();
  ArduinoOTA.handle();
}
