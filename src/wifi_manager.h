#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>

void startWiFiDuringSplash();
void initWiFi();
void handleWiFi();
bool isWiFiConnected();
// Applies the timezone and the time source (NTP or Home Assistant).
void configureClock();
// The name mDNS answers to; a clash on the network changes it (touchdeck-2).
String mdnsHostname();
// Announces netSettings.hostname after a change, without a restart.
void mdnsRestart();
bool isAPMode();
String getAPSSID();
// "TouchDeck-XXXX" from the MAC: the setup AP and the Improv device name.
String deviceMacName();
uint32_t wifiDisconnectCount();
uint8_t  wifiLastDisconnectReason();

#endif // WIFI_MANAGER_H
