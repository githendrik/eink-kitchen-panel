#include "net.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_wifi.h>

namespace {
constexpr int kMaxBody = 16 * 1024;
constexpr uint32_t kFastTimeoutMs = 3000;

// Last good connection, reused on the next wake to skip the scan and DHCP.
// credHash ties it to the stored credentials so a new network in the portal invalidates it.
struct FastConnect {
  uint32_t credHash;
  uint8_t bssid[6];
  int32_t channel;
  uint32_t ip, gateway, subnet, dns;
};
RTC_DATA_ATTR FastConnect rtcFast = {};

struct Creds {
  char ssid[33];
  char pass[65];
};

bool readCreds(Creds& c) {
  wifi_config_t conf = {};
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) != ESP_OK || conf.sta.ssid[0] == 0) return false;
  memset(&c, 0, sizeof(c));
  memcpy(c.ssid, conf.sta.ssid, sizeof(conf.sta.ssid));
  memcpy(c.pass, conf.sta.password, sizeof(conf.sta.password));
  return true;
}

uint32_t hashCreds(const Creds& c) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (const char* p : {c.ssid, c.pass}) {
    for (; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
    h = (h ^ 0xff) * 16777619u;
  }
  return h ? h : 1;  // 0 means "no cache"
}

bool waitConnected(uint32_t timeoutMs) {
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start >= timeoutMs) return false;
    delay(20);
  }
  return true;
}
}  // namespace

bool hasWifiCreds(bool keepRadioOn) {
  // WiFi.SSID() only reports the currently connected AP; read the stored station config instead.
  WiFi.mode(WIFI_STA);
  Creds c;
  bool has = readCreds(c);
  if (!keepRadioOn) WiFi.mode(WIFI_OFF);
  return has;
}

bool wifiConnect(uint32_t timeoutMs) {
  WiFi.mode(WIFI_STA);
  Creds c;
  if (!readCreds(c)) return false;
  uint32_t hash = hashCreds(c);
  uint32_t start = millis();
  // Credentials stay as WiFiManager saved them; the BSSID/channel pin must not end up in flash.
  WiFi.persistent(false);

  bool ok = false;
  if (rtcFast.credHash == hash) {
    WiFi.config(IPAddress(rtcFast.ip), IPAddress(rtcFast.gateway), IPAddress(rtcFast.subnet),
                IPAddress(rtcFast.dns));
    WiFi.begin(c.ssid, c.pass, rtcFast.channel, rtcFast.bssid);
    ok = waitConnected(kFastTimeoutMs);
    if (!ok) {
      Serial.println("WiFi fast connect failed, falling back to scan + DHCP");
      wifiForgetFast();
      WiFi.disconnect();
    }
  }
  if (!ok) {
    WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE);  // back to DHCP
    WiFi.begin(c.ssid, c.pass);
    uint32_t used = millis() - start;
    ok = waitConnected(timeoutMs > used ? timeoutMs - used : 0);
    if (ok) {
      rtcFast.ip = WiFi.localIP();
      rtcFast.gateway = WiFi.gatewayIP();
      rtcFast.subnet = WiFi.subnetMask();
      rtcFast.dns = WiFi.dnsIP();
    }
  }
  WiFi.persistent(true);
  if (!ok) {
    Serial.println("WiFi timeout");
    return false;
  }
  memcpy(rtcFast.bssid, WiFi.BSSID(), sizeof(rtcFast.bssid));
  rtcFast.channel = WiFi.channel();
  rtcFast.credHash = hash;
  Serial.printf("WiFi up in %u ms\n", (unsigned)(millis() - start));
  return true;
}

void wifiForgetFast() { rtcFast.credHash = 0; }

void wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

bool fetchKitchen(const Settings& s, int shift, String& body, int& httpStatus) {
  String url = s.backendUrl;
  while (url.endsWith("/")) url.remove(url.length() - 1);
  url += "/kitchen?shift=" + String(shift);

  HTTPClient http;
  http.setTimeout(8000);
  WiFiClientSecure tls;
  WiFiClient plain;
  bool ok;
  if (url.startsWith("https://")) {
    tls.setInsecure();
    ok = http.begin(tls, url);
  } else {
    ok = http.begin(plain, url);
  }
  if (!ok) {
    httpStatus = -1;
    return false;
  }
  http.addHeader("Authorization", "Bearer " + s.token);
  httpStatus = http.GET();
  if (httpStatus != 200 || http.getSize() > kMaxBody) {
    http.end();
    return false;
  }
  body = http.getString();
  http.end();
  return body.length() > 0 && body.length() <= kMaxBody;
}
