Based on DW1000 0.9.0 (https://github.com/thotro/arduino-dw1000, Apache License 2.0).
Only `src` and the meta files are included.

Changes for Robot.Arduino (marked with "Robot.Arduino" in the source):

* DW1000.cpp: compiles for ESP32 (no `SPI.usingInterrupt`)
* DW1000.cpp: IRQ pin 0xff = no interrupt, `DW1000.handleInterrupt()` must be polled.
  The interrupt handler uses SPI, this is not allowed in an ISR on ESP32.
* DW1000Ranging.cpp: `detectMessageType` returns -1 for unknown messages
* DW1000Ranging.cpp: more than MAX_DEVICES (4) anchors are ignored (was: buffer overflow)
* DW1000Ranging.cpp: messages for other devices are ignored (needed if more than one tag is active, e.g. the car and
  an anchor which measures the distances to the other anchors)
