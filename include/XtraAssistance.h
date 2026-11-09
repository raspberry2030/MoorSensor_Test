#pragma once

#include <Arduino.h>

struct WifiAccessPoint {
	const char* ssid;
	const char* password;
};

using XtraModemQuery = String (*)(const char*, uint32_t);

void initXtraCache();
bool refreshXtraCache();
bool importXtraToModem(HardwareSerial& modem, XtraModemQuery query, bool trustedClock);
bool connectWifiProfiles(const WifiAccessPoint* profiles, size_t profileCount, uint32_t timeoutMs);
void startXtraUpdater(const WifiAccessPoint* profiles, size_t profileCount,
					  const char* timezone, uint32_t connectTimeoutMs);
bool consumeXtraNtpSync();