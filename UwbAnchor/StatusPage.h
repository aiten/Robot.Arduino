#pragma once

//////////////////////////////////////////

#include "Anchor.h"
#include "AnchorPosition.h"
#include "Calibration.h"
#include "Config.h"

#include <ArduinoJson.h>
#include <WiFiSetupHal.h>

//////////////////////////////////////////
// Web page with the current data of the anchor
//
// - /status:     page, reads the data every second
// - /api/status: data (JSON)
// - /api/survey: (POST) measure the position again
// - /api/calibrate: (POST) (only anchor 1) calibrate the antenna delay, d1..d4: distances 1-2, 1-3, 2-3, 1-4 in m, see Calibration.h

static const char STATUS_PAGE[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>UWB Anchor</title>
<style>
body { font-family: sans-serif; margin: 1em; max-width: 40em; }
table { border-collapse: collapse; width: 100%; margin-bottom: 1em; }
th, td { border-bottom: 1px solid #ccc; padding: .3em .5em; text-align: left; }
#msg { color: #b00; min-height: 1.3em; }
</style></head><body>
<h1 id="title">UWB Anchor</h1>
<p id="msg"></p>
<table id="main"></table>
<h2>Anchors</h2>
<table id="anchors"></table>
<h2>Cars</h2>
<table id="cars"></table>
<h2>Calibration of the antenna delay</h2>
<p id="calHelp"></p>
<form id="calForm"></form>
<p id="calState"></p>
<p><button id="survey">Measure position again</button> <a href="/">Configuration</a></p>
<script>
const $ = id => document.getElementById(id);
const m = v => v === undefined ? '-' : v.toFixed(2) + ' m';
function fill(id, rows) {
  $(id).replaceChildren(...rows.map((row, i) => {
    const tr = document.createElement('tr');
    row.forEach((text, col) => {
      const cell = document.createElement((id === 'main' ? col : i) === 0 ? 'th' : 'td');
      cell.textContent = text;
      tr.append(cell);
    });
    return tr;
  }));
}
let calId;
function buildCalibration(id) {
  if (calId === id) return;
  calId = id;
  const pairs = id === 1 ? ['1 - 2', '1 - 3', '2 - 3', '1 - 4'] : [];
  $('calHelp').textContent = id === 1 ? 'Measure the distances between the antennas of the anchors with a tape. ' +
    'Without anchor 4: leave 1 - 4 empty. Only anchor 4 (1 to 3 are already calibrated): enter only 1 - 4.' :
    'Use the status page of anchor 1 to calibrate all anchors.';
  $('calForm').replaceChildren(...pairs.map((pair, i) => {
    const label = document.createElement('label');
    const input = document.createElement('input');
    Object.assign(input, { type: 'number', name: 'd' + (i + 1), min: 0.3, max: 100, step: 0.001 });
    label.append('Anchor ' + pair + ' (m): ', input);
    const p = document.createElement('p');
    p.append(label);
    return p;
  }));
  if (pairs.length) {
    const button = document.createElement('button');
    button.id = 'calButton';
    button.textContent = 'Calibrate';
    $('calForm').append(button);
  }
}
$('calForm').onsubmit = async e => {
  e.preventDefault();
  if (confirm('Calibrate? The cars get no position for up to some minutes.')) {
    try {
      const response = await fetch('/api/calibrate', { method: 'POST', body: new URLSearchParams(new FormData(e.target)) });
      if (!response.ok) alert(await response.text());
    } catch (e) {
      alert('No connection to the anchor');
    }
  }
};
async function update() {
  try {
    const response = await fetch('/api/status', { signal: AbortSignal.timeout(3000) });
    const d = await response.json();
    $('title').textContent = d.deviceName;
    $('msg').textContent = d.info || '';
    buildCalibration(d.anchorId);
    $('calState').textContent = d.calibration;
    if ($('calButton')) $('calButton').disabled = d.calibrating;
    $('survey').disabled = d.calibrating;
    fill('main', [
      ['Anchor-Id', d.anchorId],
      ['UWB', d.uwb],
      ['Position', d.x === undefined ? 'unknown' : 'x=' + m(d.x) + ', y=' + m(d.y)],
      ['Antenna-Delay', d.antennaDelay],
      ['WiFi', d.wifi ? d.ip + ' (' + d.rssi + ' dBm)' : 'not connected'],
      ['MQTT', d.mqtt ? 'connected' : 'not connected'],
      ['Uptime', d.upTime + ' s']]);
    fill('anchors', [['Id', 'x', 'y', 'Measured distance'],
      ...d.anchors.map(a => [a.id, m(a.x), m(a.y), m(a.distance)])]);
    fill('cars', [['Car', 'Distance', 'Power', 'Age'],
      ...d.cars.map(c => [c.carNr, m(c.distance), c.power.toFixed(1) + ' dBm', (c.age / 1000).toFixed(1) + ' s'])]);
  } catch (e) {
    $('msg').textContent = 'No connection to the anchor';
  }
  setTimeout(update, 1000);
}
$('survey').onclick = async () => {
  if (confirm('Measure the position again? The cars get no position for some seconds.')) {
    try {
      const response = await fetch('/api/survey', { method: 'POST' });
      if (!response.ok) alert(await response.text());
    } catch (e) {
      alert('No connection to the anchor');
    }
  }
};
update();
</script></body></html>)html";

//////////////////////////////////////////

class StatusPage
{
private:
  SetupWebServer &_server;
  PicoMQTT::Client &_client;
  Anchor &_anchor;
  AnchorPosition &_position;
  Calibration &_calibration;

public:
  StatusPage(SetupWebServer &server, PicoMQTT::Client &client, Anchor &anchor, AnchorPosition &position, Calibration &calibration)
      : _server(server), _client(client), _anchor(anchor), _position(position), _calibration(calibration)
  {
  }

  // call before SetupWiFi::Setup(): the page is also available in AP mode
  void Setup()
  {
    _server.on("/status", HTTP_GET, [this]() { _server.send_P(200, "text/html", STATUS_PAGE); });
    _server.on("/api/status", HTTP_GET, [this]() { SendStatus(); });
    _server.on("/api/survey", HTTP_POST, [this]() {
      if (WiFi.status() != WL_CONNECTED) // the position is calculated in loop(), not in AP mode
      {
        _server.send(409, "text/plain", "Not possible: no WiFi");
      }
      else if (!_calibration.IsActive() && _position.Restart())
      {
        _server.send(200, "text/plain", "ok");
      }
      else
      {
        _server.send(409, "text/plain", "Not possible: DWM1000 not ready or already measuring");
      }
    });
    _server.on("/api/calibrate", HTTP_POST, [this]() { StartCalibration(); });
  }

private:
  void StartCalibration()
  {
    if (AnchorId != 1)
    {
      _server.send(409, "text/plain", "Use the status page of anchor 1");
    }
    else if (WiFi.status() != WL_CONNECTED || !_client.connected())
    {
      _server.send(409, "text/plain", "Not possible: no MQTT connection");
    }
    else if (_calibration.IsActive())
    {
      _server.send(409, "text/plain", "Calibration is already active");
    }
    else
    {
      const float distances[4] = {_server.arg("d1").toFloat(), _server.arg("d2").toFloat(), _server.arg("d3").toFloat(), _server.arg("d4").toFloat()};
      bool isStarted = _calibration.Start(distances);
      _server.send(isStarted ? 200 : 400, "text/plain", isStarted ? String("ok") : _calibration.GetText());
    }
  }

  void SendStatus()
  {
    JsonDocument doc;

    doc["deviceName"] = DeviceName;
    doc["anchorId"] = AnchorId;
    doc["antennaDelay"] = AntennaDelay;
    doc["upTime"] = millis() / 1000;
    doc["uwb"] = _anchor.GetStateName();
    doc["info"] = _position.GetInfo();
    doc["calibration"] = _calibration.GetText();
    doc["calibrating"] = _calibration.IsActive();

    bool isWiFi = WiFi.status() == WL_CONNECTED;
    doc["wifi"] = isWiFi;
    if (isWiFi)
    {
      doc["ip"] = WiFi.localIP().toString();
      doc["rssi"] = WiFi.RSSI();
    }
    doc["mqtt"] = isWiFi && _client.connected();

    float x, y;
    if (_position.GetPosition(x, y))
    {
      doc["x"] = x;
      doc["y"] = y;
    }

    // anchors with a lower id: used to calculate the own position
    auto anchors = doc["anchors"].to<JsonArray>();
    for (uint8_t id = 1; id < AnchorId; id++)
    {
      auto anchor = anchors.add<JsonObject>();
      anchor["id"] = id;
      if (_position.GetReference(id, x, y))
      {
        anchor["x"] = x;
        anchor["y"] = y;
      }
      float distance = _anchor.GetDistance(id);
      if (distance > 0.0f)
      {
        anchor["distance"] = distance;
      }
    }

    auto cars = doc["cars"].to<JsonArray>();
    for (uint8_t carNr = 1; carNr <= UwbRanging::MaxCars; carNr++)
    {
      float distance, power;
      uint32_t age;
      if (_anchor.GetCar(carNr, distance, power, age))
      {
        auto car = cars.add<JsonObject>();
        car["carNr"] = carNr;
        car["distance"] = distance;
        car["power"] = power;
        car["age"] = age; // ms
      }
    }

    String output;
    serializeJson(doc, output);
    _server.sendHeader("Cache-Control", "no-store");
    _server.send(200, "application/json", output);
  }
};
