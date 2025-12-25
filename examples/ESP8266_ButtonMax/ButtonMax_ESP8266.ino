/**
 * ╔══════════════════════════════════════════════════════════════╗
 * ║               ESP8266 - Button Max (6 buttons)               ║
 * ╚══════════════════════════════════════════════════════════════╝
 * 
 * What: Use the maximum practical number of buttons on ESP8266.
 * Why: Demonstrate safe button pin usage with clear boot cautions.
 * How: Buttons use INPUT_PULLUP (press=LOW) and send TOGGLE to targets.
 * 
 * Pins (NodeMCU → GPIO → Button EP):
 * - D1 → GPIO5  → EP1 (safe)
 * - D2 → GPIO4  → EP2 (safe; avoid if used by other hardware)
 * - D5 → GPIO14 → EP3 (safe)
 * - D6 → GPIO12 → EP4 (safe)
 * - D7 → GPIO13 → EP5 (safe)
 * - D3 → GPIO0  → EP6 (works, but DO NOT press at boot/reset)
 * 
 * Avoid: D4(GPIO2), D8(GPIO15) as buttons; SD0..3; RX/TX unless you move Serial.
 * A0 is analog-only; could be used with resistor ladder (advanced).
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>

#ifndef ESP8266
  #error "This example is intended for ESP8266 only."
#endif

// Configure your network
const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";
const char* FABRIC_KEY = "my-secure-network-key-12345";
const char* NODE_NAME = "esp8266-button-max";

// Each button can target a remote node/endpoint. Replace TARGET_NODE with your
// relay node ID string (e.g., "00124B00019C2EE1"), or use the CLI BIND command.
static const char* TARGET_NODE = "00124B0000DECCD4"; // placeholder; change to your relay node

struct ButtonConfig {
  uint8_t endpoint;     // Local EP (1..6)
  int gpio;             // Button GPIO
  bool activeLow;       // true: press=LOW with INPUT_PULLUP
  const char* label;    // Name
  uint32_t lastChange;  // debounce timestamp
  bool lastState;       // last digitalRead
  String targetNodeId;  // where to send TOGGLE
  uint8_t targetEp;     // target endpoint
};

// 6 buttons (include D3 with boot caution)
ButtonConfig buttons[] = {
  {1, 5,  true, "Button EP1 (D1)", 0, true, TARGET_NODE, 1},
  {2, 4,  true, "Button EP2 (D2)", 0, true, TARGET_NODE, 2},
  {3, 14, true, "Button EP3 (D5)", 0, true, TARGET_NODE, 3},
  {4, 12, true, "Button EP4 (D6)", 0, true, TARGET_NODE, 4},
  {5, 13, true, "Button EP5 (D7)", 0, true, TARGET_NODE, 5},
  {6, 0,  true, "Button EP6 (D3)*",0, true, TARGET_NODE, 6} // *Do NOT hold pressed at boot
};
const int BUTTON_COUNT = sizeof(buttons)/sizeof(buttons[0]);
const uint32_t DEBOUNCE_DELAY = 50;

void setup(){
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  Serial.println();
  Serial.println(F("ESP8266 Button Max (6 buttons)"));

  initializeButtons();

  Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF);
  Nexus.setNodeName(NODE_NAME);

  // Register endpoints for visibility (ON/OFF cluster as logical inputs)
  for (int i=0;i<BUTTON_COUNT;i++) {
    Nexus.addEndpoint(buttons[i].endpoint, CL_ONOFF, buttons[i].gpio);
  }

  setupDeliveryCallbacks();

  delay(800);
  Nexus.announce();

  // Show mappings
  Serial.println(F("Button → Target mappings:"));
  for (int i=0;i<BUTTON_COUNT;i++){
    NexusNodeId tid = NexusNodeId::fromString(buttons[i].targetNodeId);
    Serial.printf("  EP%u (%s GPIO%d) → %s EP%u\n",
                  buttons[i].endpoint, buttons[i].label, buttons[i].gpio,
                  tid.toDisplayString().c_str(), buttons[i].targetEp);
  }
}

void loop(){
  Nexus.loop();
  checkButtons();
  handleSerial();
}

void initializeButtons(){
  for (int i=0;i<BUTTON_COUNT;i++){
    pinMode(buttons[i].gpio, buttons[i].activeLow?INPUT_PULLUP:INPUT);
    buttons[i].lastState = digitalRead(buttons[i].gpio);
    buttons[i].lastChange = 0;
  }
}

void checkButtons(){
  for (int i=0;i<BUTTON_COUNT;i++){
    bool s = digitalRead(buttons[i].gpio);
    if (s != buttons[i].lastState){
      if (millis() - buttons[i].lastChange > DEBOUNCE_DELAY){
        bool pressed = buttons[i].activeLow ? (s==LOW) : (s==HIGH);
        if (pressed){
          handlePress(i);
        }
        buttons[i].lastChange = millis();
      }
      buttons[i].lastState = s;
    }
  }
}

void handlePress(int idx){
  if (idx<0 || idx>=BUTTON_COUNT) return;
  NexusNodeId tid = NexusNodeId::fromString(buttons[idx].targetNodeId);
  if (!tid.isValid()){
    Serial.println(F("Invalid target node; set TARGET_NODE or use BIND command."));
    return;
  }
  bool ok = Nexus.sendToggle(tid, buttons[idx].targetEp, CL_ONOFF, true);
  Serial.printf("Pressed %s → TOGGLE %s EP%u: %s\n",
                buttons[idx].label,
                tid.toDisplayString().c_str(),
                buttons[idx].targetEp,
                ok?"SENT":"FAILED");
}

void setupDeliveryCallbacks(){
  Nexus.getReliable().setStatusCallback([](uint32_t id, DeliveryStatus st){
    if (st == DeliveryStatus::DELIVERED){
      Serial.printf("ACK for message %lu\n", (unsigned long)id);
    } else if (st == DeliveryStatus::FAILED || st == DeliveryStatus::EXPIRED){
      Serial.printf("FAIL for message %lu\n", (unsigned long)id);
    }
  });
}

// Optional local serial CLI
void handleSerial(){
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  cmd.toUpperCase();

  if (cmd == "STATUS"){
    Serial.println(F("Buttons:"));
    for (int i=0;i<BUTTON_COUNT;i++){
      bool s = digitalRead(buttons[i].gpio);
      bool pressed = buttons[i].activeLow ? (s==LOW) : (s==HIGH);
      Serial.printf("  EP%u %s: %s (GPIO%d)\n", buttons[i].endpoint, buttons[i].label, pressed?"PRESSED":"RELEASED", buttons[i].gpio);
    }
  } else if (cmd.startsWith("BIND ")){
    // Format: BIND <ep> <nodeId> <targetEp>
    int sp1 = cmd.indexOf(' ', 5);
    int sp2 = cmd.indexOf(' ', sp1+1);
    if (sp1>0 && sp2>0){
      int ep = cmd.substring(5, sp1).toInt();
      String nid = cmd.substring(sp1+1, sp2);
      int tep = cmd.substring(sp2+1).toInt();
      for (int i=0;i<BUTTON_COUNT;i++) if (buttons[i].endpoint==ep){
        buttons[i].targetNodeId = nid;
        buttons[i].targetEp = tep;
        Serial.printf("Bound EP%u → %s EP%u\n", ep, nid.c_str(), tep);
      }
    } else {
      Serial.println(F("Usage: BIND <ep> <nodeId> <targetEp>"));
    }
  } else if (cmd == "HELP"){
    Serial.println(F("Commands:"));
    Serial.println(F("  STATUS"));
    Serial.println(F("  BIND <ep> <nodeId> <targetEp>"));
  }
}
