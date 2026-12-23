#pragma once

#include <Arduino.h>

//////////////////////////////////////////

// Hardware / pin assignment: enable exactly one
// (the board selected in the Arduino IDE must match)

//#define PINS_ESP8266_SINGLE_LN298 // LOLIN(WEMOS) D1, one L298
//#define PINS_ESP8266_TWO_LN298    // LOLIN(WEMOS) D1, two L298
#define PINS_ESP32S3_UWB_ADAPTER  // ESP32-S3 SuperMini on "UWB-Car Adapter v1" (Eagle: Robot/4wdAdapter)

//////////////////////////////////////////

enum EConfigEEpromIdx {
  SSIDIdx = 0,
  PwdIdx,
  DeviceNameIdx,
  MqttBrokerIdx,
  MqttUserIdx,
  MqttPwdIdx,

  SizeIdx // to calculate max
};

//////////////////////////////////////////

// PIN_xxx_FW / PIN_xxx_BW: L298 inputs (PWM) for forward / backward
// PIN_xxx2_xx:             second L298 (optional)
// PIN_ONOFF:               HIGH while driving (optional)

#if defined(PINS_ESP8266_SINGLE_LN298) + defined(PINS_ESP8266_TWO_LN298) + defined(PINS_ESP32S3_UWB_ADAPTER) != 1
#error "Config.h: enable exactly one PINS_xxx define"
#endif

#if defined(PINS_ESP8266_SINGLE_LN298)

#if !defined(ESP8266)
#error "PINS_ESP8266_SINGLE_LN298 requires an ESP8266 board"
#endif

#define PIN_LEFT_FW D5
#define PIN_LEFT_BW D6
#define PIN_RIGHT_FW D7
#define PIN_RIGHT_BW D8

#define PIN_ONOFF D0

#define STATUS_LED_PIN LED_BUILTIN

#elif defined(PINS_ESP8266_TWO_LN298)

#if !defined(ESP8266)
#error "PINS_ESP8266_TWO_LN298 requires an ESP8266 board"
#endif

#define PIN_LEFT_FW D1 // front left
#define PIN_LEFT_BW D2
#define PIN_LEFT2_FW D3 // rear left
#define PIN_LEFT2_BW D4
#define PIN_RIGHT_FW D6 // front right
#define PIN_RIGHT_BW D5
#define PIN_RIGHT2_FW D8 // rear right
#define PIN_RIGHT2_BW D7

#define PIN_ONOFF D0

#define STATUS_LED_PIN LED_BUILTIN

#elif defined(PINS_ESP32S3_UWB_ADAPTER)

#if !defined(CONFIG_IDF_TARGET_ESP32S3)
#error "PINS_ESP32S3_UWB_ADAPTER requires an ESP32-S3 board"
#endif

// J1: L298, ENA/ENB are not connected => jumpers must be set on the L298 module
#define PIN_LEFT_FW 4  // IN1
#define PIN_LEFT_BW 5  // IN2
#define PIN_RIGHT_FW 6 // IN3
#define PIN_RIGHT_BW 7 // IN4

#define STATUS_LED_PIN 48 // LED on the SuperMini

// available on the adapter, not used yet
#define PIN_VBAT_SENSE 1 // divider 100k / 33k
#define PIN_IMU_SDA 2    // J3
#define PIN_IMU_SCL 3
#define PIN_UWB_RST 8 // J2: DW1000
#define PIN_UWB_IRQ 9
#define PIN_UWB_CS 10
#define PIN_UWB_MOSI 11
#define PIN_UWB_SCK 12
#define PIN_UWB_MISO 13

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

//////////////////////////////////////////

#define MQTT_DISCOVERY "robot/discovery/" + DeviceName
#define MQTT_CMND "robot/cmnd/" + DeviceName
#define MQTT_STAT "robot/stat/" + DeviceName

//////////////////////////////////////////
