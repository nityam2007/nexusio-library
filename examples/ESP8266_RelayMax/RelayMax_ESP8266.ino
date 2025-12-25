/**
 * ╔══════════════════════════════════════════════════════════════╗
 * ║           ESP8266 - Max-Safe Relay-Only Example             ║
 * ╚══════════════════════════════════════════════════════════════╝
 * 
 * What: Drive 6 relays on ESP8266 using only safe GPIOs.
 * Why: Avoid boot-strap and Serial/flash pins for rock-solid behavior.
 * How: Active-LOW relay modules by default (set activeHigh=true if needed).
 * 
 * Wiring (NodeMCU labels → GPIO → Relay):
 * - D1 → GPIO5  → Relay 1  (safe)
 * - D2 → GPIO4  → Relay 2  (safe)
 * - D5 → GPIO14 → Relay 3  (safe)
 * - D6 → GPIO12 → Relay 4  (safe)
 * - D7 → GPIO13 → Relay 5  (safe)
 * - D0 → GPIO16 → Relay 6  (safe as OUTPUT; no internal pull-up)
 * 
 * Notes:
 * - Avoid as relay pins: D3(GPIO0), D4(GPIO2), D8(GPIO15) to prevent boot issues.
 * - Avoid SD0..SD3 (flash) and RX/TX to keep Serial working.
 * - Most 1/2/4/8-channel relay boards are active-LOW: IN=LOW → relay ON.
 *   This sketch sets activeHigh=false to match that behavior.
 */

// Silence library debug
#define NEXUS_DEBUG 0
#include <Arduino.h>
#include <NexusIO.h>
// Add direct-to-device TCP control (same protocol as LeafRelayButtonGateway_v4)
#include "NexusDeviceServer.h"

#ifndef ESP8266
  #error "This example is intended for ESP8266 only."
#endif

// Network configuration (edit as needed)
const char* WIFI_SSID = "Nityam";
const char* WIFI_PASSWORD = "Safe@123";
const char* FABRIC_KEY = "my-secure-network-key-12345";

const char* NODE_NAME = "esp8266-relays-max";

struct RelayConfig {
  uint8_t endpoint;   // 1..N
  int gpio;           // GPIO number
  bool activeHigh;    // false for typical active-LOW relay boards
  const char* label;  // Friendly name
  bool initialState;  // false = OFF at boot
};

// 6 relays on safe pins
RelayConfig relays[] = {
  {1, 5,  false, "Relay 1 (D1)", false},  // D1 GPIO5 active-low
  {2, 4,  false, "Relay 2 (D2)", false},  // D2 GPIO4 active-low
  {3, 14, false, "Relay 3 (D5)", false},  // D5 GPIO14 active-low
  {4, 12, false, "Relay 4 (D6)", false},  // D6 GPIO12 active-low
  {5, 13, false, "Relay 5 (D7)", false},  // D7 GPIO13 active-low
  {6, 16, false, "Relay 6 (D0)", false}   // D0 GPIO16 active-low
};

const int RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);
bool relayStates[6] = {false,false,false,false,false,false};

// Reporting/heartbeat controls (managed via TCP server commands)
bool g_reportingEnabled = false; // default OFF to avoid broadcast chatter

// Tiny device TCP server (port 8088)
NexusDeviceServer deviceServer(8088);

// Forward declarations for helpers
void reportAllStates();
void setupMessageHandlers();
void handleSerialCommands();
void printHelp();
void printMap();
void printRelaysState();
void printNetworkStatus();

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  Serial.println();
  Serial.println(F("ESP8266 Max-Safe Relays"));

  initializeRelays();

  Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF);
  Nexus.setNodeName(NODE_NAME);

  for (int i=0;i<RELAY_COUNT;i++) {
    Nexus.addEndpoint(relays[i].endpoint, CL_ONOFF, relays[i].gpio);
  }

  setupMessageHandlers();

  // Start direct TCP server and bind handlers (SET/TOGGLE/GET)
  deviceServer.begin(&g_reportingEnabled, 30);
  deviceServer.setHandlers(
    // SET handler
    [](uint8_t ep, int val)->bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      setRelay(idx, val != 0);
      if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", val?1:0);
      return true;
    },
    // TOGGLE handler
    [](uint8_t ep)->bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      toggleRelay(idx);
      if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", relayStates[idx]?1:0);
      return true;
    },
    // GET handler
    [](uint8_t ep, int& outVal)->bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      outVal = relayStates[idx] ? 1 : 0;
      if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", outVal);
      return true;
    }
  );

  delay(800);
  Nexus.announce();
  reportAllStates();

  // Boot info
  printNetworkStatus();
  printMap();
}

void loop() {
  Nexus.loop();
  deviceServer.loop();
  handleSerialCommands();
}

void initializeRelays() {
  for (int i=0;i<RELAY_COUNT;i++) {
    pinMode(relays[i].gpio, OUTPUT);
    setRelay(i, relays[i].initialState);
  }
}

void setRelay(int index, bool on) {
  if (index < 0 || index >= RELAY_COUNT) return;
  relayStates[index] = on;
  digitalWrite(relays[index].gpio, relays[index].activeHigh ? on : !on);
  Nexus.setEndpointValue(relays[index].endpoint, CL_ONOFF, "on", on ? 1 : 0);
}

void toggleRelay(int index) {
  setRelay(index, !relayStates[index]);
}

int findRelayByEndpoint(uint8_t ep) {
  for (int i=0;i<RELAY_COUNT;i++) if (relays[i].endpoint == ep) return i;
  return -1;
}

void reportAllStates() {
  for (int i=0;i<RELAY_COUNT;i++) {
    if (g_reportingEnabled)
      Nexus.sendReport(relays[i].endpoint, CL_ONOFF, "on", relayStates[i] ? 1 : 0);
  }
}

void setupMessageHandlers() {
  Nexus.onSet([](const NexusMessage& msg){
    if (msg.path.nodeId != Nexus.getNodeId()) return;
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx < 0) return;
    bool newState = (msg._intValue != 0);
    setRelay(idx, newState);
    if (g_reportingEnabled)
      Nexus.sendReport(msg.path.endpoint.id, CL_ONOFF, "on", newState ? 1 : 0);
  });

  Nexus.onToggle([](const NexusMessage& msg){
    if (msg.path.nodeId != Nexus.getNodeId()) return;
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx < 0) return;
    toggleRelay(idx);
    if (g_reportingEnabled)
      Nexus.sendReport(msg.path.endpoint.id, CL_ONOFF, "on", relayStates[idx] ? 1 : 0);
  });

  Nexus.onGet([](const NexusMessage& msg){
    if (msg.path.nodeId != Nexus.getNodeId()) return;
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx < 0) return;
    if (g_reportingEnabled)
      Nexus.sendReport(msg.path.endpoint.id, CL_ONOFF, "on", relayStates[idx] ? 1 : 0);
  });
}

// ======== Serial debug/CLI (optional) ========
void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  String orig = cmd; cmd.toUpperCase();

  if (cmd == "HELP") {
    printHelp();
  } else if (cmd == "STATUS") {
    printNetworkStatus();
  } else if (cmd == "MAP") {
    printMap();
  } else if (cmd == "RELAYS") {
    printRelaysState();
  } else if (cmd == "PING") {
    Serial.println("PONG");
  } else if (cmd.startsWith("REPORTING ")) {
    String v = cmd.substring(10); v.trim();
    bool on = (v == "ON" || v == "1" || v == "TRUE");
    g_reportingEnabled = on;
    Serial.printf("REPORTING -> %s\n", on?"ON":"OFF");
  } else if (cmd.startsWith("HEARTBEAT ")) {
    uint32_t sec = (uint32_t) cmd.substring(10).toInt();
    deviceServer.setHeartbeatSeconds(sec);
    Serial.printf("HEARTBEAT -> %lus\n", (unsigned long)sec);
  } else if (cmd.startsWith("NAME ")) {
    int s1 = orig.indexOf(' ');
    String name = (s1>0) ? orig.substring(s1+1) : "";
    name.trim();
    if (name.length()) {
      Nexus.setNodeName(name);
      Serial.printf("NAME -> %s\n", Nexus.getNodeName().c_str());
      Nexus.announce();
    } else {
      Serial.println("usage: NAME <newName>");
    }
  } else if (cmd == "ON") {
    for (int i=0;i<RELAY_COUNT;i++) setRelay(i, true);
    reportAllStates();
  } else if (cmd == "OFF") {
    for (int i=0;i<RELAY_COUNT;i++) setRelay(i, false);
    reportAllStates();
  } else if (cmd.startsWith("ON ")) {
    int ep = cmd.substring(3).toInt(); int idx = findRelayByEndpoint(ep);
    if (idx>=0) { setRelay(idx,true); if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", 1); }
  } else if (cmd.startsWith("OFF ")) {
    int ep = cmd.substring(4).toInt(); int idx = findRelayByEndpoint(ep);
    if (idx>=0) { setRelay(idx,false); if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", 0); }
  } else if (cmd.startsWith("SET ")) {
    int s1 = cmd.indexOf(' '); int s2 = cmd.indexOf(' ', s1+1);
    if (s1>0 && s2>0) {
      int ep = cmd.substring(s1+1, s2).toInt(); String v = cmd.substring(s2+1); v.trim();
      int idx = findRelayByEndpoint(ep);
      if (idx>=0) {
        bool on = (v=="1"||v=="ON"||v=="TRUE");
        setRelay(idx,on);
        if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", on?1:0);
      }
    }
  } else if (cmd.startsWith("TOGGLE ")) {
    int ep = cmd.substring(7).toInt(); int idx = findRelayByEndpoint(ep);
    if (idx>=0) { toggleRelay(idx); if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", relayStates[idx]?1:0); }
  } else if (cmd.startsWith("GET ")) {
    int ep = cmd.substring(4).toInt(); int idx = findRelayByEndpoint(ep);
    if (idx>=0) {
      Serial.printf("EP%d = %s\n", ep, relayStates[idx]?"ON":"OFF");
      if (g_reportingEnabled) Nexus.sendReport(ep, CL_ONOFF, "on", relayStates[idx]?1:0);
    }
  } else {
    Serial.println("HELP for list of commands");
  }
}

void printHelp() {
  Serial.println("Commands:");
  Serial.println("  HELP                 - Show this help");
  Serial.println("  STATUS               - Network/IP info");
  Serial.println("  MAP                  - Relay mapping");
  Serial.println("  RELAYS               - List relay states");
  Serial.println("  REPORTING <ON|OFF>   - Enable/disable state reports");
  Serial.println("  HEARTBEAT <sec>      - Set announce heartbeat (0=off)");
  Serial.println("  NAME <str>           - Set node name (announces)");
  Serial.println("  PING                 - Prints PONG");
  Serial.println("  ON|OFF               - All relays on/off");
  Serial.println("  ON <ep> / OFF <ep>   - Control single endpoint");
  Serial.println("  SET <ep> <1|0>       - Control single endpoint");
  Serial.println("  TOGGLE <ep>          - Toggle endpoint");
  Serial.println("  GET <ep>             - Print endpoint state");
}

void printMap() {
  Serial.println("Mapping:");
  for (int i=0;i<RELAY_COUNT;i++) {
    Serial.printf("  Relay EP%d -> GPIO %d : %s\n", relays[i].endpoint, relays[i].gpio, relays[i].label);
  }
}

void printRelaysState() {
  Serial.println("Relays:");
  for (int i=0;i<RELAY_COUNT;i++) {
    Serial.printf("  EP%d: %s\n", relays[i].endpoint, relayStates[i]?"ON":"OFF");
  }
}

void printNetworkStatus() {
  Serial.printf("IP: %s\n", Nexus.getTransport().getLocalIP().c_str());
  Serial.printf("ID: %s\n", Nexus.getNodeId().toString().c_str());
  Serial.printf("Name: %s\n", Nexus.getNodeName().c_str());
  uint8_t active=0,total=0,routes=0;
  Nexus.getMesh().getStats(active,total,routes);
  Serial.printf("Peers: %u active / %u total, routes: %u\n", active, total, routes);
  Serial.printf("Reporting: %s, Heartbeat: %lus\n", g_reportingEnabled?"ON":"OFF", (unsigned long)deviceServer.getHeartbeatSeconds());
}
