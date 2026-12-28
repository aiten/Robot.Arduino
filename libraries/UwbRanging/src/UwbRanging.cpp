#include "UwbRanging.h"

#include <DW1000Ranging.h>
#include <SPI.h>

////////////////////////////////////////////////////////

static uint8_t _irqPin;
static uint8_t _anchorId;
static UwbRanging::RangeHandler _onRange;
static UwbRanging::DeviceHandler _onDevice;

////////////////////////////////////////////////////////

static bool IsConnected(const UwbRanging::Pins &pins)
{
  pinMode(pins.cs, OUTPUT);
  digitalWrite(pins.cs, HIGH);

  // reset: never drive the pin HIGH
  digitalWrite(pins.rst, LOW);
  pinMode(pins.rst, OUTPUT);
  delay(2);
  pinMode(pins.rst, INPUT);
  delay(10);

  uint32_t deviceId = 0;

  SPI.beginTransaction(SPISettings(2000000L, MSBFIRST, SPI_MODE0));
  digitalWrite(pins.cs, LOW);
  SPI.transfer(0x00); // read register 0x00: DEV_ID
  for (uint8_t i = 0; i < 4; i++)
  {
    deviceId |= (uint32_t)SPI.transfer(0x00) << (8 * i);
  }
  digitalWrite(pins.cs, HIGH);
  SPI.endTransaction();

  Serial.printf("UWB: device id=%08X\n", (uint)deviceId);

  return (deviceId >> 16) == 0xDECA;
}

bool UwbRanging::Begin(const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice)
{
#if defined(ESP32)
  SPI.begin(pins.sck, pins.miso, pins.mosi, -1);
#else
  SPI.begin();
#endif

  if (!IsConnected(pins))
  {
    return false;
  }

  _irqPin = pins.irq;
  _onRange = onRange;
  _onDevice = onDevice;

#if defined(ESP32)
  pinMode(_irqPin, INPUT_PULLDOWN);
#else
  pinMode(_irqPin, INPUT);
#endif

  // Begin...() can be called more than once: forget the devices of the previous role
  while (DW1000Ranging.getNetworkDevicesNumber() > 0)
  {
    DW1000Ranging.removeNetworkDevices(0);
  }

  // 0xff: no interrupt, see Loop()
  DW1000Ranging.initCommunication(pins.rst, pins.cs, 0xff);
  DW1000.setAntennaDelay(antennaDelay);

  DW1000Ranging.attachNewRange([]() {
    auto device = DW1000Ranging.getDistantDevice();
    if (_onRange)
    {
      _onRange(device->getShortAddress(), device->getRange(), device->getRXPower());
    }
  });
  DW1000Ranging.attachNewDevice([](DW1000Device *device) {
    if (_onDevice)
    {
      _onDevice(device->getShortAddress(), true);
    }
  });
  DW1000Ranging.attachInactiveDevice([](DW1000Device *device) {
    if (_onDevice)
    {
      _onDevice(device->getShortAddress(), false);
    }
  });

  return true;
}

// The first two bytes are the short address => id
static void GetAddress(uint8_t id, char *address, size_t size)
{
  snprintf(address, size, "%02X:00:5B:D5:A9:9A:E2:9C", id);
}

bool UwbRanging::BeginAsTag(uint8_t id, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice)
{
  if (!Begin(pins, antennaDelay, onRange, onDevice))
  {
    return false;
  }

  char address[24];
  GetAddress(id, address, sizeof(address));
  DW1000Ranging.startAsTag(address, DW1000.MODE_LONGDATA_RANGE_ACCURACY, false);
  return true;
}

bool UwbRanging::BeginTag(const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice)
{
  return BeginAsTag(TagId, pins, antennaDelay, onRange, onDevice);
}

bool UwbRanging::BeginSurvey(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice)
{
  return BeginAsTag(anchorId, pins, antennaDelay, onRange, onDevice);
}

bool UwbRanging::BeginAnchor(uint8_t anchorId, const Pins &pins, uint16_t antennaDelay, RangeHandler onRange, DeviceHandler onDevice)
{
  if (!Begin(pins, antennaDelay, onRange, onDevice))
  {
    return false;
  }

  _anchorId = anchorId;

  // Called before the answer to a new tag is sent.
  // All anchors receive the message at the same time => answer one after the other
  DW1000Ranging.attachBlinkDevice([](DW1000Device *device) {
    delay((_anchorId - 1) * 12);
    if (_onDevice)
    {
      _onDevice(device->getShortAddress(), true);
    }
  });

  char address[24];
  GetAddress(anchorId, address, sizeof(address));
  DW1000Ranging.startAsAnchor(address, DW1000.MODE_LONGDATA_RANGE_ACCURACY, false);
  return true;
}

void UwbRanging::Loop()
{
  // The interrupt handler of the library uses SPI, not allowed in an ISR on ESP32 => poll.
  // The timestamps are taken by the DW1000 => no influence on the accuracy.
  if (digitalRead(_irqPin))
  {
    DW1000.handleInterrupt();
  }

  DW1000Ranging.loop();
}
