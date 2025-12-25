/**
 * LeafRelayButton_v4.ino - All-in-One Device (TCP Direct + UDP Mesh)
 * 
 * ╔═══════════════════════════════════════════════════════════════╗
 * ║      NEXUS-IO V2 - Relay+Button Self-Contained Node         ║
 * ╚═══════════════════════════════════════════════════════════════╝
 * 
 * This is the RECOMMENDED example for most use cases:
 * - Mobile app connects DIRECTLY to this device via TCP
 * - No separate gateway needed
 * - Fallback mesh: if mobile can't reach, other devices can relay
 * 
 * Features:
 * - 4 Relays + 2 Buttons (configurable)
 * - TCP server on port 8088 for mobile app
 * - UDP mesh for device-to-device communication
 * - WiFi provisioning support (optional)
 * - Serial console for local debugging
 * 
 * TCP Commands (from mobile app):
 *   PING              → {"ok":true,"msg":"PONG"}
 *   STATUS            → Device info
 *   NODES             → Self only (this is a leaf, not gateway)
 *   RELAYS            → All relay states
 *   SET <ep> <val>    → Set relay
 *   TOGGLE <ep>       → Toggle relay
 *   GET <ep>          → Get relay state
 *   REPORTING ON/OFF  → Enable mesh broadcasts
 *   HEARTBEAT <sec>   → Heartbeat interval
 * 
 * Serial Commands:
 *   HELP              → Show commands
 *   STATUS            → Show relay/button states
 *   ON/OFF <n>        → Control relay
 *   TOGGLE <n>        → Toggle relay
 *   IP                → Show network info
 *   REBOOT            → Restart device
 * 
 * Compatible with: ESP32, ESP8266, AMB25/26
 * Version: 2.0.0
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>
#include <NexusDeviceServer.h>
#include <NexusProvisioning.h>

// ═══════════════════════════════════════════════════════════════
// CONFIGURATION
// ═══════════════════════════════════════════════════════════════

// Default WiFi (can be overridden via provisioning)
const char* DEFAULT_SSID     = "Nityam";
const char* DEFAULT_PASSWORD = "Safe@123";
const char* FABRIC_KEY       = "my-secure-network-key-12345";
const char* NODE_NAME        = "relay-4ch";

// ═══════════════════════════════════════════════════════════════
// RELAY CONFIGURATION
// ═══════════════════════════════════════════════════════════════

struct RelayConfig {
  uint8_t endpoint;
  int gpio;
  bool activeHigh;  // false = active LOW (common for relay modules)
  const char* label;
};

#if defined(ESP8266)
  // ESP8266 pin mapping
  RelayConfig relays[] = {
    {1, 12, false, "Relay 1 (D6)"},  // D6
    {2, 13, false, "Relay 2 (D7)"},  // D7
    {3, 14, false, "Relay 3 (D5)"},  // D5
    {4,  4, false, "Relay 4 (D2)"},  // D2
  };
  const int BTN1_GPIO = 16;  // D0
  const int BTN2_GPIO = 0;   // D3 (boot strap - careful!)
#elif defined(ESP32)
  RelayConfig relays[] = {
    {1, 25, false, "Relay 1"},
    {2, 26, false, "Relay 2"},
    {3, 27, false, "Relay 3"},
    {4, 14, false, "Relay 4"},
  };
  const int BTN1_GPIO = 32;
  const int BTN2_GPIO = 33;
#else  // AMB25
  RelayConfig relays[] = {
    {1, PA_12, false, "Relay 1"},
    {2, PA_13, false, "Relay 2"},
    {3, PA_14, false, "Relay 3"},
    {4, PA_15, false, "Relay 4"},
  };
  const int BTN1_GPIO = PA_21;
  const int BTN2_GPIO = PA_22;
#endif

const int RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);

// Button config
struct ButtonConfig {
  uint8_t linkedRelay;  // Which relay to toggle (1-4, or 0 for none)
  int gpio;
  bool activeLow;
  const char* label;
  uint32_t lastPress;
  bool lastState;
};

ButtonConfig buttons[] = {
  {1, BTN1_GPIO, true, "Button 1", 0, true},
  {2, BTN2_GPIO, true, "Button 2", 0, true},
};
const int BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);
const uint32_t DEBOUNCE_MS = 50;

// ═══════════════════════════════════════════════════════════════
// STATE
// ═══════════════════════════════════════════════════════════════

bool relayStates[4] = {false, false, false, false};
bool g_reportingEnabled = true;

// Modules
NexusDeviceServer deviceServer(8088);
NexusProvisioning provisioning;

// ═══════════════════════════════════════════════════════════════
// FORWARD DECLARATIONS
// ═══════════════════════════════════════════════════════════════

void initializeRelays();
void initializeButtons();
void checkButtons();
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
  Serial.println("║   NEXUS-IO V2 - Relay+Button Controller  ║");
  Serial.println("╚═══════════════════════════════════════════╝");
  Serial.println();
  
  // Initialize hardware
  initializeRelays();
  initializeButtons();
  
  // Load provisioned WiFi credentials (or use defaults)
  provisioning.begin(300);  // 5 min AP window for setup
  
  String ssid = provisioning.cfg.ssid.length() > 0 ? provisioning.cfg.ssid : String(DEFAULT_SSID);
  String pass = provisioning.cfg.pass.length() > 0 ? provisioning.cfg.pass : String(DEFAULT_PASSWORD);
  
  // Initialize Nexus
  if (!Nexus.begin(ssid.c_str(), pass.c_str(), FABRIC_KEY, ROLE_LEAF)) {
    Serial.println("❌ WiFi failed! Starting AP for provisioning...");
    return;
  }
  
  // Set node name
  String name = provisioning.cfg.name.length() > 0 ? provisioning.cfg.name : String(NODE_NAME);
  Nexus.setNodeName(name);
  
  // Register endpoints
  for (int i = 0; i < RELAY_COUNT; i++) {
    Nexus.addEndpoint(relays[i].endpoint, CL_ONOFF, relays[i].gpio);
  }
  
  // Setup mesh handlers
  setupMeshHandlers();
  
  // Start TCP server
  deviceServer.begin(&g_reportingEnabled, 30);
  deviceServer.setHandlers(
    // SET
    [](uint8_t ep, int val) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      setRelay(idx, val != 0);
      return true;
    },
    // TOGGLE
    [](uint8_t ep) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      toggleRelay(idx);
      return true;
    },
    // GET
    [](uint8_t ep, int& outVal) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      outVal = relayStates[idx] ? 1 : 0;
      return true;
    }
  );
  
  // Add provisioning commands to TCP server
  deviceServer.setCustomHandler([](const String& line, String& outJson) -> bool {
    return provisioning.handleCommand(line, outJson);
  });
  
  // Announce and report
  delay(500);
  Nexus.announce();
  if (g_reportingEnabled) reportAllStates();
  
  // Stop AP if STA connected
  if (provisioning.isSTAConnected()) {
    provisioning.stopAP();
  }
  
  Serial.println();
  Serial.println("✅ Ready!");
  Serial.println("═════════════════════════════════════════════");
  printHelp();
}

// ═══════════════════════════════════════════════════════════════
// MAIN LOOP
// ═══════════════════════════════════════════════════════════════

void loop() {
  Nexus.loop();
  deviceServer.loop();
  provisioning.loop();
  checkButtons();
  handleSerialCommands();
  delay(1);
}

// ═══════════════════════════════════════════════════════════════
// RELAY FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void initializeRelays() {
  for (int i = 0; i < RELAY_COUNT; i++) {
    pinMode(relays[i].gpio, OUTPUT);
    setRelay(i, false);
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
  Nexus.setEndpointValue(relays[idx].endpoint, CL_ONOFF, "on", on ? 1 : 0);
  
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
    delay(10);
  }
}

// ═══════════════════════════════════════════════════════════════
// BUTTON FUNCTIONS
// ═══════════════════════════════════════════════════════════════

void initializeButtons() {
  for (int i = 0; i < BUTTON_COUNT; i++) {
    #if defined(ESP8266) && (buttons[i].gpio == 16)
      pinMode(buttons[i].gpio, INPUT);
    #else
      pinMode(buttons[i].gpio, INPUT_PULLUP);
    #endif
    buttons[i].lastState = digitalRead(buttons[i].gpio);
    buttons[i].lastPress = 0;
  }
}

void checkButtons() {
  uint32_t now = millis();
  
  for (int i = 0; i < BUTTON_COUNT; i++) {
    bool currentState = digitalRead(buttons[i].gpio);
    bool pressed = buttons[i].activeLow ? (currentState == LOW) : (currentState == HIGH);
    bool wasPressed = buttons[i].activeLow ? (buttons[i].lastState == LOW) : (buttons[i].lastState == HIGH);
    
    if (currentState != buttons[i].lastState) {
      if (now - buttons[i].lastPress > DEBOUNCE_MS) {
        buttons[i].lastPress = now;
        buttons[i].lastState = currentState;
        
        if (pressed && !wasPressed) {
          Serial_printf("[Button %d] Pressed\n", i + 1);
          
          if (buttons[i].linkedRelay > 0) {
            int relayIdx = findRelayByEndpoint(buttons[i].linkedRelay);
            if (relayIdx >= 0) {
              toggleRelay(relayIdx);
            }
          }
        }
      }
    }
  }
}

// ═══════════════════════════════════════════════════════════════
// MESH HANDLERS
// ═══════════════════════════════════════════════════════════════

void setupMeshHandlers() {
  Nexus.onSet([](const NexusMessage& msg) {
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx >= 0) {
      setRelay(idx, msg._intValue != 0);
    }
  });
  
  Nexus.onToggle([](const NexusMessage& msg) {
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx >= 0) {
      toggleRelay(idx);
    }
  });
  
  Nexus.onHello([](const NexusMessage& msg) {
    Serial_printf("[Mesh] Device: %s", msg.src.toString().c_str());
    if (msg.nodeName.length() > 0) Serial_printf(" (%s)", msg.nodeName.c_str());
    Serial.println();
  });
}

// ═══════════════════════════════════════════════════════════════
// SERIAL CONSOLE COMMANDS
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
  
  if (cmd == "HELP" || cmd == "?") {
    printHelp();
  }
  else if (cmd == "STATUS" || cmd == "S") {
    printStatus();
  }
  else if (cmd.startsWith("ON ")) {
    String arg = cmd.substring(3);
    if (arg == "ALL") {
      for (int i = 0; i < RELAY_COUNT; i++) setRelay(i, true);
      Serial.println("All relays ON");
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) setRelay(idx, true);
      else Serial_printf("Unknown endpoint: %d\n", ep);
    }
  }
  else if (cmd.startsWith("OFF ")) {
    String arg = cmd.substring(4);
    if (arg == "ALL") {
      for (int i = 0; i < RELAY_COUNT; i++) setRelay(i, false);
      Serial.println("All relays OFF");
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) setRelay(idx, false);
      else Serial_printf("Unknown endpoint: %d\n", ep);
    }
  }
  else if (cmd.startsWith("TOGGLE ") || cmd.startsWith("T ")) {
    int spaceIdx = cmd.indexOf(' ');
    int ep = cmd.substring(spaceIdx + 1).toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
    else Serial_printf("Unknown endpoint: %d\n", ep);
  }
  else if (cmd.length() == 1 && cmd[0] >= '1' && cmd[0] <= '9') {
    int ep = cmd.toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
    else Serial_printf("Unknown endpoint: %d\n", ep);
  }
  else if (cmd == "REPORT" || cmd == "R") {
    reportAllStates();
    Serial.println("State report sent to mesh");
  }
  else if (cmd == "ANNOUNCE" || cmd == "A") {
    Nexus.announce();
    Serial.println("Announced on mesh");
  }
  else if (cmd == "REPORTING ON") {
    g_reportingEnabled = true;
    Serial.println("Reporting: ENABLED");
  }
  else if (cmd == "REPORTING OFF") {
    g_reportingEnabled = false;
    Serial.println("Reporting: DISABLED");
  }
  else if (cmd == "IP" || cmd == "NET") {
    Serial.println("─── Network Info ───");
    Serial_printf("  IP Address: %s\n", Nexus.getTransport().getLocalIP().c_str());
    Serial_printf("  Node ID:    %s\n", Nexus.getNodeId().toString().c_str());
    Serial_printf("  Node Name:  %s\n", Nexus.getNodeName().c_str());
    Serial_printf("  TCP Port:   8088\n");
    Serial_printf("  UDP Port:   %d\n", NEXUS_UDP_PORT);
  }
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
  Serial.println("║    STATUS      - Show relay/button states   ║");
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
  Serial.println("─── Button Config ───");
  for (int i = 0; i < BUTTON_COUNT; i++) {
    Serial_printf("  [%d] %s → Relay %d (GPIO %d)\n",
                  i + 1,
                  buttons[i].label,
                  buttons[i].linkedRelay,
                  buttons[i].gpio);
  }
  Serial.println();
  Serial_printf("  Reporting: %s\n", g_reportingEnabled ? "ENABLED" : "DISABLED");
  Serial.println("─────────────────────");
}
