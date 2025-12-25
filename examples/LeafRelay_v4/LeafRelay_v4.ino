/**
 * LeafRelay_v4.ino - Simple Relay Controller (TCP + UDP Mesh)
 * 
 * ╔═══════════════════════════════════════════════════════════════╗
 * ║              NEXUS-IO V2 - Relay Control Node                ║
 * ╚═══════════════════════════════════════════════════════════════╝
 * 
 * Architecture:
 * - Primary: TCP server on port 8088 for mobile app control
 * - Fallback: UDP mesh between devices (if mobile can't reach directly)
 * 
 * TCP Commands (from mobile app):
 *   PING              → {"ok":true,"msg":"PONG"}
 *   STATUS            → {"ok":true,"data":{"ip":"...","id":"...","name":"..."}}
 *   RELAYS            → {"ok":true,"data":[{"ep":1,"value":0,"state":"OFF"},...]
 *   SET 1 ON          → Set relay 1 ON
 *   SET 1 OFF         → Set relay 1 OFF
 *   TOGGLE 1          → Toggle relay 1
 *   GET 1             → Get relay 1 state
 *   REPORTING ON/OFF  → Enable/disable state broadcasts
 *   HEARTBEAT <sec>   → Set heartbeat interval (0 to disable)
 * 
 * Compatible with: ESP32, ESP8266, AMB25/26
 * Version: 2.0.0
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>
#include <NexusDeviceServer.h>

// ═══════════════════════════════════════════════════════════════
// CONFIGURATION - Edit these for your setup
// ═══════════════════════════════════════════════════════════════

const char* WIFI_SSID     = "Nityam";
const char* WIFI_PASSWORD = "Safe@123";
const char* FABRIC_KEY    = "my-secure-network-key-12345";
const char* NODE_NAME     = "relay-living-room";

// Relay Configuration
struct RelayConfig {
  uint8_t endpoint;    // Endpoint ID (1, 2, 3, 4)
  int gpio;            // GPIO pin
  bool activeHigh;     // true = HIGH turns ON, false = LOW turns ON
  const char* label;   // Human label
};

// Adjust GPIO pins for your board:
// - ESP8266: D1=5, D2=4, D5=14, D6=12, D7=13
// - ESP32: Use GPIO numbers directly
// - AMB25: PA_12, PA_13, PA_14, PA_15
RelayConfig relays[] = {
  {1, 12, false, "Relay 1"},
  {2, 13, false, "Relay 2"},
  {3, 14, false, "Relay 3"},
  {4,  4, false, "Relay 4"},
};
const int RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);

// ═══════════════════════════════════════════════════════════════
// STATE
// ═══════════════════════════════════════════════════════════════

bool relayStates[4] = {false, false, false, false};
bool g_reportingEnabled = true;  // Broadcast state changes on mesh

// TCP Server
NexusDeviceServer deviceServer(8088);

// ═══════════════════════════════════════════════════════════════
// FORWARD DECLARATIONS
// ═══════════════════════════════════════════════════════════════

void initializeRelays();
int  findRelayByEndpoint(uint8_t ep);
void setRelay(int idx, bool on);
void toggleRelay(int idx);
void reportAllStates();
void setupMeshHandlers();
void handleSerialCommands();
void processSerialCommand(String cmd);
void printHelp();
void printStatus();

// ═══════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  
  Serial.println("\n\n");
  Serial.println("╔═══════════════════════════════════════════╗");
  Serial.println("║     NEXUS-IO V2 Relay Controller         ║");
  Serial.println("╚═══════════════════════════════════════════╝");
  Serial.println();
  
  // Initialize relay GPIOs
  initializeRelays();
  
  // Initialize Nexus (WiFi + UDP mesh)
  if (!Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF)) {
    Serial.println("❌ Nexus init failed!");
    return;
  }
  
  // Set human-readable name
  Nexus.setNodeName(NODE_NAME);
  
  // Register endpoints
  for (int i = 0; i < RELAY_COUNT; i++) {
    Nexus.addEndpoint(relays[i].endpoint, CL_ONOFF, relays[i].gpio);
  }
  
  // Setup mesh message handlers (for device-to-device)
  setupMeshHandlers();
  
  // Start TCP server for mobile app
  deviceServer.begin(&g_reportingEnabled, 30);
  deviceServer.setHandlers(
    // SET handler
    [](uint8_t ep, int val) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      setRelay(idx, val != 0);
      return true;
    },
    // TOGGLE handler  
    [](uint8_t ep) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      toggleRelay(idx);
      return true;
    },
    // GET handler
    [](uint8_t ep, int& outVal) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      outVal = relayStates[idx] ? 1 : 0;
      return true;
    }
  );
  
  // Initial announce and report
  delay(500);
  Nexus.announce();
  if (g_reportingEnabled) reportAllStates();
  
  Serial.println("✅ Ready!");
  Serial.println("═════════════════════════════════════════════");
  printHelp();
}

// ═══════════════════════════════════════════════════════════════
// MAIN LOOP
// ═══════════════════════════════════════════════════════════════

void loop() {
  Nexus.loop();           // Process UDP mesh
  deviceServer.loop();    // Process TCP commands
  handleSerialCommands(); // Process serial console commands
  delay(1);
}

// ═══════════════════════════════════════════════════════════════
// RELAY FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void initializeRelays() {
  for (int i = 0; i < RELAY_COUNT; i++) {
    pinMode(relays[i].gpio, OUTPUT);
    setRelay(i, false);  // Start OFF
  }
}

int findRelayByEndpoint(uint8_t ep) {
  for (int i = 0; i < RELAY_COUNT; i++) {
    if (relays[i].endpoint == ep) return i;
  }
  return -1;
}

void setRelay(int idx, bool on) {
  if (idx < 0 || idx >= RELAY_COUNT) return;
  
  relayStates[idx] = on;
  digitalWrite(relays[idx].gpio, relays[idx].activeHigh ? (on ? HIGH : LOW) : (on ? LOW : HIGH));
  
  // Update Nexus endpoint value
  Nexus.setEndpointValue(relays[idx].endpoint, CL_ONOFF, "on", on ? 1 : 0);
  
  // Broadcast state change to mesh
  if (g_reportingEnabled) {
    Nexus.sendReport(relays[idx].endpoint, CL_ONOFF, "on", on ? 1 : 0);
  }
  
  Serial_printf("[Relay %d] %s\n", relays[idx].endpoint, on ? "ON" : "OFF");
}

void toggleRelay(int idx) {
  if (idx >= 0 && idx < RELAY_COUNT) {
    setRelay(idx, !relayStates[idx]);
  }
}

void reportAllStates() {
  for (int i = 0; i < RELAY_COUNT; i++) {
    Nexus.sendReport(relays[i].endpoint, CL_ONOFF, "on", relayStates[i] ? 1 : 0);
    delay(10);  // Small delay to avoid UDP congestion
  }
}

// ═══════════════════════════════════════════════════════════════
// MESH MESSAGE HANDLERS
// These handle commands from other devices on the UDP mesh
// ═══════════════════════════════════════════════════════════════

void setupMeshHandlers() {
  // Handle SET commands from mesh (other devices)
  Nexus.onSet([](const NexusMessage& msg) {
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx >= 0) {
      setRelay(idx, msg._intValue != 0);
    }
  });
  
  // Handle TOGGLE commands from mesh
  Nexus.onToggle([](const NexusMessage& msg) {
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx >= 0) {
      toggleRelay(idx);
    }
  });
  
  // Handle HELLO announcements (just log)
  Nexus.onHello([](const NexusMessage& msg) {
    Serial_printf("[Mesh] Node online: %s", msg.src.toString().c_str());
    if (msg.nodeName.length() > 0) {
      Serial_printf(" (%s)", msg.nodeName.c_str());
    }
    Serial.println();
  });
}

// ═══════════════════════════════════════════════════════════════
// SERIAL CONSOLE COMMANDS
// Type commands in Serial Monitor to control locally
// ═══════════════════════════════════════════════════════════════

String serialBuffer = "";

void handleSerialCommands() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialBuffer.length() > 0) {
        processSerialCommand(serialBuffer);
        serialBuffer = "";
      }
    } else {
      serialBuffer += c;
    }
  }
}

void processSerialCommand(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  
  Serial.println();
  Serial_printf("> %s\n", cmd.c_str());
  
  // HELP
  if (cmd == "HELP" || cmd == "?") {
    printHelp();
  }
  // STATUS
  else if (cmd == "STATUS" || cmd == "S") {
    printStatus();
  }
  // ON 1, ON 2, etc. or ON ALL
  else if (cmd.startsWith("ON ")) {
    String arg = cmd.substring(3);
    if (arg == "ALL") {
      for (int i = 0; i < RELAY_COUNT; i++) setRelay(i, true);
      Serial.println("All relays ON");
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) {
        setRelay(idx, true);
      } else {
        Serial_printf("Unknown endpoint: %d\n", ep);
      }
    }
  }
  // OFF 1, OFF 2, etc. or OFF ALL
  else if (cmd.startsWith("OFF ")) {
    String arg = cmd.substring(4);
    if (arg == "ALL") {
      for (int i = 0; i < RELAY_COUNT; i++) setRelay(i, false);
      Serial.println("All relays OFF");
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) {
        setRelay(idx, false);
      } else {
        Serial_printf("Unknown endpoint: %d\n", ep);
      }
    }
  }
  // TOGGLE 1, TOGGLE 2, etc.
  else if (cmd.startsWith("TOGGLE ") || cmd.startsWith("T ")) {
    int spaceIdx = cmd.indexOf(' ');
    int ep = cmd.substring(spaceIdx + 1).toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) {
      toggleRelay(idx);
    } else {
      Serial_printf("Unknown endpoint: %d\n", ep);
    }
  }
  // Quick shortcuts: 1, 2, 3, 4 to toggle
  else if (cmd.length() == 1 && cmd[0] >= '1' && cmd[0] <= '9') {
    int ep = cmd.toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) {
      toggleRelay(idx);
    } else {
      Serial_printf("Unknown endpoint: %d\n", ep);
    }
  }
  // REPORT - send state report to mesh
  else if (cmd == "REPORT" || cmd == "R") {
    reportAllStates();
    Serial.println("State report sent to mesh");
  }
  // ANNOUNCE - announce presence on mesh
  else if (cmd == "ANNOUNCE" || cmd == "A") {
    Nexus.announce();
    Serial.println("Announced on mesh");
  }
  // REPORTING ON/OFF
  else if (cmd == "REPORTING ON") {
    g_reportingEnabled = true;
    Serial.println("Reporting: ENABLED");
  }
  else if (cmd == "REPORTING OFF") {
    g_reportingEnabled = false;
    Serial.println("Reporting: DISABLED");
  }
  // IP - show network info
  else if (cmd == "IP" || cmd == "NET") {
    Serial.println("─── Network Info ───");
    Serial_printf("  IP Address: %s\n", Nexus.getTransport().getLocalIP().c_str());
    Serial_printf("  Node ID:    %s\n", Nexus.getNodeId().toString().c_str());
    Serial_printf("  Node Name:  %s\n", Nexus.getNodeName().c_str());
    Serial_printf("  TCP Port:   8088\n");
    Serial_printf("  UDP Port:   %d\n", NEXUS_UDP_PORT);
  }
  // REBOOT
  else if (cmd == "REBOOT" || cmd == "RESTART") {
    Serial.println("Rebooting...");
    delay(100);
    #if defined(ESP8266)
      ESP.reset();
    #elif defined(ESP32)
      ESP.restart();
    #elif defined(BOARD_RTL8720DN) || defined(ARDUINO_AMEBA)
      NVIC_SystemReset();
    #endif
  }
  else {
    Serial_printf("Unknown command: %s\n", cmd.c_str());
    Serial.println("Type HELP for commands");
  }
}

void printHelp() {
  Serial.println();
  Serial.println("╔═════════════════════════════════════════════╗");
  Serial.println("║        SERIAL CONSOLE COMMANDS              ║");
  Serial.println("╠═════════════════════════════════════════════╣");
  Serial.println("║  RELAY CONTROL:                             ║");
  Serial.println("║    ON <n>      - Turn relay n ON            ║");
  Serial.println("║    OFF <n>     - Turn relay n OFF           ║");
  Serial.println("║    TOGGLE <n>  - Toggle relay n             ║");
  Serial.println("║    <n>         - Quick toggle (just number) ║");
  Serial.println("║    ON ALL      - All relays ON              ║");
  Serial.println("║    OFF ALL     - All relays OFF             ║");
  Serial.println("║                                             ║");
  Serial.println("║  MESH/NETWORK:                              ║");
  Serial.println("║    REPORT      - Send states to mesh        ║");
  Serial.println("║    ANNOUNCE    - Announce on mesh           ║");
  Serial.println("║    IP / NET    - Show network info          ║");
  Serial.println("║    REPORTING ON/OFF - Enable/disable mesh   ║");
  Serial.println("║                                             ║");
  Serial.println("║  SYSTEM:                                    ║");
  Serial.println("║    STATUS      - Show relay states          ║");
  Serial.println("║    HELP        - Show this help             ║");
  Serial.println("║    REBOOT      - Restart device             ║");
  Serial.println("╚═════════════════════════════════════════════╝");
  Serial.println();
}

void printStatus() {
  Serial.println();
  Serial.println("─── Relay Status ───");
  for (int i = 0; i < RELAY_COUNT; i++) {
    Serial_printf("  [%d] %s: %s (GPIO %d)\n", 
                  relays[i].endpoint,
                  relays[i].label,
                  relayStates[i] ? "ON ●" : "OFF ○",
                  relays[i].gpio);
  }
  Serial.println();
  Serial_printf("  Reporting: %s\n", g_reportingEnabled ? "ENABLED" : "DISABLED");
  Serial.println("─────────────────────");
}
