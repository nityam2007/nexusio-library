/**
 * ╔══════════════════════════════════════════════════════════════╗
 * ║  ESP8266 - Button Max (8 buttons, no Serial) [NOT 100% SAFE]║
 * ╚══════════════════════════════════════════════════════════════╝
 *
 * What: Demonstrates the maximum practical number of buttons (8) on ESP8266.
 * How: Uses INPUT_PULLUP (press=LOW) on 8 GPIOs including RX/TX; sends TOGGLE.
 * Why: Some boards allow RX(GPIO3) and TX(GPIO1) as inputs if Serial is unused.
 *
 * WARNING: This sketch is NOT 100% safe for all hardware/boot scenarios:
 * - Uses D3(GPIO0) which must not be held LOW at boot/reset.
 * - Uses RX/TX as GPIO; Serial is disabled and some boards still expose boot logs.
 * If you need strictly safe pins, use examples/ESP8266_ButtonSafeMax/ButtonSafeMax_ESP8266.ino.
 *
 * PIN MAP (NodeMCU label → GPIO → Local EP):
 * - D1 → GPIO5  → EP1 (safe)
 * - D2 → GPIO4  → EP2 (safe; avoid if used by other hardware)
 * - D5 → GPIO14 → EP3 (safe)
 * - D6 → GPIO12 → EP4 (safe)
 * - D7 → GPIO13 → EP5 (safe)
 * - D3 → GPIO0  → EP6 (works; DO NOT press at boot/reset)
 * - RX → GPIO3  → EP7 (usable if Serial is fully disabled)
 * - TX → GPIO1  → EP8 (usable if Serial is fully disabled)
 *
 * IMPORTANT:
 * - Serial is DISABLED in this sketch to free RX/TX for buttons.
 * - Avoid D4(GPIO2) and D8(GPIO15) as buttons (boot strap pins).
 * - SD0..SD3 are used by flash; do not use them.
 * - A0 is analog-only; can support ladder-based multi-buttons (advanced).
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>

#ifndef ESP8266
  #error "This example is intended for ESP8266 only."
#endif

// Serial disabled to allow RX/TX as buttons
#define USE_SERIAL 0
#if USE_SERIAL
  #define LOG(...) do { Serial.printf(__VA_ARGS__); } while(0)
#else
  #define LOG(...) do { } while(0)
#endif

// Network (edit for your environment)
const char* WIFI_SSID = "YOUR_SSID";
const char* WIFI_PASSWORD = "YOUR_PASSWORD";
const char* FABRIC_KEY = "my-secure-network-key-12345";
const char* NODE_NAME = "esp8266-button-max8-noserial";

// Target node (relay controller) to receive TOGGLE; replace with your real ID
static const char* TARGET_NODE = "00124B0000DECCD4"; // placeholder

struct ButtonConfig {
  uint8_t endpoint;     // Local endpoint (1..8)
  int gpio;             // Button GPIO
  bool activeLow;       // true for INPUT_PULLUP (press=LOW)
  const char* label;    // Name
  uint32_t lastChange;  // debounce timestamp
  bool lastState;       // last digitalRead()
  String targetNodeId;  // where to send TOGGLE
  uint8_t targetEp;     // target endpoint
};

// 8 buttons (including RX/TX, no Serial)
ButtonConfig buttons[] = {
  {1,  5, true,  "EP1 (D1)",  0, true, TARGET_NODE, 1},
  {2,  4, true,  "EP2 (D2)",  0, true, TARGET_NODE, 2},
  {3, 14, true,  "EP3 (D5)",  0, true, TARGET_NODE, 3},
  {4, 12, true,  "EP4 (D6)",  0, true, TARGET_NODE, 4},
  {5, 13, true,  "EP5 (D7)",  0, true, TARGET_NODE, 5},
  {6,  0, true,  "EP6 (D3*)", 0, true, TARGET_NODE, 6}, // *Don't press at boot
  {7,  3, true,  "EP7 (RX)",  0, true, TARGET_NODE, 7},
  {8,  1, true,  "EP8 (TX)",  0, true, TARGET_NODE, 8}
};
const int BUTTON_COUNT = sizeof(buttons)/sizeof(buttons[0]);
const uint32_t DEBOUNCE_DELAY = 50;

void setup(){
#if USE_SERIAL
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  LOG("ButtonMax8 (Serial enabled)\n");
#endif

  initializeButtons();

  Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_LEAF);
  Nexus.setNodeName(NODE_NAME);

  // Register endpoints for visibility (input semantics)
  for (int i=0;i<BUTTON_COUNT;i++) {
    Nexus.addEndpoint(buttons[i].endpoint, CL_ONOFF, buttons[i].gpio);
  }

  setupDeliveryCallbacks();
  delay(800);
  Nexus.announce();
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
    LOG("Invalid target node; update TARGET_NODE.\n");
    return;
  }
  bool ok = Nexus.sendToggle(tid, buttons[idx].targetEp, CL_ONOFF, true);
  (void)ok; // silence if logs disabled
}

void setupDeliveryCallbacks(){
  Nexus.getReliable().setStatusCallback([](uint32_t id, DeliveryStatus st){
    (void)id; (void)st; // no logs when Serial disabled
  });
}
