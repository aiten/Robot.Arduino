#pragma once

////////////////////////////////////////////////////////

#include "WiFiSetupHal.h"
#include "EepromConfig.h"

////////////////////////////////////////////////////////

class SetupWiFi
{
private:
	const char *_nameSID;

	EepromConfig &_config;
	SetupWebServer &_server;

	uint _foundWLans = 0;
	uint8_t _statusPin = 0;

protected:
	EepromConfig &GetConfig() const { return _config; }
	SetupWebServer &GetServer() const { return _server; }

public:
	SetupWiFi(const char *nameSID, EepromConfig &config, SetupWebServer &server, uint8_t statusPin = 0xff) : 
		_nameSID(nameSID),
		_config(config),
		_server(server),
		_statusPin(statusPin)
	{
	}

public:
	void Setup();

protected:
	virtual void OnMainPage();
	virtual String ConfigureAddValues();

	virtual void OnConfig();
	virtual bool StoreValues(String *config);
	virtual void OnScan();

private:
	bool TestWifi();
	void SetupAP();
	void LaunchWebServer();
	void ConfigureWebServer();

	void PrintNetworks();
	uint ScanNetworks();

	String GetHtmlNetworks();

	bool HasStatusPin() const { return _statusPin != 0xff; }
};
