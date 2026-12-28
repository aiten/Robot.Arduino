#pragma once

#include <Arduino.h>
#include <UwbRanging.h>

//////////////////////////////////////////

enum EConfigEEpromIdx {
  SSIDIdx = 0,
  PwdIdx,
  DeviceNameIdx,
  MqttBrokerIdx,
  MqttUserIdx,
  MqttPwdIdx,
  AnchorIdIdx,
  AntennaDelayIdx,

  SizeIdx // to calculate max
};

//////////////////////////////////////////

// Default values, used until the anchor is configured (setup page)

// Each anchor needs its own number: 1..4
// 1: origin, 2: on the x axis, 3: y > 0, 4: anywhere (see AnchorGeometry.h)
#define DEFAULT_ANCHOR_ID 1

// Calibration of the anchor:
// put the car (antenna) at a known distance, e.g. 3 m, and compare with the serial output.
// Measured 10 cm too long => +21, 10 cm too short => -21 (4.7 mm per step)
#define DEFAULT_ANTENNA_DELAY UwbRanging::DefaultAntennaDelay

//////////////////////////////////////////

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "UwbAnchor requires an ESP32-S3 board"
#endif

// ESP32-S3 SuperMini, same pins as on the "UWB-Car Adapter v1"
#define PIN_UWB_RST 8
#define PIN_UWB_IRQ 9
#define PIN_UWB_CS 10
#define PIN_UWB_MOSI 11
#define PIN_UWB_SCK 12
#define PIN_UWB_MISO 13

#define STATUS_LED_PIN 48 // LED on the SuperMini

//////////////////////////////////////////

#include <EepromConfig.h>
#include <PicoMQTT.h>
#include <StatusLed.h>

//////////////////////////////////////////

extern String DeviceName;
extern String MqttBroker;
extern String MqttUser;
extern String MqttPwd;
extern uint8_t AnchorId;
extern uint16_t AntennaDelay;

//////////////////////////////////////////

// convert the (stored or entered) text, return the default value if the text is not valid

inline uint8_t ToAnchorId(const String &text)
{
  long id = text.toInt();
  return id >= 1 && id <= UwbRanging::MaxAnchors ? id : DEFAULT_ANCHOR_ID;
}

inline uint16_t ToAntennaDelay(const String &text)
{
  long antennaDelay = text.toInt();
  return antennaDelay >= 1 && antennaDelay <= 0xffff ? antennaDelay : DEFAULT_ANTENNA_DELAY;
}

//////////////////////////////////////////

#define MQTT_DISCOVERY "robot/discovery/" + DeviceName
#define MQTT_DISCOVERY_ALL "robot/discovery/+/config"

//////////////////////////////////////////
