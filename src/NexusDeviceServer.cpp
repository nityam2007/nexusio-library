/**
 * NexusDeviceServer.cpp - Tiny TCP line server for direct-to-device control
 */

#include "NexusDeviceServer.h"
#include "NexusIO.h"

#if defined(NEXUS_ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(NEXUS_ESP32) || defined(NEXUS_AMB25)
  #include <WiFi.h>
#endif

NexusDeviceServer::NexusDeviceServer(uint16_t port)
  : _server(nullptr), _port(port), _reportingPtr(nullptr), _reportingShadow(true),
    _hbMs(30000), _lastHb(0), _onSet(nullptr), _onToggle(nullptr), _onGet(nullptr), _onCustom(nullptr) {}

bool NexusDeviceServer::begin(bool* reportingPtr, uint32_t heartbeatSeconds) {
  _reportingPtr = reportingPtr;
  if (_reportingPtr) _reportingShadow = *_reportingPtr;
  setHeartbeatSeconds(heartbeatSeconds);

  if (_server) return true;
  _server = new WiFiServer(_port);
  _server->begin();
  Serial_printf("Device TCP server on %s:%u\n", Nexus.getTransport().getLocalIP().c_str(), _port);
  return true;
}

void NexusDeviceServer::setHandlers(SetHandler onSet, ToggleHandler onToggle, GetHandler onGet) {
  _onSet = onSet; _onToggle = onToggle; _onGet = onGet;
}

void NexusDeviceServer::setCustomHandler(CustomHandler onCustom) {
  _onCustom = onCustom;
}

bool NexusDeviceServer::isReportingEnabled() const {
  return _reportingPtr ? *_reportingPtr : _reportingShadow;
}

uint32_t NexusDeviceServer::getHeartbeatSeconds() const { return _hbMs / 1000; }
void NexusDeviceServer::setHeartbeatSeconds(uint32_t sec) { _hbMs = sec * 1000UL; }

void NexusDeviceServer::loop() {
  handleClient();
  if (_hbMs > 0 && (millis() - _lastHb) >= _hbMs) {
    _lastHb = millis();
    // Lightweight presence signal. Announce keeps peers aware without spamming endpoint state.
    Nexus.announce();
  }
}

bool NexusDeviceServer::parseOnOff(const String& s, int& out) {
  String v = s; v.trim();
  if (v.equalsIgnoreCase("ON")||v.equalsIgnoreCase("TRUE")) { out=1; return true; }
  if (v.equalsIgnoreCase("OFF")||v.equalsIgnoreCase("FALSE")) { out=0; return true; }
  bool num=true; for (size_t i=0;i<v.length();i++){ if (v[i]<'0'||v[i]>'9'){ num=false; break; } }
  if (num) { out = (v.toInt()!=0)?1:0; return true; }
  return false;
}

bool NexusDeviceServer::isSelfNode(const String& node) {
  return node.equalsIgnoreCase(Nexus.getNodeId().toString()) || node.equalsIgnoreCase(Nexus.getNodeName());
}

void NexusDeviceServer::handleClient() {
  if (!_server) return;
  WiFiClient client = _server->available();
  if (!client) return;

  // Read one line, handling CR/LF properly
  String line;
  uint32_t start = millis();
  while (client.connected() && (millis() - start) < 500 && line.length() < 220) {
    if (client.available()) {
      char c = (char)client.read();
      if (c == '\n') {
        break;
      } else if (c == '\r') {
        // peek next; if LF, consume it; otherwise just break
        continue;
      } else {
        line += c;
      }
    } else {
      delay(1);
    }
  }

  line.trim();
  if (line.length() == 0) {
    respondLine(client, "{\"ok\":false,\"msg\":\"empty\"}");
    client.stop();
    return;
  }

  // Debug: mirror TCP command to Serial
  Serial_printf("[TCP] %s\n", line.c_str());

  if (line.equalsIgnoreCase("PING")) {
    respondLine(client, "{\"ok\":true,\"msg\":\"PONG\"}");
  } else if (line.equalsIgnoreCase("STATUS")) {
    String ip = Nexus.getTransport().getLocalIP();
    String id = Nexus.getNodeId().toString();
    String name = Nexus.getNodeName();
    char buf[192];
    snprintf(buf, sizeof(buf), "{\"ok\":true,\"data\":{\"ip\":\"%s\",\"id\":\"%s\",\"name\":\"%s\"}}", ip.c_str(), id.c_str(), name.c_str());
    respondLine(client, String(buf));
  } else if (line.equalsIgnoreCase("NODES")) {
    String id = Nexus.getNodeId().toString();
    String name = Nexus.getNodeName();
    String j = String("{\"ok\":true,\"data\":[{\"id\":\"") + id + "\",\"online\":true,\"name\":\"" + name + "\"}]}";
    respondLine(client, j);
  } else if (line.startsWith("REPORTING ")) {
    int s1 = line.indexOf(' ');
    String v = line.substring(s1+1);
    bool on = v.equalsIgnoreCase("ON") || v.equalsIgnoreCase("TRUE") || v == "1";
    _reportingShadow = on; if (_reportingPtr) *_reportingPtr = on;
    respondLine(client, on?"{\"ok\":true,\"msg\":\"reporting=ON\"}":"{\"ok\":true,\"msg\":\"reporting=OFF\"}");
    Serial_printf("[TCP] REPORTING -> %s\n", on?"ON":"OFF");
  } else if (line.startsWith("HEARTBEAT ")) {
    int s1 = line.indexOf(' ');
    uint32_t sec = (uint32_t) line.substring(s1+1).toInt();
    setHeartbeatSeconds(sec);
    respondLine(client, String("{\"ok\":true,\"msg\":\"heartbeat= ") + sec + "s\"}");
    Serial_printf("[TCP] HEARTBEAT -> %lus\n", (unsigned long)sec);
  } else if (line.equalsIgnoreCase("RELAYS")) {
    // Enumerate endpoints 1..16 via onGet and return current states
    String json = "{\"ok\":true,\"data\":[";
    bool first = true;
    if (_onGet) {
      for (uint8_t ep = 1; ep <= 16; ++ep) {
        int val = 0;
        if (_onGet(ep, val)) {
          if (!first) json += ","; else first = false;
          json += "{\"ep\":" + String(ep) + ",\"value\":" + String(val ? 1 : 0) + ",\"state\":\"" + String(val ? "ON" : "OFF") + "\"}";
        }
      }
    }
    json += "]}";
    respondLine(client, json);
    Serial_printf("[TCP] RELAYS\n");
  } else if (line.startsWith("SET ")) {
    int s1=line.indexOf(' '); int s2=line.indexOf(' ', s1+1);
    if (s1>0 && s2>0) {
      String a = line.substring(s1+1, s2);
      int s3 = line.indexOf(' ', s2+1);
      if (s3<0) {
        int ep = a.toInt(); String v = line.substring(s2+1); int parsed;
        if (!parseOnOff(v, parsed)) {
          respondLine(client, "{\"ok\":false,\"msg\":\"invalid value\"}");
        } else {
          bool ok = _onSet ? _onSet((uint8_t)ep, parsed) : false;
          int cur = parsed;
          if (_onGet) { int tmp=0; if (_onGet((uint8_t)ep, tmp)) cur = tmp; }
          char buf[160];
          snprintf(buf, sizeof(buf),
                   "{\"ok\":%s,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                   ok?"true":"false", ep, cur, cur?"ON":"OFF");
          respondLine(client, String(buf));
          Serial_printf("[TCP] SET ep=%d val=%d -> %s\n", ep, parsed, ok?"OK":"FAIL");
        }
      } else {
        String node=a; int ep = line.substring(s2+1, s3).toInt(); String v=line.substring(s3+1); int parsed;
        if (!isSelfNode(node)) {
          respondLine(client, "{\"ok\":false,\"msg\":\"invalid node\"}");
        } else if (!parseOnOff(v, parsed)) {
          respondLine(client, "{\"ok\":false,\"msg\":\"invalid value\"}");
        } else {
          bool ok = _onSet ? _onSet((uint8_t)ep, parsed) : false;
          int cur = parsed;
          if (_onGet) { int tmp=0; if (_onGet((uint8_t)ep, tmp)) cur = tmp; }
          char buf[192];
          snprintf(buf, sizeof(buf),
                   "{\"ok\":%s,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                   ok?"true":"false", ep, cur, cur?"ON":"OFF");
          respondLine(client, String(buf));
          Serial_printf("[TCP] SET node=%s ep=%d val=%d -> %s\n", node.c_str(), ep, parsed, ok?"OK":"FAIL");
        }
      }
    } else {
      respondLine(client, "{\"ok\":false,\"msg\":\"usage: SET <ep> <val>\"}");
    }
  } else if (line.startsWith("TOGGLE ")) {
    int s1=line.indexOf(' '); int s2=line.indexOf(' ', s1+1);
    if (s1>0) {
      if (s2<0) {
        int ep = line.substring(s1+1).toInt();
        bool ok = _onToggle ? _onToggle((uint8_t)ep) : false;
        int cur = 0; if (_onGet) { int tmp=0; if (_onGet((uint8_t)ep, tmp)) cur = tmp; }
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "{\"ok\":%s,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                 ok?"true":"false", ep, cur, cur?"ON":"OFF");
        respondLine(client, String(buf));
        Serial_printf("[TCP] TOGGLE ep=%d -> %s\n", ep, ok?"OK":"FAIL");
      } else {
        String node = line.substring(s1+1, s2); int ep = line.substring(s2+1).toInt();
        if (!isSelfNode(node)) {
          respondLine(client, "{\"ok\":false,\"msg\":\"invalid node\"}");
        } else {
          bool ok = _onToggle ? _onToggle((uint8_t)ep) : false;
          int cur = 0; if (_onGet) { int tmp=0; if (_onGet((uint8_t)ep, tmp)) cur = tmp; }
          char buf[192];
          snprintf(buf, sizeof(buf),
                   "{\"ok\":%s,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                   ok?"true":"false", ep, cur, cur?"ON":"OFF");
          respondLine(client, String(buf));
          Serial_printf("[TCP] TOGGLE node=%s ep=%d -> %s\n", node.c_str(), ep, ok?"OK":"FAIL");
        }
      }
    } else {
      respondLine(client, "{\"ok\":false,\"msg\":\"usage: TOGGLE <ep>\"}");
    }
  } else if (line.startsWith("GET ")) {
    int s1=line.indexOf(' '); int s2=line.indexOf(' ', s1+1);
    if (s1>0) {
      if (s2<0) {
        int ep = line.substring(s1+1).toInt(); int out=0; bool ok = _onGet ? _onGet((uint8_t)ep, out) : false;
        if (!ok) {
          respondLine(client, "{\"ok\":false,\"msg\":\"get failed\"}");
        } else {
          char buf[160];
          snprintf(buf, sizeof(buf),
                   "{\"ok\":true,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                   ep, out, out?"ON":"OFF");
          respondLine(client, String(buf));
        }
        Serial_printf("[TCP] GET ep=%d -> %s\n", ep, ok?"OK":"FAIL");
      } else {
        String node = line.substring(s1+1, s2); int ep = line.substring(s2+1).toInt(); int out=0;
        if (!isSelfNode(node)) {
          respondLine(client, "{\"ok\":false,\"msg\":\"invalid node\"}");
        } else {
          bool ok = _onGet ? _onGet((uint8_t)ep, out) : false;
          if (!ok) {
            respondLine(client, "{\"ok\":false,\"msg\":\"get failed\"}");
          } else {
            char buf[192];
            snprintf(buf, sizeof(buf),
                     "{\"ok\":true,\"data\":{\"ep\":%d,\"value\":%d,\"state\":\"%s\"}}",
                     ep, out, out?"ON":"OFF");
            respondLine(client, String(buf));
          }
          Serial_printf("[TCP] GET node=%s ep=%d -> %s\n", node.c_str(), ep, ok?"OK":"FAIL");
        }
      }
    } else {
      respondLine(client, "{\"ok\":false,\"msg\":\"usage: GET <ep>\"}");
    }
  } else if (line.equalsIgnoreCase("HELP")) {
    respondLine(client, "{\"ok\":true,\"msg\":\"PING,NODES,STATUS,RELAYS,SET,TOGGLE,GET,REPORTING <ON|OFF>,HEARTBEAT <sec>\"}");
    Serial_printf("[TCP] HELP\n");
  } else {
    // Allow a custom handler to process extra commands (e.g., WIFI.* provisioning)
    bool handled = false;
    String outJson;
    if (_onCustom) {
      handled = _onCustom(line, outJson);
    }
    if (handled && outJson.length()) {
      respondLine(client, outJson);
    } else {
      respondLine(client, "{\"ok\":false,\"msg\":\"unknown command\"}");
      Serial_printf("[TCP] unknown command\n");
    }
  }

  client.stop();
}

void NexusDeviceServer::respondLine(WiFiClient& client, const String& json) {
  client.print(json); client.print("\n");
}
