/**
 * NexusIO.cpp - Simplified Core Implementation (TCP + UDP Mesh)
 * 
 * Version: 2.0.0
 */

#include "NexusIO.h"
#include <ArduinoJson.h>

// Global instance
NexusIO Nexus;

NexusIO::NexusIO() 
  : _nodeId(), 
    _role(ROLE_LEAF), 
    _fabricKey(""),
    _msgIdCounter(0), 
    _lastHeartbeat(0),
    _transport(),
    _endpointCount(0)
{
  for (int i = 0; i < 12; i++) {
    _handlers[i] = nullptr;
  }
}

bool NexusIO::begin(const char* ssid, const char* password, NexusRole role) {
  return begin(ssid, password, "", role);
}

bool NexusIO::begin(const char* ssid, const char* password, const char* fabricKey, NexusRole role) {
  _role = role;
  _fabricKey = String(fabricKey);
  
  Serial.println();
  Serial.println("╔════════════════════════════════════════╗");
  Serial.println("║   NEXUS-IO V2 (TCP + UDP Mesh)        ║");
  Serial.println("╚════════════════════════════════════════╝");
  
  // Setup WiFi FIRST (needed for MAC address)
  if (!_transport.setupWiFi(ssid, password)) {
    Serial.println("[NexusIO] WiFi setup failed!");
    return false;
  }
  
  // Generate node ID from hardware MAC
  _nodeId = NexusNodeId::generateFromHardware();
  
  Serial.println();
  Serial_printf("Node ID: %s\n", _nodeId.toString().c_str());
  Serial_printf("Role: %s\n", _role == ROLE_LEAF ? "LEAF" : "GATEWAY");
  
  // Start UDP for mesh
  if (!_transport.beginUDP(NEXUS_UDP_PORT)) {
    Serial.println("[NexusIO] UDP setup failed!");
    // Continue anyway - TCP still works
  }
  
  // Setup UDP receive callback
  _transport.onUdpReceive([this](const String& json, IPAddress senderIP) {
    handleUdpMessage(json, senderIP);
  });
  
  // Announce presence to mesh
  delay(500);
  announce();
  
  Serial.println();
  Serial.println("✅ Ready!");
  Serial.println("═════════════════════════════════════════");
  Serial.println();
  
  return true;
}

void NexusIO::end() {
  _transport.disconnect();
}

void NexusIO::loop() {
  // Process UDP mesh
  _transport.processUDP();
  
  // Periodic heartbeat/announce
  uint32_t now = millis();
  if (now - _lastHeartbeat > NEXUS_HEARTBEAT_INTERVAL_MS) {
    announce();
    _lastHeartbeat = now;
  }
}

// ═══════════════════════════════════════════════════════════════
// MESSAGING
// ═══════════════════════════════════════════════════════════════

NexusMessage NexusIO::createMessage(MessageType type, const NexusNodeId& dst) {
  NexusMessage msg;
  msg.version = NEXUS_PROTOCOL_VERSION;
  msg.type = type;
  msg.src = _nodeId;
  msg.dst = dst;
  msg.msgId = ++_msgIdCounter;
  msg.timestamp = millis();
  return msg;
}

bool NexusIO::send(const NexusMessage& msg) {
  String json = encodeMessage(msg);
  return _transport.sendUDP(json);
}

bool NexusIO::sendSet(const NexusNodeId& dst, uint8_t ep, uint16_t cluster, 
                      const String& attr, int value) {
  NexusMessage msg = createMessage(MessageType::SET, dst);
  msg.path = NexusPath(dst, NexusEndpointId(ep), cluster, attr);
  msg._intValue = value;
  msg._hasValue = true;
  return send(msg);
}

bool NexusIO::sendSet(uint32_t dst, uint8_t ep, uint16_t cluster, 
                      const String& attr, int value) {
  return sendSet(NexusNodeId(dst), ep, cluster, attr, value);
}

bool NexusIO::sendToggle(const NexusNodeId& dst, uint8_t ep, uint16_t cluster) {
  NexusMessage msg = createMessage(MessageType::TOGGLE, dst);
  msg.path = NexusPath(dst, NexusEndpointId(ep), cluster);
  return send(msg);
}

bool NexusIO::sendToggle(uint32_t dst, uint8_t ep, uint16_t cluster) {
  return sendToggle(NexusNodeId(dst), ep, cluster);
}

bool NexusIO::sendGet(const NexusNodeId& dst, uint8_t ep, uint16_t cluster, 
                      const String& attr) {
  NexusMessage msg = createMessage(MessageType::GET, dst);
  msg.path = NexusPath(dst, NexusEndpointId(ep), cluster, attr);
  return send(msg);
}

bool NexusIO::sendReport(uint8_t ep, uint16_t cluster, const String& attr, int value) {
  NexusMessage msg = createMessage(MessageType::REPORT, NexusNodeId::broadcast());
  msg.path = NexusPath(_nodeId, NexusEndpointId(ep), cluster, attr);
  msg._intValue = value;
  msg._hasValue = true;
  return send(msg);
}

void NexusIO::announce() {
  NexusMessage msg = createMessage(MessageType::HELLO, NexusNodeId::broadcast());
  if (_nodeId.hasName()) {
    msg.nodeName = _nodeId.getName();
  }
  send(msg);
}

// ═══════════════════════════════════════════════════════════════
// MESSAGE ENCODING/DECODING
// ═══════════════════════════════════════════════════════════════

String NexusIO::encodeMessage(const NexusMessage& msg) {
  // Use the message's built-in toJSON
  return msg.toJSON();
}

bool NexusIO::decodeMessage(const String& json, NexusMessage& msg) {
  msg = NexusMessage::fromJSON(json);
  return (msg.type != MessageType::INVALID);
}

// ═══════════════════════════════════════════════════════════════
// MESSAGE HANDLING
// ═══════════════════════════════════════════════════════════════

void NexusIO::handleUdpMessage(const String& json, IPAddress /*senderIP*/) {
  NexusMessage msg;
  if (!decodeMessage(json, msg)) {
    return;  // Invalid message
  }
  
  msg.transport = TRANSPORT_UDP;
  handleMessage(msg);
}

void NexusIO::handleMessage(const NexusMessage& msg) {
  // Ignore own messages
  if (msg.src == _nodeId) {
    return;
  }
  
  // Check if message is for us (or broadcast)
  if (!msg.isForNode(_nodeId)) {
    return;
  }
  
  // Call appropriate handler
  int typeIndex = static_cast<int>(msg.type);
  if (typeIndex >= 0 && typeIndex < 12 && _handlers[typeIndex]) {
    _handlers[typeIndex](msg);
  }
}

// ═══════════════════════════════════════════════════════════════
// ENDPOINTS
// ═══════════════════════════════════════════════════════════════

void NexusIO::addEndpoint(uint8_t ep, uint16_t cluster, int pin) {
  if (_endpointCount < NEXUS_MAX_ENDPOINTS) {
    _endpoints[_endpointCount].ep = ep;
    _endpoints[_endpointCount].cluster = cluster;
    _endpoints[_endpointCount].pin = pin;
    _endpoints[_endpointCount].value = 0;
    _endpointCount++;
  }
}

void NexusIO::setEndpointValue(uint8_t ep, uint16_t cluster, const String& /*attr*/, int value) {
  for (int i = 0; i < _endpointCount; i++) {
    if (_endpoints[i].ep == ep && _endpoints[i].cluster == cluster) {
      _endpoints[i].value = value;
      return;
    }
  }
}

int NexusIO::getEndpointValue(uint8_t ep, uint16_t cluster, const String& /*attr*/) {
  for (int i = 0; i < _endpointCount; i++) {
    if (_endpoints[i].ep == ep && _endpoints[i].cluster == cluster) {
      return _endpoints[i].value;
    }
  }
  return 0;
}
