#pragma once
#include <Arduino.h>

#include "settings.h"

// keepRadioOn: leave the station started for a following wifiConnect (saves a second radio start).
bool hasWifiCreds(bool keepRadioOn = false);
// Reuses the last BSSID/channel/IP from RTC memory; falls back to scan + DHCP once if that fails.
bool wifiConnect(uint32_t timeoutMs);
// Drop the cached BSSID/IP so the next connect scans and uses DHCP again.
void wifiForgetFast();
void wifiOff();
bool fetchKitchen(const Settings& s, int shift, String& body, int& httpStatus);
