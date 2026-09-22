/* WiFi.h de mentira (firmas de arduino-esp32 2.0.17 libraries/WiFi). */
#pragma once
#include <Arduino.h>
typedef enum { WIFI_OFF = 0, WIFI_STA, WIFI_AP, WIFI_AP_STA } wifi_mode_t;
#define WIFI_MODE_AP WIFI_AP
class WiFiClass {
 public:
  bool      mode(wifi_mode_t m);
  bool      softAP(const char *ssid, const char *passphrase = NULL, int channel = 1,
                   int ssid_hidden = 0, int max_connection = 4, bool ftm_responder = false);
  bool      softAPConfig(IPAddress local_ip, IPAddress gateway, IPAddress subnet);
  uint8_t   softAPgetStationNum();
  IPAddress softAPIP();
};
extern WiFiClass WiFi;
