/**
 * Relay5R1B_ESP8266.ino - ESP8266 5-Relay + 1-Button Controller
 * 
 * ╔══════════════════════════════════════════════════════════════╗
 * ║        NEXUS-IO V2 - ESP8266 5 Relays + 1 Button            ║
 * ╚══════════════════════════════════════════════════════════════╝
 * 
 * Features:
 * - 5 Relays + 1 Button (maximizes relay count)
 * - TCP server on port 8088 for mobile app control
 * - UDP mesh for device-to-device communication
 * - Serial console for debugging
 * 
 * Pin Map (NodeMCU → GPIO):
 * - Relays: D1→5 (EP1), D2→4 (EP2), D5→14 (EP3), D6→12 (EP4), D7→13 (EP5)
 * - Button: D3→0 (toggles all relays) - be careful at boot!
 * 
 * TCP Commands:
 *   PING, STATUS, RELAYS, SET <ep> <val>, TOGGLE <ep>, GET <ep>
 * 
 * Serial Commands:
 *   HELP, STATUS, ON/OFF <n>, TOGGLE <n>, IP, REBOOT
 * 
 * Version: 2.0.0
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>
#include <NexusDeviceServer.h>

#ifndef ESP8266
  #error "This example is for ESP8266 only"
#endif

// ═══════════════════════════════════════════════════════════════
// CONFIGURATION
// ═══════════════════════════════════════════════════════════════

const char* WIFI_SSID     = "Nityam";
const char* WIFI_PASSWORD = "Safe@123";
const char* FABRIC_KEY    = "my-secure-network-key-12345";
const char* NODE_NAME     = "esp8266-5r1b";

// ═══════════════════════════════════════════════════════════════
// HARDWARE CONFIGURATION
// ═══════════════════════════════════════════════════════════════

struct RelayConfig {
  uint8_t endpoint;
  int gpio;
  bool activeHigh;
  const char* label;
};

RelayConfig relays[] = {
  {1, 5,  false, "Relay 1 (D1)"},
  {2, 4,  false, "Relay 2 (D2)"},
  {3, 14, false, "Relay 3 (D5)"},
  {4, 12, false, "Relay 4 (D6)"},
  {5, 13, false, "Relay 5 (D7)"},
};
const int RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);

// Button toggles ALL relays
const int BUTTON_GPIO = 0;  // D3 - careful at boot!
const uint32_t DEBOUNCE_MS = 50;
uint32_t lastButtonPress = 0;
bool lastButtonState = true;

// ═══════════════════════════════════════════════════════════════
// STATE
// ═══════════════════════════════════════════════════════════════

bool relayStates[5] = {false, false, false, false, false};
bool g_reportingEnabled = true;

NexusDeviceServer deviceServer(8088);

// ═══════════════════════════════════════════════════════════════
// FORWARD DECLARATIONS
// ═══════════════════════════════════════════════════════════════

void initializeRelays();
void checkButton();
int  findRelayByEndpoint(uint8_t ep);
void setRelay(int idx, bool on);
void toggleRelay(int idx);
void toggleAllRelays();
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
  Serial.println("║  NEXUS-IO V2 - ESP8266 5R+1B Controller  ║");
  Serial.println("╚═══════════════════════════════════════════╝");
  Serial.println();
  
  initializeRelays();
  pinMode(BUTTON_GPIO, INPUT_PULLUP);
  lastButtonState = digitalRead(BUTTON_GPIO);
  
  if (!Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF)) {
    Serial.println("❌ WiFi failed!");
    return;
  }
  
  Nexus.setNodeName(NODE_NAME);
  
  for (int i = 0; i < RELAY_COUNT; i++) {
    Nexus.addEndpoint(relays[i].endpoint, CL_ONOFF, relays[i].gpio);
  }
  
  setupMeshHandlers();
  
  deviceServer.begin(&g_reportingEnabled, 30);
  deviceServer.setHandlers(
    [](uint8_t ep, int val) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      setRelay(idx, val != 0);
      return true;
    },
    [](uint8_t ep) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      toggleRelay(idx);
      return true;
    },
    [](uint8_t ep, int& outVal) -> bool {
      int idx = findRelayByEndpoint(ep);
      if (idx < 0) return false;
      outVal = relayStates[idx] ? 1 : 0;
      return true;
    }
  );
  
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
  Nexus.loop();
  deviceServer.loop();
  checkButton();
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
  
  Serial.printf("[Relay %d] %s\n", relays[idx].endpoint, on ? "ON" : "OFF");
}

void toggleRelay(int idx) {
  if (idx >= 0 && idx < RELAY_COUNT) {
    setRelay(idx, !relayStates[idx]);
  }
}

void toggleAllRelays() {
  // Determine target state (if any ON, turn all OFF, else all ON)
  bool anyOn = false;
  for (int i = 0; i < RELAY_COUNT; i++) {
    if (relayStates[i]) { anyOn = true; break; }
  }
  for (int i = 0; i < RELAY_COUNT; i++) {
    setRelay(i, !anyOn);
  }
}

void reportAllStates() {
  for (int i = 0; i < RELAY_COUNT; i++) {
    Nexus.sendReport(relays[i].endpoint, CL_ONOFF, "on", relayStates[i] ? 1 : 0);
    delay(10);
  }
}

// ═══════════════════════════════════════════════════════════════
// BUTTON FUNCTION
// ═══════════════════════════════════════════════════════════════

void checkButton() {
  bool currentState = digitalRead(BUTTON_GPIO);
  
  if (currentState != lastButtonState) {
    if (millis() - lastButtonPress > DEBOUNCE_MS) {
      lastButtonPress = millis();
      lastButtonState = currentState;
      
      if (currentState == LOW) {  // Active LOW
        Serial.println("[Button] Pressed - toggling all");
        toggleAllRelays();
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
    if (idx >= 0) setRelay(idx, msg._intValue != 0);
  });
  
  Nexus.onToggle([](const NexusMessage& msg) {
    int idx = findRelayByEndpoint(msg.path.endpoint.id);
    if (idx >= 0) toggleRelay(idx);
  });
  
  Nexus.onHello([](const NexusMessage& msg) {
    Serial.printf("[Mesh] Device: %s", msg.src.toString().c_str());
    if (msg.nodeName.length() > 0) Serial.printf(" (%s)", msg.nodeName.c_str());
    Serial.println();
  });
}

// ═══════════════════════════════════════════════════════════════
// SERIAL CONSOLE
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
  Serial.printf("> %s\n", cmd.c_str());
  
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
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) setRelay(idx, true);
    }
  }
  else if (cmd.startsWith("OFF ")) {
    String arg = cmd.substring(4);
    if (arg == "ALL") {
      for (int i = 0; i < RELAY_COUNT; i++) setRelay(i, false);
    } else {
      int ep = arg.toInt();
      int idx = findRelayByEndpoint(ep);
      if (idx >= 0) setRelay(idx, false);
    }
  }
  else if (cmd.startsWith("TOGGLE ") || cmd.startsWith("T ")) {
    int spaceIdx = cmd.indexOf(' ');
    int ep = cmd.substring(spaceIdx + 1).toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
  }
  else if (cmd.length() == 1 && cmd[0] >= '1' && cmd[0] <= '9') {
    int ep = cmd.toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
  }
  else if (cmd == "REPORT" || cmd == "R") {
    reportAllStates();
  }
  else if (cmd == "IP") {
    Serial.printf("IP: %s\n", Nexus.getTransport().getLocalIP().c_str());
  }
  else if (cmd == "REBOOT") {
    Serial.println("Rebooting...");
    delay(100);
    ESP.reset();
  }
  else {
    Serial.println("Unknown command. Type HELP");
  }
}

void printHelp() {
  Serial.println();
  Serial.println("=== SERIAL COMMANDS ===");
  Serial.println("  ON/OFF <n>  - Control relay");
  Serial.println("  ON/OFF ALL  - All relays");
  Serial.println("  TOGGLE <n>  - Toggle relay");
  Serial.println("  <n>         - Quick toggle");
  Serial.println("  STATUS      - Show states");
  Serial.println("  IP          - Network info");
  Serial.println("  REBOOT      - Restart");
  Serial.println();
}

void printStatus() {
  Serial.println();
  Serial.println("--- Relay Status ---");
  for (int i = 0; i < RELAY_COUNT; i++) {
    Serial.printf("  [%d] %s: %s\n", 
                  relays[i].endpoint,
                  relays[i].label,
                  relayStates[i] ? "ON" : "OFF");
  }
  Serial.println();
}
