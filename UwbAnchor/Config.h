#pragma once

#include <UwbRanging.h>

//////////////////////////////////////////

// Each anchor needs its own number: 1..4
// The position of the anchor is configured in Robot4WD/Config.h (UWB_ANCHORS)
#define ANCHOR_ID 1

// Calibration of this anchor:
// put the car (antenna) at a known distance, e.g. 3 m, and compare with the serial output.
// Measured 10 cm too long => +21, 10 cm too short => -21 (4.7 mm per step)
#define UWB_ANTENNA_DELAY UwbRanging::DefaultAntennaDelay

//////////////////////////////////////////

#if ANCHOR_ID < 1 || ANCHOR_ID > 4
#error "Config.h: ANCHOR_ID must be 1..4"
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S3)

// ESP32-S3 SuperMini, same pins as on the "UWB-Car Adapter v1"
#define PIN_UWB_RST 8
#define PIN_UWB_IRQ 9
#define PIN_UWB_CS 10
#define PIN_UWB_MOSI 11
#define PIN_UWB_SCK 12
#define PIN_UWB_MISO 13

#elif defined(ESP8266)

// LOLIN(WEMOS) D1: SCK = D5, MISO = D6, MOSI = D7 (fixed)
#define PIN_UWB_RST D0
#define PIN_UWB_IRQ D2
#define PIN_UWB_CS D1
#define PIN_UWB_MOSI -1
#define PIN_UWB_SCK -1
#define PIN_UWB_MISO -1

#else
#error "Config.h: no pins for this board"
#endif
