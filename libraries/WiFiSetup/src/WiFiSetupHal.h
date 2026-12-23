#pragma once

////////////////////////////////////////////////////////
// differences between ESP8266 and ESP32

#include <Arduino.h>

#if defined(ESP8266)

#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>

typedef ESP8266WebServer SetupWebServer;

#define WIFISETUP_ENC_NONE ENC_TYPE_NONE
#define WIFISETUP_CHIP "ESP8266"

#elif defined(ESP32)

#include <WebServer.h>
#include <WiFi.h>

typedef WebServer SetupWebServer;

#define WIFISETUP_ENC_NONE WIFI_AUTH_OPEN
#define WIFISETUP_CHIP "ESP32"

#else
#error "WiFiSetup: board not supported"
#endif
