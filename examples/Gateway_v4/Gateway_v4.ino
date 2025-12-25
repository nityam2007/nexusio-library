/**
 * Gateway_v4.ino - Simple Gateway (TCP + UDP Mesh)
 * 
 * ╔═══════════════════════════════════════════════════════════════╗
 * ║              NEXUS-IO V2 - Gateway Controller                ║
 * ╚═══════════════════════════════════════════════════════════════╝
 * 
 * Purpose:
 * - Provides TCP interface for mobile app to control all devices
 * - Relays commands to devices via UDP mesh
 * - Tracks known devices on the network
 * 
 * TCP Commands (from mobile app):
 *   PING                      → {"ok":true,"msg":"PONG"}
 *   STATUS                    → Gateway info
 *   NODES                     → List known devices
 *   SET <node> <ep> <val>     → Send SET to device
 *   TOGGLE <node> <ep>        → Send TOGGLE to device
 *   GET <node> <ep>           → Send GET to device
 * 
 * Serial Commands:
 *   HELP        → Show commands
 *   STATUS      → Gateway info
 *   NODES       → List devices
 *   IP          → Network info
 *   REBOOT      → Restart gateway
 * 
 * Compatible with: ESP32, ESP8266, AMB25/26
 * Version: 2.0.0
 */

#define NEXUS_DEBUG 0
#include <NexusIO.h>

#if defined(NEXUS_ESP8266)
  #include <ESP8266WiFi.h>
#else
  #include <WiFi.h>
#endif

// ═══════════════════════════════════════════════════════════════
// CONFIGURATION
// ═══════════════════════════════════════════════════════════════

const char* WIFI_SSID     = "Nityam";
const char* WIFI_PASSWORD = "Safe@123";
const char* FABRIC_KEY    = "my-secure-network-key-12345";
const char* NODE_NAME     = "gateway";

// TCP Server port
const uint16_t TCP_PORT = 8088;

// ═══════════════════════════════════════════════════════════════
// KNOWN DEVICES TRACKING
// ═══════════════════════════════════════════════════════════════

struct KnownDevice {
  NexusNodeId nodeId;
  String name;
  IPAddress ip;
  uint32_t lastSeen;
  bool active;
};

KnownDevice devices[16];
uint8_t deviceCount = 0;

// TCP Server
WiFiServer* tcpServer = nullptr;

// ═══════════════════════════════════════════════════════════════
// FORWARD DECLARATIONS
// ═══════════════════════════════════════════════════════════════

void handleTcpClient();
void handleCommand(WiFiClient& client, const String& cmd);
void respondJson(WiFiClient& client, const String& json);
bool addOrUpdateDevice(const NexusNodeId& id, const String& name, IPAddress ip);
KnownDevice* findDevice(const String& idOrName);
String nodesJson();
bool parseOnOff(const String& s, int& out);
void handleSerialCommands();
void processSerialCommand(String cmd);
void printHelp();
void printStatus();
void printNodes();

// ═══════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  
  Serial.println("\n\n");
  Serial.println("╔═══════════════════════════════════════════╗");
  Serial.println("║     NEXUS-IO V2 Gateway                  ║");
  Serial.println("╚═══════════════════════════════════════════╝");
  Serial.println();
  
  // Initialize Nexus
  if (!Nexus.begin(WIFI_SSID, WIFI_PASSWORD, FABRIC_KEY, ROLE_SUBROOT)) {
    Serial.println("❌ Nexus init failed!");
    return;
  }
  
  Nexus.setNodeName(NODE_NAME);
  
  // Setup mesh handlers
  Nexus.onHello([](const NexusMessage& msg) {
    addOrUpdateDevice(msg.src, msg.nodeName, IPAddress());
    Serial_printf("[Mesh] Device online: %s", msg.src.toString().c_str());
    if (msg.nodeName.length() > 0) {
      Serial_printf(" (%s)", msg.nodeName.c_str());
    }
    Serial.println();
  });
  
  Nexus.onReport([](const NexusMessage& msg) {
    addOrUpdateDevice(msg.src, "", IPAddress());
    Serial_printf("[Mesh] Report from %s EP%d: val=%d\n",
                  msg.src.toString().c_str(), msg.path.endpoint.id, msg._intValue);
  });
  
  // Start TCP server
  tcpServer = new WiFiServer(TCP_PORT);
  tcpServer->begin();
  
  Serial.println();
  Serial.println("✅ Gateway ready!");
  Serial.println("═════════════════════════════════════════════");
  printHelp();
}

// ═══════════════════════════════════════════════════════════════
// MAIN LOOP
// ═══════════════════════════════════════════════════════════════

void loop() {
  Nexus.loop();
  handleTcpClient();
  handleSerialCommands();
  
  // Cleanup stale devices (not seen in 5 minutes)
  static uint32_t lastCleanup = 0;
  if (millis() - lastCleanup > 60000) {
    for (int i = 0; i < deviceCount; i++) {
      if (devices[i].active && (millis() - devices[i].lastSeen > 300000)) {
        devices[i].active = false;
      }
    }
    lastCleanup = millis();
  }
}

// ═══════════════════════════════════════════════════════════════
// TCP SERVER
// ═══════════════════════════════════════════════════════════════

void handleTcpClient() {
  if (!tcpServer) return;
  
  WiFiClient client = tcpServer->available();
  if (!client) return;
  
  String line;
  uint32_t start = millis();
  while (client.connected() && millis() - start < 500 && line.length() < 256) {
    if (client.available()) {
      char c = client.read();
      if (c == '\n') break;
      if (c != '\r') line += c;
    } else {
      delay(1);
    }
  }
  
  line.trim();
  if (line.length() > 0) {
    Serial_printf("[TCP] %s\n", line.c_str());
    handleCommand(client, line);
  }
  
  client.stop();
}

void handleCommand(WiFiClient& client, const String& cmd) {
  String line = cmd;
  line.toUpperCase();
  
  if (line == "PING") {
    respondJson(client, "{\"ok\":true,\"msg\":\"PONG\"}");
    
  } else if (line == "STATUS") {
    char buf[256];
    snprintf(buf, sizeof(buf), 
      "{\"ok\":true,\"data\":{\"ip\":\"%s\",\"id\":\"%s\",\"name\":\"%s\",\"devices\":%d}}",
      Nexus.getTransport().getLocalIP().c_str(),
      Nexus.getNodeId().toString().c_str(),
      Nexus.getNodeName().c_str(),
      deviceCount);
    respondJson(client, String(buf));
    
  } else if (line == "NODES") {
    respondJson(client, nodesJson());
    
  } else if (line.startsWith("SET ")) {
    int s1 = line.indexOf(' ');
    int s2 = line.indexOf(' ', s1 + 1);
    int s3 = line.indexOf(' ', s2 + 1);
    
    if (s1 > 0 && s2 > 0 && s3 > 0) {
      String nodeStr = cmd.substring(s1 + 1, s2);
      int ep = line.substring(s2 + 1, s3).toInt();
      String valStr = line.substring(s3 + 1);
      
      int val = 0;
      if (!parseOnOff(valStr, val)) {
        respondJson(client, "{\"ok\":false,\"msg\":\"invalid value\"}");
        return;
      }
      
      KnownDevice* dev = findDevice(nodeStr);
      NexusNodeId targetId;
      
      if (dev && dev->active) {
        targetId = dev->nodeId;
      } else {
        targetId = NexusNodeId::fromString(nodeStr);
      }
      
      if (targetId.isValid()) {
        bool ok = Nexus.sendSet(targetId, ep, CL_ONOFF, "on", val);
        respondJson(client, ok ? "{\"ok\":true}" : "{\"ok\":false,\"msg\":\"send failed\"}");
      } else {
        respondJson(client, "{\"ok\":false,\"msg\":\"unknown device\"}");
      }
    } else {
      respondJson(client, "{\"ok\":false,\"msg\":\"usage: SET <node> <ep> <val>\"}");
    }
    
  } else if (line.startsWith("TOGGLE ")) {
    int s1 = line.indexOf(' ');
    int s2 = line.indexOf(' ', s1 + 1);
    
    if (s1 > 0 && s2 > 0) {
      String nodeStr = cmd.substring(s1 + 1, s2);
      int ep = line.substring(s2 + 1).toInt();
      
      KnownDevice* dev = findDevice(nodeStr);
      NexusNodeId targetId;
      
      if (dev && dev->active) {
        targetId = dev->nodeId;
      } else {
        targetId = NexusNodeId::fromString(nodeStr);
      }
      
      if (targetId.isValid()) {
        bool ok = Nexus.sendToggle(targetId, ep, CL_ONOFF);
        respondJson(client, ok ? "{\"ok\":true}" : "{\"ok\":false,\"msg\":\"send failed\"}");
      } else {
        respondJson(client, "{\"ok\":false,\"msg\":\"unknown device\"}");
      }
    } else {
      respondJson(client, "{\"ok\":false,\"msg\":\"usage: TOGGLE <node> <ep>\"}");
    }
    
  } else if (line.startsWith("GET ")) {
    int s1 = line.indexOf(' ');
    int s2 = line.indexOf(' ', s1 + 1);
    
    if (s1 > 0 && s2 > 0) {
      String nodeStr = cmd.substring(s1 + 1, s2);
      int ep = line.substring(s2 + 1).toInt();
      
      KnownDevice* dev = findDevice(nodeStr);
      NexusNodeId targetId;
      
      if (dev && dev->active) {
        targetId = dev->nodeId;
      } else {
        targetId = NexusNodeId::fromString(nodeStr);
      }
      
      if (targetId.isValid()) {
        bool ok = Nexus.sendGet(targetId, ep, CL_ONOFF, "on");
        respondJson(client, ok ? "{\"ok\":true,\"msg\":\"request sent\"}" : "{\"ok\":false}");
      } else {
        respondJson(client, "{\"ok\":false,\"msg\":\"unknown device\"}");
      }
    } else {
      respondJson(client, "{\"ok\":false,\"msg\":\"usage: GET <node> <ep>\"}");
    }
    
  } else if (line == "HELP") {
    respondJson(client, "{\"ok\":true,\"msg\":\"PING,STATUS,NODES,SET <node> <ep> <val>,TOGGLE <node> <ep>,GET <node> <ep>\"}");
    
  } else {
    respondJson(client, "{\"ok\":false,\"msg\":\"unknown command\"}");
  }
}

void respondJson(WiFiClient& client, const String& json) {
  client.print(json);
  client.print("\n");
}

// ═══════════════════════════════════════════════════════════════
// DEVICE TRACKING
// ═══════════════════════════════════════════════════════════════

bool addOrUpdateDevice(const NexusNodeId& id, const String& name, IPAddress ip) {
  for (int i = 0; i < deviceCount; i++) {
    if (devices[i].nodeId == id) {
      devices[i].lastSeen = millis();
      devices[i].active = true;
      if (name.length() > 0) devices[i].name = name;
      if (ip != IPAddress()) devices[i].ip = ip;
      return true;
    }
  }
  
  if (deviceCount < 16) {
    devices[deviceCount].nodeId = id;
    devices[deviceCount].name = name;
    devices[deviceCount].ip = ip;
    devices[deviceCount].lastSeen = millis();
    devices[deviceCount].active = true;
    deviceCount++;
    return true;
  }
  
  return false;
}

KnownDevice* findDevice(const String& idOrName) {
  for (int i = 0; i < deviceCount; i++) {
    if (devices[i].active) {
      if (devices[i].nodeId.toString().equalsIgnoreCase(idOrName) ||
          devices[i].name.equalsIgnoreCase(idOrName)) {
        return &devices[i];
      }
    }
  }
  return nullptr;
}

String nodesJson() {
  String json = "{\"ok\":true,\"data\":[";
  bool first = true;
  
  for (int i = 0; i < deviceCount; i++) {
    if (!first) json += ",";
    first = false;
    
    json += "{\"id\":\"" + devices[i].nodeId.toString() + "\"";
    json += ",\"online\":" + String(devices[i].active ? "true" : "false");
    if (devices[i].name.length() > 0) {
      json += ",\"name\":\"" + devices[i].name + "\"";
    }
    json += "}";
  }
  
  json += "]}";
  return json;
}

bool parseOnOff(const String& s, int& out) {
  String v = s;
  v.trim();
  if (v.equalsIgnoreCase("ON") || v.equalsIgnoreCase("TRUE")) { out = 1; return true; }
  if (v.equalsIgnoreCase("OFF") || v.equalsIgnoreCase("FALSE")) { out = 0; return true; }
  bool num = true;
  for (size_t i = 0; i < v.length(); i++) {
    if (v[i] < '0' || v[i] > '9') { num = false; break; }
  }
  if (num && v.length() > 0) {
    out = (v.toInt() != 0) ? 1 : 0;
    return true;
  }
  return false;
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
  String cmdUpper = cmd;
  cmdUpper.toUpperCase();
  
  Serial.println();
  Serial_printf("> %s\n", cmd.c_str());
  
  if (cmdUpper == "HELP" || cmdUpper == "?") {
    printHelp();
  }
  else if (cmdUpper == "STATUS" || cmdUpper == "S") {
    printStatus();
  }
  else if (cmdUpper == "NODES" || cmdUpper == "N") {
    printNodes();
  }
  else if (cmdUpper == "IP" || cmdUpper == "NET") {
    Serial.println("─── Network Info ───");
    Serial_printf("  IP Address: %s\n", Nexus.getTransport().getLocalIP().c_str());
    Serial_printf("  Node ID:    %s\n", Nexus.getNodeId().toString().c_str());
    Serial_printf("  Node Name:  %s\n", Nexus.getNodeName().c_str());
    Serial_printf("  TCP Port:   %d\n", TCP_PORT);
    Serial_printf("  UDP Port:   %d\n", NEXUS_UDP_PORT);
  }
  else if (cmdUpper.startsWith("SET ")) {
    // SET <node> <ep> <val>
    int s1 = cmdUpper.indexOf(' ');
    int s2 = cmdUpper.indexOf(' ', s1 + 1);
    int s3 = cmdUpper.indexOf(' ', s2 + 1);
    
    if (s1 > 0 && s2 > 0 && s3 > 0) {
      String nodeStr = cmd.substring(s1 + 1, s2);
      int ep = cmdUpper.substring(s2 + 1, s3).toInt();
      String valStr = cmdUpper.substring(s3 + 1);
      
      int val = 0;
      if (!parseOnOff(valStr, val)) {
        Serial.println("Invalid value (use ON/OFF or 0/1)");
        return;
      }
      
      KnownDevice* dev = findDevice(nodeStr);
      NexusNodeId targetId;
      
      if (dev && dev->active) {
        targetId = dev->nodeId;
      } else {
        targetId = NexusNodeId::fromString(nodeStr);
      }
      
      if (targetId.isValid()) {
        bool ok = Nexus.sendSet(targetId, ep, CL_ONOFF, "on", val);
        Serial_printf("SET %s EP%d=%d: %s\n", targetId.toString().c_str(), ep, val, ok ? "OK" : "FAILED");
      } else {
        Serial.println("Unknown device");
      }
    } else {
      Serial.println("Usage: SET <node> <ep> <val>");
    }
  }
  else if (cmdUpper.startsWith("TOGGLE ") || cmdUpper.startsWith("T ")) {
    // TOGGLE <node> <ep>
    int s1 = cmdUpper.indexOf(' ');
    int s2 = cmdUpper.indexOf(' ', s1 + 1);
    
    if (s1 > 0 && s2 > 0) {
      String nodeStr = cmd.substring(s1 + 1, s2);
      int ep = cmdUpper.substring(s2 + 1).toInt();
      
      KnownDevice* dev = findDevice(nodeStr);
      NexusNodeId targetId;
      
      if (dev && dev->active) {
        targetId = dev->nodeId;
      } else {
        targetId = NexusNodeId::fromString(nodeStr);
      }
      
      if (targetId.isValid()) {
        bool ok = Nexus.sendToggle(targetId, ep, CL_ONOFF);
        Serial_printf("TOGGLE %s EP%d: %s\n", targetId.toString().c_str(), ep, ok ? "OK" : "FAILED");
      } else {
        Serial.println("Unknown device");
      }
    } else {
      Serial.println("Usage: TOGGLE <node> <ep>");
    }
  }
  else if (cmdUpper == "ANNOUNCE" || cmdUpper == "A") {
    Nexus.announce();
    Serial.println("Announced on mesh");
  }
  else if (cmdUpper == "REBOOT" || cmdUpper == "RESTART") {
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
  Serial.println("║        GATEWAY CONSOLE COMMANDS             ║");
  Serial.println("╠═════════════════════════════════════════════╣");
  Serial.println("║  DEVICE CONTROL:                            ║");
  Serial.println("║    SET <node> <ep> <val> - Set device relay ║");
  Serial.println("║    TOGGLE <node> <ep>    - Toggle relay     ║");
  Serial.println("║                                             ║");
  Serial.println("║  INFO:                                      ║");
  Serial.println("║    NODES      - List known devices          ║");
  Serial.println("║    STATUS     - Gateway status              ║");
  Serial.println("║    IP / NET   - Show network info           ║");
  Serial.println("║                                             ║");
  Serial.println("║  MESH:                                      ║");
  Serial.println("║    ANNOUNCE   - Announce gateway on mesh    ║");
  Serial.println("║                                             ║");
  Serial.println("║  SYSTEM:                                    ║");
  Serial.println("║    HELP       - Show this help              ║");
  Serial.println("║    REBOOT     - Restart gateway             ║");
  Serial.println("╚═════════════════════════════════════════════╝");
  Serial.println();
}

void printStatus() {
  Serial.println();
  Serial.println("─── Gateway Status ───");
  Serial_printf("  IP:       %s\n", Nexus.getTransport().getLocalIP().c_str());
  Serial_printf("  Node ID:  %s\n", Nexus.getNodeId().toString().c_str());
  Serial_printf("  Name:     %s\n", Nexus.getNodeName().c_str());
  Serial_printf("  Devices:  %d tracked\n", deviceCount);
  Serial_printf("  Uptime:   %lu sec\n", millis() / 1000);
  Serial.println("───────────────────────");
}

void printNodes() {
  Serial.println();
  Serial.println("─── Known Devices ───");
  if (deviceCount == 0) {
    Serial.println("  (no devices discovered)");
  } else {
    for (int i = 0; i < deviceCount; i++) {
      Serial_printf("  [%d] %s", i + 1, devices[i].nodeId.toString().c_str());
      if (devices[i].name.length() > 0) {
        Serial_printf(" (%s)", devices[i].name.c_str());
      }
      Serial_printf(" - %s\n", devices[i].active ? "ONLINE" : "offline");
    }
  }
  Serial.println("─────────────────────");
}
