/**
 * NexusDeviceServer.h - Tiny TCP line server for direct-to-device control
 *
 * Provides a minimal TCP interface (port 8088 by default) so a device can
 * be controlled directly by a mobile app without a separate gateway.
 *
 * Commands supported:
 *  - PING, STATUS, NODES (self)
 *  - SET <ep> <val> | SET <nodeId|name> <ep> <val> (only if node matches self)
 *  - TOGGLE <ep>     | TOGGLE <nodeId|name> <ep>
 *  - GET <ep>        | GET <nodeId|name> <ep>
 *  - REPORTING <ON|OFF>   (toggle device state reporting)
 *  - HEARTBEAT <sec>      (0 disables; default 30)
 */

#ifndef NEXUS_DEVICE_SERVER_H
#define NEXUS_DEVICE_SERVER_H

#include <Arduino.h>

class WiFiServer;
class WiFiClient;

class NexusDeviceServer {
public:
  typedef bool (*SetHandler)(uint8_t ep, int val);
  typedef bool (*ToggleHandler)(uint8_t ep);
  typedef bool (*GetHandler)(uint8_t ep, int& outVal);
  // Custom, full-line command handler. Should set jsonOut and return true if handled.
  typedef bool (*CustomHandler)(const String& line, String& jsonOut);

  explicit NexusDeviceServer(uint16_t port = 8088);

  // reportingPtr: pointer to a boolean that your sketch uses to decide whether
  // to call Nexus.sendReport on state changes. The server updates it on
  // REPORTING <ON|OFF> commands. May be nullptr if you don't need this.
  bool begin(bool* reportingPtr = nullptr, uint32_t heartbeatSeconds = 30);
  void loop();

  void setHandlers(SetHandler onSet, ToggleHandler onToggle, GetHandler onGet);
  void setCustomHandler(CustomHandler onCustom);

  bool isReportingEnabled() const;
  uint32_t getHeartbeatSeconds() const;
  void setHeartbeatSeconds(uint32_t sec);

private:
  WiFiServer* _server;
  uint16_t _port;
  bool* _reportingPtr;
  bool _reportingShadow;
  uint32_t _hbMs;
  uint32_t _lastHb;

  SetHandler _onSet;
  ToggleHandler _onToggle;
  GetHandler _onGet;
  CustomHandler _onCustom;

  void handleClient();
  void respondLine(WiFiClient& client, const String& json);
  bool parseOnOff(const String& s, int& out);
  bool isSelfNode(const String& node);
};

#endif // NEXUS_DEVICE_SERVER_H
