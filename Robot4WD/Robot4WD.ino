#include <ArduinoOTA.h>
#include <EEPROM.h>
#include <EepromConfig.h>
#include <SetupWiFi.h>
#include <StatusLed.h>
#include <WiFiSetupHal.h>

// https://arduinojson.org/?utm_source=meta&utm_medium=library.properties
// https://github.com/plapointe6/EspMQTTClient

#include "Config.h"
#include "Drive.h"
#include "MqttClient.h"
#include "Sensors.h"
#include "SetupPage.h"

String eepromStringBuffer[EConfigEEpromIdx::SizeIdx];

String DeviceName;
String MqttBroker;
String MqttUser;
String MqttPwd;
uint8_t CarNr = DEFAULT_CAR_NR;

EepromConfig eepromConfig(EConfigEEpromIdx::SizeIdx, 0, eepromStringBuffer);

SetupWebServer server(80);
SetupPage setupWiFi("Robot4WD", eepromConfig, server, STATUS_LED_PIN);

StatusLed statusLed(STATUS_LED_PIN, 500);

PicoMQTT::Client espMQTTClient;
Sensors sensors;
Drive drive(espMQTTClient, statusLed, sensors);

MqttClient mqttClient(espMQTTClient, drive, sensors);

void setup(void)
{
  Serial.begin(115200); // Initialising if(DEBUG)Serial Monitor

  EEPROM.begin(512);

  drive.Setup(); // first: motors must be off while waiting for WiFi

  CarNr = ToCarNr(eepromConfig.ReadStrings()[EConfigEEpromIdx::CarNrIdx]);
  Serial.printf("Car-Nr: %u\n", (uint)CarNr);

  sensors.Setup(CarNr); // car must not move => calibration of the gyro

  WiFi.setSleep(false); // modem sleep delays incoming MQTT messages

  setupWiFi.Setup();

  auto configString = eepromConfig.ReadStrings();

  DeviceName = configString[EConfigEEpromIdx::DeviceNameIdx];
  MqttBroker = configString[EConfigEEpromIdx::MqttBrokerIdx];
  MqttUser = configString[EConfigEEpromIdx::MqttUserIdx];
  MqttPwd = configString[EConfigEEpromIdx::MqttPwdIdx];

  ArduinoOTA.setHostname(DeviceName.c_str());
  ArduinoOTA.setPassword("Robot");
  ArduinoOTA.onStart([]() { drive.Go(0, 0, 0, 0, 0.0); }); // stop and clear queue, loop() is blocked during update
  ArduinoOTA.begin();

  espMQTTClient.host = MqttBroker.c_str();
  espMQTTClient.username = MqttUser.c_str();
  espMQTTClient.password = MqttPwd.c_str();
  espMQTTClient.client_id = DeviceName.c_str();
  mqttClient.onConnectionEstablished();
  espMQTTClient.begin();
  //  espMQTTClient.setMaxPacketSize(512);
  //  espMQTTClient.enableOTA("Robot");
  //  espMQTTClient.setMqttServer(MqttBroker.c_str(), MqttUser.c_str(), MqttPwd.c_str());
  //  espMQTTClient.setMqttClientName(DeviceName.c_str());
  //  espMQTTClient.enableDebuggingMessages(); // Enable debugging messages sent to serial output
}

// report if loop() was blocked (MQTT messages are not read during this time)
void CheckLoopTime()
{
  static uint32_t last = millis();

  auto now = millis();
  if (now - last > 50)
  {
    Serial.printf("LOOP: blocked for %u ms\n", (uint)(now - last));
  }
  last = millis();
}

void loop(void)
{
  CheckLoopTime();
  mqttClient.MqttClientloop();
  server.handleClient();
  drive.Poll();
  sensors.Loop();
  statusLed.Loop();
  ArduinoOTA.handle();
}
