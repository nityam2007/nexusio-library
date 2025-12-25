/**
 * Relay2R2B_ESP8266.ino - ESP8266 2-Relay + 2-Button Controller
 * 
 * ╔══════════════════════════════════════════════════════════════╗
 * ║        NEXUS-IO V2 - ESP8266 2 Relays + 2 Buttons           ║
 * ╚══════════════════════════════════════════════════════════════╝
 * 
 * Features:
 * - 2 Relays + 2 Buttons (safest GPIO pins only)
 * - TCP server on port 8088 for mobile app control
 * - UDP mesh for device-to-device communication
 * - Serial console for debugging
 * 
 * Pin Map (NodeMCU → GPIO):
 * - Relays:  D6 → GPIO12 (EP1), D7 → GPIO13 (EP2)
 * - Buttons: D1 → GPIO5  (→EP1), D5 → GPIO14 (→EP2)
 * 
 * Notes:
 * - Avoid D4(GPIO2)/D8(GPIO15) for buttons (boot-sensitive)
 * - D3(GPIO0) works but avoid pressing during boot
 * - RX/TX left free for Serial debugging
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
const char* NODE_NAME     = "esp8266-2r2b";

// ═══════════════════════════════════════════════════════════════
// HARDWARE CONFIGURATION
// ═══════════════════════════════════════════════════════════════

struct RelayConfig {
  uint8_t endpoint;
  int gpio;
  bool activeHigh;
  const char* label;
};

struct ButtonConfig {
  uint8_t linkedRelay;  // Which relay to toggle
  int gpio;
  bool activeLow;
  const char* label;
  uint32_t lastPress;
  bool lastState;
};

RelayConfig relays[] = {
  {1, 12, false, "Relay 1 (D6)"},
  {2, 13, false, "Relay 2 (D7)"},
};
const int RELAY_COUNT = sizeof(relays) / sizeof(relays[0]);

ButtonConfig buttons[] = {
  {1, 5,  true, "Button 1 (D1)", 0, true},
  {2, 14, true, "Button 2 (D5)", 0, true},
};
const int BUTTON_COUNT = sizeof(buttons) / sizeof(buttons[0]);
const uint32_t DEBOUNCE_MS = 50;

// ═══════════════════════════════════════════════════════════════
// STATE
// ═══════════════════════════════════════════════════════════════

bool relayStates[2] = {false, false};
bool g_reportingEnabled = true;

NexusDeviceServer deviceServer(8088);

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
  Serial.println("║  NEXUS-IO V2 - ESP8266 2R+2B Controller  ║");
  Serial.println("╚═══════════════════════════════════════════╝");
  Serial.println();
  
  initializeRelays();
  initializeButtons();
  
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
  
  Serial.printf("[Relay %d] %s\n", relays[idx].endpoint, on ? "ON" : "OFF");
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
    pinMode(buttons[i].gpio, INPUT_PULLUP);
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
          Serial.printf("[Button %d] Pressed\n", i + 1);
          int relayIdx = findRelayByEndpoint(buttons[i].linkedRelay);
          if (relayIdx >= 0) {
            toggleRelay(relayIdx);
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
      else Serial.printf("Unknown endpoint: %d\n", ep);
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
      else Serial.printf("Unknown endpoint: %d\n", ep);
    }
  }
  else if (cmd.startsWith("TOGGLE ") || cmd.startsWith("T ")) {
    int spaceIdx = cmd.indexOf(' ');
    int ep = cmd.substring(spaceIdx + 1).toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
    else Serial.printf("Unknown endpoint: %d\n", ep);
  }
  else if (cmd.length() == 1 && cmd[0] >= '1' && cmd[0] <= '9') {
    int ep = cmd.toInt();
    int idx = findRelayByEndpoint(ep);
    if (idx >= 0) toggleRelay(idx);
  }
  else if (cmd == "REPORT" || cmd == "R") {
    reportAllStates();
    Serial.println("State report sent");
  }
  else if (cmd == "IP" || cmd == "NET") {
    Serial.println("--- Network Info ---");
    Serial.printf("  IP: %s\n", Nexus.getTransport().getLocalIP().c_str());
    Serial.printf("  ID: %s\n", Nexus.getNodeId().toString().c_str());
    Serial.printf("  Name: %s\n", Nexus.getNodeName().c_str());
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
  Serial.println("  ON <n>     - Turn relay ON");
  Serial.println("  OFF <n>    - Turn relay OFF");
  Serial.println("  TOGGLE <n> - Toggle relay");
  Serial.println("  <n>        - Quick toggle");
  Serial.println("  STATUS     - Show states");
  Serial.println("  IP         - Network info");
  Serial.println("  REPORT     - Send to mesh");
  Serial.println("  REBOOT     - Restart");
  Serial.println("  HELP       - This help");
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
  Serial.println("--- Button Config ---");
  for (int i = 0; i < BUTTON_COUNT; i++) {
    Serial.printf("  [%d] %s -> Relay %d\n",
                  i + 1,
                  buttons[i].label,
                  buttons[i].linkedRelay);
  }
  Serial.println();
}
