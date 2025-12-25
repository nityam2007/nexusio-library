/**
 * NexusHelper.h - Super Easy Node Setup
 * 
 * ONE-LINE node creation! No complicated setup needed.
 * 
 * Just pick your node type:
 * - NexusRoot    → Controller with storage (AmebaD recommended)
 * - NexusSubroot → Secondary controller, message forwarder
 * - NexusLeaf    → End device (buttons, relays, sensors)
 * 
 * Then add endpoints (buttons/relays) and you're done!
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_HELPER_H
#define NEXUS_HELPER_H

#include <Arduino.h>
#include "NexusIO.h"
#include "NexusButton.h"
#include "NexusRelay.h"
#include "NexusConfig.h"

// ============================================================================
// NEXUS ROOT NODE - Controller with Storage
// ============================================================================

/**
 * NexusRoot - Easy root node setup
 * 
 * Use this for your main controller (usually AmebaD AMB25)
 * 
 * Features:
 * - Automatic storage setup
 * - Serial command interface
 * - Device management
 * - Scene support
 */
class NexusRoot {
private:
  String ssid;
  String password;
  String fabricKey;
  bool initialized;
  
public:
  /**
   * Constructor
   */
  NexusRoot(const char* _ssid, const char* _pwd, const char* _key)
    : ssid(_ssid), password(_pwd), fabricKey(_key), initialized(false)
  {}
  
  /**
   * Initialize root node (call in setup())
   * 
   * That's it! One line and you have a working root controller.
   */
  bool begin() {
    if (initialized) return true;
    
    Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   NEXUS-IO Root Controller v1.4.0     ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.println();
    
    // Initialize NexusIO as ROOT
    Nexus.begin(ssid.c_str(), password.c_str(), fabricKey.c_str(), ROLE_ROOT);
    
    // Enable WiFi (required for root)
    Nexus.enableWiFi(true);
    
    // Enable BLE if available
    #if NEXUS_HAS_BLE
      Nexus.enableBLE(true);
      Serial.println("✅ BLE enabled");
    #else
      Serial.println("⚠️  BLE not available on this platform");
    #endif
    
    // Setup serial command handler
    setupCommands();
    
    Serial_printf("Node ID: %08lX\n", (unsigned long)Nexus.getNodeId());
    Serial.println("Role: ROOT");
    Serial.println();
    Serial.println("📍 Type HELP for commands");
    Serial.println();
    
    initialized = true;
    return true;
  }
  
  /**
   * Update (call in loop())
   */
  void update() {
    Nexus.loop();
    handleSerialCommands();
  }
  
  /**
   * Add button endpoint
   */
  void addButton(NexusButton* button, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_BUTTON, button->getConfig().pin);
    
    // Set callback to send messages
    button->onButtonCommand([endpointId](uint32_t node, uint8_t ep, ButtonCommand cmd) {
      Nexus.sendToggle(node, ep, CL_ONOFF);
    });
  }
  
  /**
   * Add relay endpoint
   */
  void addRelay(NexusRelay* relay, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_ONOFF, relay->getConfig().pin);
    
    // Set callback to report state changes
    relay->onRelayStateChange([endpointId](uint8_t pin, bool state) {
      Nexus.sendReport(endpointId, CL_ONOFF, "on", state ? 1 : 0);
    });
  }

private:
  void setupCommands() {
    // Message handlers
    Nexus.onGet([](const NexusMessage& msg) {
      Serial_printf("📥 GET from %08lX EP%d\n", 
                    (unsigned long)msg.path.nodeId, msg.path.endpoint);
    });
    
    Nexus.onSet([](const NexusMessage& msg) {
      Serial_printf("📥 SET from %08lX EP%d: %s=%d\n",
                    (unsigned long)msg.path.nodeId, msg.path.endpoint,
                    msg.attribute, msg.value.as<int>());
    });
    
    Nexus.onReport([](const NexusMessage& msg) {
      Serial_printf("📊 REPORT from %08lX EP%d: %s=%d\n",
                    (unsigned long)msg.path.nodeId, msg.path.endpoint,
                    msg.attribute, msg.value.as<int>());
    });
  }
  
  void handleSerialCommands() {
    if (!Serial.available()) return;
    
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    
    if (cmd == "HELP" || cmd == "help") {
      printHelp();
    } else if (cmd == "STATUS" || cmd == "status") {
      printStatus();
    } else if (cmd == "NODES" || cmd == "nodes") {
      printNodes();
    } else if (cmd.startsWith("SET ")) {
      handleSetCommand(cmd);
    } else if (cmd.startsWith("GET ")) {
      handleGetCommand(cmd);
    } else if (cmd.startsWith("TOGGLE ")) {
      handleToggleCommand(cmd);
    }
  }
  
  void handleSetCommand(const String& cmd) {
    // SET <nodeId> <ep> <value>
    // Example: SET 25C19001 1 on
    int idx1 = cmd.indexOf(' ', 4);
    int idx2 = cmd.indexOf(' ', idx1 + 1);
    
    if (idx1 > 0 && idx2 > 0) {
      uint32_t nodeId = strtoul(cmd.substring(4, idx1).c_str(), NULL, 16);
      int ep = cmd.substring(idx1 + 1, idx2).toInt();
      String value = cmd.substring(idx2 + 1);
      
      int val = (value == "on" || value == "1") ? 1 : 0;
      
      Serial_printf("📤 Sending SET to %08lX EP%d: on=%d\n", 
                    (unsigned long)nodeId, ep, val);
      Nexus.sendSet(nodeId, ep, CL_ONOFF, "on", val);
    }
  }
  
  void handleGetCommand(const String& cmd) {
    // GET <nodeId> <ep>
    int idx = cmd.indexOf(' ', 4);
    if (idx > 0) {
      uint32_t nodeId = strtoul(cmd.substring(4, idx).c_str(), NULL, 16);
      int ep = cmd.substring(idx + 1).toInt();
      
      Serial_printf("📤 Sending GET to %08lX EP%d\n", 
                    (unsigned long)nodeId, ep);
      Nexus.sendGet(nodeId, ep, CL_ONOFF, "on");
    }
  }
  
  void handleToggleCommand(const String& cmd) {
    // TOGGLE <nodeId> <ep>
    int idx = cmd.indexOf(' ', 7);
    if (idx > 0) {
      uint32_t nodeId = strtoul(cmd.substring(7, idx).c_str(), NULL, 16);
      int ep = cmd.substring(idx + 1).toInt();
      
      Serial_printf("📤 Sending TOGGLE to %08lX EP%d\n", 
                    (unsigned long)nodeId, ep);
      Nexus.sendToggle(nodeId, ep, CL_ONOFF);
    }
  }
  
  void printHelp() {
    Serial.println("\n╔════════════════════════════════════════╗");
    Serial.println("║         AVAILABLE COMMANDS             ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.println();
    Serial.println("STATUS              - Show node status");
    Serial.println("NODES               - List all nodes");
    Serial.println("SET <id> <ep> <val> - Set endpoint value");
    Serial.println("                      Example: SET 25C19001 1 on");
    Serial.println("GET <id> <ep>       - Get endpoint value");
    Serial.println("                      Example: GET 25C19001 1");
    Serial.println("TOGGLE <id> <ep>    - Toggle endpoint");
    Serial.println("                      Example: TOGGLE 25C19001 1");
    Serial.println("HELP                - Show this help");
    Serial.println();
  }
  
  void printStatus() {
    Serial.println("\n╔════════════════════════════════════════╗");
    Serial.println("║           NODE STATUS                  ║");
    Serial.println("╚════════════════════════════════════════╝");
    Serial.println();
    Serial_printf("Node ID: %08lX\n", (unsigned long)Nexus.getNodeId());
    Serial.println("Role: ROOT");
    Serial_printf("WiFi: %s\n", WiFi.status() == WL_CONNECTED ? "✅ Connected" : "❌ Disconnected");
    Serial.println();
  }
  
  void printNodes() {
    Serial.println("📍 Network nodes:");
    Serial.println("(Feature coming soon - check storage)");
  }
};

// ============================================================================
// NEXUS SUBROOT NODE - Secondary Controller
// ============================================================================

/**
 * NexusSubroot - Easy subroot node setup
 * 
 * Use this for secondary controllers that forward messages
 */
class NexusSubroot {
private:
  String ssid, password, fabricKey;
  bool initialized;
  
public:
  NexusSubroot(const char* _ssid, const char* _pwd, const char* _key)
    : ssid(_ssid), password(_pwd), fabricKey(_key), initialized(false)
  {}
  
  bool begin() {
    if (initialized) return true;
    
    Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   NEXUS-IO Subroot Node v1.4.0        ║");
    Serial.println("╚════════════════════════════════════════╝\n");
    
    Nexus.begin(ssid.c_str(), password.c_str(), fabricKey.c_str(), ROLE_SUBROOT);
    Nexus.enableWiFi(true);
    
    #if NEXUS_HAS_BLE
      Nexus.enableBLE(true);
    #endif
    
    Serial_printf("Node ID: %08lX\n", (unsigned long)Nexus.getNodeId());
    Serial.println("Role: SUBROOT\n");
    
    initialized = true;
    return true;
  }
  
  void update() {
    Nexus.loop();
  }
  
  void addButton(NexusButton* button, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_BUTTON, button->getConfig().pin);
    button->onButtonCommand([endpointId](uint32_t node, uint8_t ep, ButtonCommand cmd) {
      Nexus.sendToggle(node, ep, CL_ONOFF);
    });
  }
  
  void addRelay(NexusRelay* relay, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_ONOFF, relay->getConfig().pin);
    relay->onRelayStateChange([endpointId](uint8_t pin, bool state) {
      Nexus.sendReport(endpointId, CL_ONOFF, "on", state ? 1 : 0);
    });
  }
};

// ============================================================================
// NEXUS LEAF NODE - End Device
// ============================================================================

/**
 * NexusLeaf - Easy leaf node setup
 * 
 * Use this for end devices (buttons, relays, sensors)
 * Most common node type!
 */
class NexusLeaf {
private:
  String ssid, password, fabricKey;
  bool initialized;
  
public:
  NexusLeaf(const char* _ssid, const char* _pwd, const char* _key)
    : ssid(_ssid), password(_pwd), fabricKey(_key), initialized(false)
  {}
  
  /**
   * Initialize leaf node - ONE LINE!
   */
  bool begin() {
    if (initialized) return true;
    
    Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   NEXUS-IO Leaf Node v1.4.0           ║");
    Serial.println("╚════════════════════════════════════════╝\n");
    
    Nexus.begin(ssid.c_str(), password.c_str(), fabricKey.c_str(), ROLE_LEAF);
    Nexus.enableWiFi(true);
    Nexus.enableBLE(false);  // Leaf nodes usually don't need BLE
    
    Serial_printf("Node ID: %08lX\n", (unsigned long)Nexus.getNodeId());
    Serial.println("Role: LEAF\n");
    
    initialized = true;
    return true;
  }
  
  /**
   * Update (call in loop())
   */
  void update() {
    Nexus.loop();
  }
  
  /**
   * Add button endpoint - ONE LINE!
   */
  void addButton(NexusButton* button, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_BUTTON, button->getConfig().pin);
    
    // Auto-setup: send toggle on button press
    button->onButtonCommand([endpointId](uint32_t node, uint8_t ep, ButtonCommand cmd) {
      Serial_printf("🔘 Button %d → %08lX EP%d\n", endpointId, (unsigned long)node, ep);
      Nexus.sendToggle(node, ep, CL_ONOFF);
    });
    
    Serial_printf("✅ Button %d on GPIO %d configured\n", endpointId, button->getConfig().pin);
  }
  
  /**
   * Add relay endpoint - ONE LINE!
   */
  void addRelay(NexusRelay* relay, uint8_t endpointId) {
    Nexus.addEndpoint(endpointId, CL_ONOFF, relay->getConfig().pin);
    
    // Auto-setup: handle SET commands
    Nexus.onSet([relay, endpointId](const NexusMessage& msg) {
      if (msg.path.endpoint == endpointId) {
        int val = msg.value.as<int>();
        Serial_printf("📥 SET EP%d: %s=%d\n", endpointId, msg.attribute, val);
        
        if (strcmp(msg.attribute, "on") == 0) {
          relay->setState(val != 0);
        } else if (strcmp(msg.attribute, "brightness") == 0) {
          relay->setBrightness(val);
        }
      }
    });
    
    // Auto-setup: handle TOGGLE commands
    Nexus.onToggle([relay, endpointId](const NexusMessage& msg) {
      if (msg.path.endpoint == endpointId) {
        Serial_printf("📥 TOGGLE EP%d\n", endpointId);
        relay->toggle();
      }
    });
    
    // Auto-setup: report state changes
    relay->onRelayStateChange([endpointId](uint8_t pin, bool state) {
      Serial_printf("📊 Relay %d: %s\n", endpointId, state ? "ON" : "OFF");
      Nexus.sendReport(endpointId, CL_ONOFF, "on", state ? 1 : 0);
    });
    
    Serial_printf("✅ Relay %d on GPIO %d configured\n", endpointId, relay->getConfig().pin);
  }
};

#endif // NEXUS_HELPER_H
