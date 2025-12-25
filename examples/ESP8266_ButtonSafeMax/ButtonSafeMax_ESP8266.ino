/**
 * ╔══════════════════════════════════════════════════════════════╗
 * ║            ESP8266 - Button Safe Max (5 buttons)             ║
 * ╚══════════════════════════════════════════════════════════════╝
 *
 * Goal: Use ONLY 100% safe pins for buttons on ESP8266.
 * Pins chosen avoid boot-strap risks and keep Serial free.
 *
 * Wiring (NodeMCU label → GPIO → Local EP):
 * - D1 → GPIO5  → EP1 (safe)
 * - D2 → GPIO4  → EP2 (safe)
 * - D5 → GPIO14 → EP3 (safe)
 * - D6 → GPIO12 → EP4 (safe)
 * - D7 → GPIO13 → EP5 (safe)
 *
 * Notes:
 * - Buttons use INPUT_PULLUP; wire each button between the GPIO and GND.
 * - Avoid D3(GPIO0), D4(GPIO2), D8(GPIO15) for buttons; avoid RX/TX and SD0..3.
 * - A0 is analog-only; can be used with resistor ladder (advanced), not here.
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>
    
#ifndef ESP8266
  #error "This example is intended for ESP8266 only."
#endif

// Network (edit for your environment)
const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";
const char* FABRIC_KEY = "my-secure-network-key-12345";
const char* NODE_NAME = "esp8266-button-safe-max";

// Target relay node (receiver of TOGGLE). Replace with your actual ID.
static const char* TARGET_NODE = "00124B0000DECCD4"; // placeholder

struct ButtonConfig {
  uint8_t endpoint;     // Local endpoint (1..5)
  int gpio;             // Button GPIO
  bool activeLow;       // true for INPUT_PULLUP (press=LOW)
  const char* label;    // Friendly name
  uint32_t lastChange;  // debounce timestamp
  bool lastState;       // last digitalRead value
  String targetNodeId;  // target node to control
  uint8_t targetEp;     // target endpoint on that node
};

// 5 totally safe buttons
ButtonConfig buttons[] = {
  {1,  5,  true, "EP1 (D1)",  0, true, TARGET_NODE, 1},
  {2,  4,  true, "EP2 (D2)",  0, true, TARGET_NODE, 2},
  {3,  14, true, "EP3 (D5)",  0, true, TARGET_NODE, 3},
  {4,  12, true, "EP4 (D6)",  0, true, TARGET_NODE, 4},
  {5,  13, true, "EP5 (D7)",  0, true, TARGET_NODE, 5}
};
const int BUTTON_COUNT = sizeof(buttons)/sizeof(buttons[0]);
const uint32_t DEBOUNCE_DELAY = 50; // ms

void setup(){
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  Serial.println();
  Serial.println(F("ESP8266 Button Safe Max (5 buttons)"));

  initializeButtons();

  Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF);
  Nexus.setNodeName(NODE_NAME);

  // Register endpoints to make them visible in the network
  for (int i=0;i<BUTTON_COUNT;i++) {
    Nexus.addEndpoint(buttons[i].endpoint, CL_ONOFF, buttons[i].gpio);
  }

  setupDeliveryCallbacks();
  delay(800);
  Nexus.announce();

  // Show mapping for clarity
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
    Serial.println(F("Invalid target node; update TARGET_NODE."));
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
    switch(st){
      case DeliveryStatus::DELIVERED:
        Serial.printf("ACK for message %lu\n", (unsigned long)id); break;
      case DeliveryStatus::FAILED:
      case DeliveryStatus::EXPIRED:
        Serial.printf("FAIL for message %lu\n", (unsigned long)id); break;
      default: break;
    }
  });
}
