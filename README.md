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
* DWM1000 (UWB): needs 3 or 4 anchors with the sketch UwbAnchor (ESP32-S3), not in one line.
  * UwbAnchor setup page (see "Device configuration"): set a different Anchor-Id (1..4) for each anchor
  * The anchors measure the distances to each other after the start and calculate their position. All anchors must be at the same height.
    * Anchor 1: origin (0,0,0), anchor 2: on the x axis (x,0,0), anchor 3: y > 0, anchor 4: anywhere
    * View from above: anchor 3 must be on the left side of the line from anchor 1 to 2, otherwise the coordinates are mirrored
    * The car gets no position while an anchor is measuring (some seconds, max. 30)
    * Anchor moved: restart it. Anchor 1 moved: restart all anchors
  * The car reads the position of the anchors from the MQTT discovery => anchors and car need the same MQTT broker
  * Robot4WD/Config.h: set UWB_ANCHOR_HEIGHT, if the anchors are not on the floor
  * Calibration (Antenna-Delay): the anchors calculate it from distances measured with a tape (antenna to antenna)
    * Everything is entered on the status page of anchor 1: distances 1-2, 1-3, 2-3 and, if anchor 4 is used, 1-4
    * Only anchor 4 is new, the others are already calibrated: enter only 1-4
    * The new values are stored, the anchors measure their position again. All anchors need MQTT, no car gets a position during this time
    * The car is not calibrated (UWB_ANTENNA_DELAY in Robot4WD/Config.h): an error of the car is the same for all anchors
    * Manual alternative: Antenna-Delay on the setup page of the anchor
  * The anchor sends robot/discovery/xxx/config every 10 seconds: anchorId, x, y, z (m, missing if not known yet) and info (reason, if there is no position)
  * WiFi/MQTT is only needed until all positions are known, the anchor also answers the car without WiFi
  * Status page of the anchor: http://(ip of the anchor)/status, or 192.168.4.1/status if the AP is open (data as JSON: /api/status)
    * State, position, distances to the other anchors and to the cars, WiFi and MQTT
    * "Measure position again": same as a restart of the anchor
    * Calibration of the antenna delay, see above
* More than one car: set a different Car-Nr (1..4) on the setup page of each car
  * Each car measures in its own time slot (UWB_MAX_CARS, UWB_FAST_MODE in libraries/UwbRanging/src/UwbRanging.h, same for cars and anchors)
  * The time slots are synchronized with the WiFi access point (TSF timer) => all cars must use the same access point
  * Positions per second and car: 1000 / (slot time * UWB_MAX_CARS), slot time 160 ms (UWB_FAST_MODE 0) or 30 ms (UWB_FAST_MODE 1, not tested yet)
  * An anchor can handle max. 4 cars (MAX_DEVICES of the DW1000 library)
* robot/stat/xxx/position: every 100 ms if the position or the angle has changed, at least every second
  * x, y, posError, angle: see below, age: ms since the UWB measurement, time: ms since the start of the car
* The values are added to robot/stat/xxx/drive when the car starts to drive (missing, if not available):
  * angle: degree, clockwise, 0 = direction of the car at power on (not related to x/y)
  * x, y: position in m, posError: mean deviation of the measured distances in m
* libraries/DW1000 is a modified version (see CHANGES.md), do not replace it with the Library Manager

Device configuration
* An AP is opened, if the device cannot connect to the specified WLAN.  
  The name of the AP is e.g. Robot4WD_xxxxxx (xxxxxx is a unique number)
* To configure the device, please goto page 192.168.4.1  
