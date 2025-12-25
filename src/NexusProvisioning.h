/**
 * NexusProvisioning.h - AP + TCP provisioning helper for ESP8266/ESP32
 *
 * Provides a small helper to:
 *  - Start an AP window at boot (AP+STA supported)
 *  - Accept TCP commands (via NexusDeviceServer custom handler)
 *  - Persist Wi-Fi SSID/password and Fabric Key using NexusStorage
 *  - Join STA and stop AP on success
 */

#ifndef NEXUS_PROVISIONING_H
#define NEXUS_PROVISIONING_H

#include <Arduino.h>
#include "NexusConfig.h"   // ensure NEXUS_* platform macros and WiFi headers are available
#include "NexusStorage.h"

struct ProvisionConfig {
  String ssid;
  String pass;
  String fabricKey;
  String name;
  uint32_t apTimeoutSec = 300;   // default 5 minutes
};

class NexusProvisioning {
public:
  NexusProvisioning();

  bool begin(uint32_t apTimeoutSec = 300, const String& apSsid = String(), const String& apPass = String());
  void loop();

  // Load/save to storage
  bool load();
  bool save();
  bool clear();

  // AP/STA controls
  bool startAP(const String& ssid, const String& pass);
  void stopAP();
  bool joinSTA(const String& ssid, const String& pass, uint32_t timeoutMs = 15000);

  // Status inquiry
  bool isAPEnabled() const;
  bool isSTAConnected() const;
  String apIP() const;
  String staIP() const;

  // Command handler for NexusDeviceServer custom hook
  bool handleCommand(const String& line, String& outJson);

  ProvisionConfig cfg;

private:
  NexusStorage _storage;
  uint32_t _apStartMs = 0;
  bool _apOn = false;
  String _apSSID, _apPASS;

  bool writeConfigFile();
  bool readConfigFile();
  String defaultApSsid();
};

#endif // NEXUS_PROVISIONING_H
