Robot.Arduino

Robot project using Mqtt

What you need:

* A WLAN  
  I use a simple WiFi Router for this project.
* A Mqtt-broker.  
  You can use a minimal broker running on a esp8266 - see Sketch RobotMqttBroker
* Devices, like a esp8266 LOLIN(WEMOS) D1
* To send Mqtt command to the devices, you can use  
  * "MQTT-Explorer-0.4.0-beta1.exe" or
  * see https://github.com/aiten/Robot
  

To run (and compile) all the sketches, please:

* Set Sketchbook location (Arduino Menu: File:Preferences...) to this folder
* Install additional libraries:
  * ArduinoJson (by Benoit Blanchon)
  * EspMQTTClient (by Patrick Lapointe)
  * PicoMQTT (by Michal Lesniewski)
  * PubSubClient (by Nick O'Leary) - included by EspMQTTClient
  * HX711 (by Rob Tillaart) - use for InputForce

Install 8266 Arduino environment

* see e.g. https://arduino-esp8266.readthedocs.io/en/latest/installing.html#
* enter the following text in "Additional board manager URLs:" (Arduino Menu: File:Preferences...):  http://arduino.esp8266.com/stable/package_esp8266com_index.json
* Install ESP8266 Boards

Robot4WD on ESP32-S3 SuperMini (UWB-Car Adapter)

* Select the pin assignment in Robot4WD/Config.h: enable exactly one of PINS_ESP8266_SINGLE_LN298, PINS_ESP8266_TWO_LN298, PINS_ESP32S3_UWB_ADAPTER
* Install the board package "esp32 by Espressif Systems", version 3.x
* Board: "ESP32S3 Dev Module", USB CDC On Boot: "Enabled", Flash Size: "4MB", Partition Scheme: with OTA (e.g. "Default 4MB with spiffs")

Robot4WD: optional sensors (only with the UWB-Car Adapter)

* The sensors are detected at startup, the car also works without them.
* MPU6050 (gyro): the car must stand still for about 1-2 seconds after power on.
* DWM1000 (UWB): needs 3 or 4 anchors with the sketch UwbAnchor (ESP32-S3 or LOLIN(WEMOS) D1), not in one line.
  * UwbAnchor/Config.h: set a different ANCHOR_ID (1..4) for each anchor
  * Robot4WD/Config.h: set the position of the anchors in UWB_ANCHORS (the default values are only an example)
  * Calibration: compare the serial output of the anchor with a known distance, adjust UWB_ANTENNA_DELAY in UwbAnchor/Config.h
* The values are added to robot/stat/xxx/drive when the car starts to drive (missing, if not available):
  * angle: degree, clockwise, 0 = direction of the car at power on (not related to x/y)
  * x, y: position in m, posError: mean deviation of the measured distances in m
* libraries/DW1000 is a modified version (see CHANGES.md), do not replace it with the Library Manager

Device configuration
* An AP is opened, if the device cannot connect to the specified WLAN.  
  The name of the AP is e.g. Robot4WD_xxxxxx (xxxxxx is a unique number)
* To configure the device, please goto page 192.168.4.1  
