/**
 * NexusProvisioning.cpp - AP + TCP provisioning helper for ESP8266/ESP32
 */

#include "NexusProvisioning.h"

NexusProvisioning::NexusProvisioning() {}

bool NexusProvisioning::begin(uint32_t apTimeoutSec, const String& apSsid, const String& apPass) {
  _storage.begin();
  load();
  cfg.apTimeoutSec = apTimeoutSec ? apTimeoutSec : cfg.apTimeoutSec;

  // Compute default AP SSID if not provided
  _apSSID = apSsid.length() ? apSsid : defaultApSsid();
  _apPASS = apPass; // can be empty

  // Start AP window and allow STA parallel (ESP platforms only)
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    WiFi.mode(WIFI_AP_STA);
  #endif
  startAP(_apSSID, _apPASS);
  _apStartMs = millis();

  return true;
}

void NexusProvisioning::loop() {
  if (_apOn && cfg.apTimeoutSec > 0) {
    if (millis() - _apStartMs >= cfg.apTimeoutSec * 1000UL) {
      // Time window expired; if STA connected, stop AP; else keep AP
      if (isSTAConnected()) {
        stopAP();
      } else {
        // Leave AP running to allow configuration if STA not connected
      }
      // Do not reset _apStartMs; single-shot timeout behavior
    }
  }
}

bool NexusProvisioning::load() { return readConfigFile(); }
bool NexusProvisioning::save() { return writeConfigFile(); }

bool NexusProvisioning::clear() {
  JsonDocument doc;
  doc["wifi"]["ssid"] = "";
  doc["wifi"]["pass"] = "";
  doc["fabricKey"] = "";
  doc["name"] = "";
  doc["apTimeout"] = cfg.apTimeoutSec;
  return _storage.writeJSON(NEXUS_CONFIG_FILE, doc);
}

bool NexusProvisioning::startAP(const String& ssid, const String& pass) {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    bool ok = WiFi.softAP(ssid.c_str(), pass.length()?pass.c_str():nullptr);
    if (ok) {
      _apOn = true; _apStartMs = millis(); _apSSID = ssid; _apPASS = pass;
      Serial_printf("AP ON: %s IP: %s\n", ssid.c_str(), WiFi.softAPIP().toString().c_str());
    }
    return ok;
  #else
    (void)ssid; (void)pass; return false;
  #endif
}

void NexusProvisioning::stopAP() {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    WiFi.softAPdisconnect(true);
    _apOn = false;
    Serial.println("AP OFF");
  #endif
}

bool NexusProvisioning::joinSTA(const String& ssid, const String& pass, uint32_t timeoutMs) {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(ssid.c_str(), pass.c_str());
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
      delay(100);
    }
    bool ok = (WiFi.status() == WL_CONNECTED);
    if (ok) {
      Serial_printf("STA connected: %s\n", WiFi.localIP().toString().c_str());
    }
    return ok;
  #else
    (void)ssid; (void)pass; (void)timeoutMs; return false;
  #endif
}

bool NexusProvisioning::isAPEnabled() const { return _apOn; }

bool NexusProvisioning::isSTAConnected() const {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    return WiFi.status() == WL_CONNECTED;
  #else
    return false;
  #endif
}

String NexusProvisioning::apIP() const {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    return WiFi.softAPIP().toString();
  #else
    return String();
  #endif
}

String NexusProvisioning::staIP() const {
  #if defined(NEXUS_ESP8266) || defined(NEXUS_ESP32)
    return WiFi.localIP().toString();
  #else
    return String();
  #endif
}

bool NexusProvisioning::writeConfigFile() {
  JsonDocument doc;
  doc["wifi"]["ssid"] = cfg.ssid;
  doc["wifi"]["pass"] = cfg.pass; // stored as-is; app should not echo back
  doc["fabricKey"] = cfg.fabricKey;
  doc["name"] = cfg.name;
  doc["apTimeout"] = cfg.apTimeoutSec;
  return _storage.writeJSON(NEXUS_CONFIG_FILE, doc);
}

bool NexusProvisioning::readConfigFile() {
  JsonDocument doc;
  if (!_storage.readJSON(NEXUS_CONFIG_FILE, doc)) return false;
  cfg.ssid = doc["wifi"]["ssid"].as<String>();
  cfg.pass = doc["wifi"]["pass"].as<String>();
  cfg.fabricKey = doc["fabricKey"].as<String>();
  cfg.name = doc["name"].as<String>();
  uint32_t at = doc["apTimeout"].as<uint32_t>();
  if (at > 0) cfg.apTimeoutSec = at;
  return true;
}

String NexusProvisioning::defaultApSsid() {
  // Use NodeId tail if available via Nexus, else MAC tail
  String tail = "XXXX";
  #if defined(NEXUS_ESP8266)
    uint8_t mac[6]; WiFi.softAPmacAddress(mac);
    char buf[5]; snprintf(buf, sizeof(buf), "%02X%02X", mac[4], mac[5]); tail = buf;
  #elif defined(NEXUS_ESP32)
    uint8_t mac[6]; WiFi.macAddress(mac);
    char buf[5]; snprintf(buf, sizeof(buf), "%02X%02X", mac[4], mac[5]); tail = buf;
  #else
    // Non-ESP platforms: keep placeholder
  #endif
  return String("Nexus-Setup-") + tail;
}

bool NexusProvisioning::handleCommand(const String& line, String& outJson) {
  String cmd = line; cmd.trim();
  if (cmd.equalsIgnoreCase("WIFI.STATUS")) {
    String mode = isAPEnabled() ? (isSTAConnected()?"AP+STA":"AP") : (isSTAConnected()?"STA":"OFF");
    String j = String("{\"ok\":true,\"data\":{\"mode\":\"") + mode + "\"";
    if (isAPEnabled()) j += String(",\"ap\":{\"enabled\":true,\"ssid\":\"") + _apSSID + "\",\"ip\":\"" + apIP() + "\"}";
    if (isSTAConnected()) j += String(",\"sta\":{\"connected\":true,\"ssid\":\"") + cfg.ssid + "\",\"ip\":\"" + staIP() + "\"}";
    j += "}}";
    outJson = j; return true;
  }
  if (cmd.startsWith("WIFI.AP.TIMEOUT ")) {
    uint32_t val = (uint32_t) cmd.substring(16).toInt();
    cfg.apTimeoutSec = val; save();
    outJson = String("{\"ok\":true,\"data\":{\"ap\":{\"timeout\":") + val + "}}}";
    return true;
  }
  if (cmd.equalsIgnoreCase("WIFI.AP ON") || cmd.startsWith("WIFI.AP ON ")) {
    String ssid = _apSSID; String pass = _apPASS;
    if (cmd.startsWith("WIFI.AP ON ")) {
      int s1 = cmd.indexOf(' ', 9);
      if (s1 > 0) {
        int s2 = cmd.indexOf(' ', s1+1);
        if (s2 < 0) { ssid = cmd.substring(10); }
        else { ssid = cmd.substring(10, s2); pass = cmd.substring(s2+1); }
      }
    }
    startAP(ssid, pass);
    outJson = String("{\"ok\":true,\"data\":{\"ap\":{\"enabled\":true,\"ssid\":\"") + ssid + "\",\"ip\":\"" + apIP() + "\"}}}";
    return true;
  }
  if (cmd.equalsIgnoreCase("WIFI.AP OFF")) {
    stopAP(); outJson = "{\"ok\":true,\"data\":{\"ap\":{\"enabled\":false}}}"; return true;
  }
  if (cmd.startsWith("WIFI.SET ")) {
    int s1 = cmd.indexOf(' '); int s2 = cmd.indexOf(' ', s1+1);
    if (s1>0 && s2>0) {
      cfg.ssid = cmd.substring(s1+1, s2);
      cfg.pass = cmd.substring(s2+1);
      save();
      outJson = String("{\"ok\":true,\"data\":{\"wifi\":{\"ssid\":\"") + cfg.ssid + "\",\"saved\":true}}}";
    } else {
      outJson = "{\"ok\":false,\"msg\":\"usage: WIFI.SET <ssid> <pass>\"}";
    }
    return true;
  }
  if (cmd.equalsIgnoreCase("WIFI.GET")) {
    outJson = String("{\"ok\":true,\"data\":{\"wifi\":{\"ssid\":\"") + cfg.ssid + "\",\"present\":" + (cfg.ssid.length()?"true":"false") + "}}}";
    return true;
  }
  if (cmd.startsWith("FABRIC.SET ")) {
    cfg.fabricKey = cmd.substring(11); cfg.fabricKey.trim(); save(); outJson = "{\"ok\":true}"; return true;
  }
  if (cmd.startsWith("NAME ")) {
    cfg.name = line.substring(5); cfg.name.trim(); save();
    outJson = String("{\"ok\":true,\"data\":{\"name\":\"") + cfg.name + "\"}}"; return true;
  }
  if (cmd.equalsIgnoreCase("SAVE")) { save(); outJson = "{\"ok\":true,\"msg\":\"saved\"}"; return true; }
  if (cmd.equalsIgnoreCase("LOAD")) { load(); outJson = "{\"ok\":true,\"msg\":\"loaded\"}"; return true; }
  if (cmd.equalsIgnoreCase("CLEAR")) { clear(); outJson = "{\"ok\":true,\"msg\":\"cleared\"}"; return true; }
  if (cmd.equalsIgnoreCase("WIFI.JOIN")) {
    bool ok = joinSTA(cfg.ssid, cfg.pass, 20000);
    if (ok) { stopAP(); outJson = String("{\"ok\":true,\"data\":{\"sta\":{\"connected\":true,\"ssid\":\"") + cfg.ssid + "\",\"ip\":\"" + staIP() + "\"}}}"; }
    else { outJson = "{\"ok\":false,\"msg\":\"sta-connect-failed\"}"; }
    return true;
  }
  if (cmd.equalsIgnoreCase("REBOOT")) {
    outJson = "{\"ok\":true,\"msg\":\"rebooting\"}";
    #if defined(ESP8266)
      ESP.reset();
    #elif defined(ESP32)
      ESP.restart();
    #elif defined(BOARD_RTL8720DN) || defined(BOARD_RTL8722DM) || defined(ARDUINO_AMEBA)
      // Ameba RTL87xx - use software reset
      NVIC_SystemReset();
    #else
      // Generic fallback - may not work on all platforms
      while(1) { delay(100); } // Hang and wait for watchdog
    #endif
    return true;
  }
  return false;
}
