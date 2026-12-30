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

// Calibration of the anchor: use the status page of anchor 1 (see Calibration.h) or manually:
// put the car (antenna) at a known distance, e.g. 3 m, and compare with the serial output.
// Measured 10 cm too long => +21, 10 cm too short => -21 (4.7 mm per step)
#define DEFAULT_ANTENNA_DELAY UwbRanging::DefaultAntennaDelay

//////////////////////////////////////////

#if defined(CONFIG_IDF_TARGET_ESP32S3)

// ESP32-S3 SuperMini, same pins as on the "UWB-Car Adapter v1"
#define PIN_UWB_RST 8
#define PIN_UWB_IRQ 9
#define PIN_UWB_CS 10
#define PIN_UWB_MOSI 11
#define PIN_UWB_SCK 12
#define PIN_UWB_MISO 13

#define STATUS_LED_PIN 48 // LED on the SuperMini

#elif defined(CONFIG_IDF_TARGET_ESP32C6) // TEMP-C6: only for tests without an ESP32-S3, remove this block

// do not use 12, 13 (USB) and 8, 9 (boot)
#define PIN_UWB_RST 2
#define PIN_UWB_IRQ 3
#define PIN_UWB_CS 18
#define PIN_UWB_MOSI 19
#define PIN_UWB_MISO 20
#define PIN_UWB_SCK 21

#define STATUS_LED_PIN 0xff // no status LED

#else
#error "UwbAnchor requires an ESP32-S3 board" // TEMP-C6: or ESP32-C6
#endif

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
#define MQTT_CMND "robot/cmnd/" + DeviceName
#define MQTT_STAT "robot/stat/" + DeviceName
#define MQTT_STAT_ALL String("robot/stat/+")

//////////////////////////////////////////
