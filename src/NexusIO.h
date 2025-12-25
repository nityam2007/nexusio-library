/**
 * NexusIO.h - Simplified Core (TCP + UDP Mesh)
 * 
 * Architecture v2.0:
 * - Primary: TCP server for mobile app control (NexusDeviceServer)
 * - Mesh: Simple UDP broadcast between devices (relay fallback)
 * 
 * Features:
 * - 64-bit standardized node IDs
 * - Human-readable node names
 * - Simple UDP mesh (broadcast, no complex routing)
 * - TCP commands unchanged (compatible with existing app)
 * 
 * Version: 2.0.0
 */

#ifndef NEXUS_IO_H
#define NEXUS_IO_H

#include <Arduino.h>
#include "NexusConfig.h"
#include "NexusNodeId.h"
#include "NexusMessage.h"
#include "NexusTransport.h"

// Forward declarations
class NexusIO;

// Message handler callback
typedef std::function<void(const NexusMessage&)> NexusHandler;

/**
 * NexusIO - Main class (simplified for TCP + UDP mesh)
 */
class NexusIO {
public:
  NexusIO();
  
  // ═══════════════════════════════════════════════════════════════
  // INITIALIZATION
  // ═══════════════════════════════════════════════════════════════
  
  /**
   * Initialize with WiFi credentials
   * @param ssid WiFi network name
   * @param password WiFi password
   * @param role Node role (ROLE_LEAF for most devices)
   */
  bool begin(const char* ssid, const char* password, NexusRole role = ROLE_LEAF);
  
  /**
   * Initialize with fabric key for mesh authentication
   */
  bool begin(const char* ssid, const char* password, const char* fabricKey, NexusRole role = ROLE_LEAF);
  
  /**
   * Shutdown networking
   */
  void end();
  
  // ═══════════════════════════════════════════════════════════════
  // MAIN LOOP - Call in loop()
  // ═══════════════════════════════════════════════════════════════
  
  void loop();
  
  // ═══════════════════════════════════════════════════════════════
  // NODE IDENTIFICATION
  // ═══════════════════════════════════════════════════════════════
  
  void setNodeId(const NexusNodeId& id) { _nodeId = id; }
  void setNodeId(uint32_t id) { _nodeId = NexusNodeId(id); }
  NexusNodeId getNodeId() const { return _nodeId; }
  uint32_t getNodeIdLegacy() const { return _nodeId.getShortId(); }
  
  void setNodeName(const String& name) { _nodeId.setName(name); }
  String getNodeName() const { return _nodeId.getName(); }
  
  NexusRole getRole() const { return _role; }
  
  // ═══════════════════════════════════════════════════════════════
  // TRANSPORT ACCESS
  // ═══════════════════════════════════════════════════════════════
  
  NexusTransport& getTransport() { return _transport; }
  
  // ═══════════════════════════════════════════════════════════════
  // MESSAGING (UDP Mesh)
  // ═══════════════════════════════════════════════════════════════
  
  /**
   * Send a message via UDP broadcast (mesh)
   */
  bool send(const NexusMessage& msg);
  
  /**
   * Send SET command to a device (via mesh)
   */
  bool sendSet(const NexusNodeId& dst, uint8_t ep, uint16_t cluster, const String& attr, int value);
  bool sendSet(uint32_t dst, uint8_t ep, uint16_t cluster, const String& attr, int value);
  
  /**
   * Send TOGGLE command to a device (via mesh)
   */
  bool sendToggle(const NexusNodeId& dst, uint8_t ep, uint16_t cluster);
  bool sendToggle(uint32_t dst, uint8_t ep, uint16_t cluster);
  
  /**
   * Send GET request to a device (via mesh)
   */
  bool sendGet(const NexusNodeId& dst, uint8_t ep, uint16_t cluster, const String& attr);
  
  /**
   * Send state REPORT to all devices (broadcast)
   */
  bool sendReport(uint8_t ep, uint16_t cluster, const String& attr, int value);
  
  /**
   * Announce presence to mesh
   */
  void announce();
  
  // ═══════════════════════════════════════════════════════════════
  // ENDPOINTS
  // ═══════════════════════════════════════════════════════════════
  
  void addEndpoint(uint8_t ep, uint16_t cluster, int pin = -1);
  void setEndpointValue(uint8_t ep, uint16_t cluster, const String& attr, int value);
  int getEndpointValue(uint8_t ep, uint16_t cluster, const String& attr);
  
  // ═══════════════════════════════════════════════════════════════
  // EVENT HANDLERS (for UDP mesh messages)
  // ═══════════════════════════════════════════════════════════════
  
  void onSet(NexusHandler handler) { _handlers[static_cast<int>(MessageType::SET)] = handler; }
  void onGet(NexusHandler handler) { _handlers[static_cast<int>(MessageType::GET)] = handler; }
  void onToggle(NexusHandler handler) { _handlers[static_cast<int>(MessageType::TOGGLE)] = handler; }
  void onReport(NexusHandler handler) { _handlers[static_cast<int>(MessageType::REPORT)] = handler; }
  void onHello(NexusHandler handler) { _handlers[static_cast<int>(MessageType::HELLO)] = handler; }
  
private:
  // Core state
  NexusNodeId _nodeId;
  NexusRole _role;
  String _fabricKey;
  uint32_t _msgIdCounter;
  uint32_t _lastHeartbeat;
  
  // Transport
  NexusTransport _transport;
  
  // Endpoints
  struct Endpoint {
    uint8_t ep;
    uint16_t cluster;
    int pin;
    int value;
  };
  Endpoint _endpoints[NEXUS_MAX_ENDPOINTS];
  uint8_t _endpointCount;
  
  // Handlers
  NexusHandler _handlers[12];
  
  // Internal
  void handleUdpMessage(const String& json, IPAddress senderIP);
  void handleMessage(const NexusMessage& msg);
  NexusMessage createMessage(MessageType type, const NexusNodeId& dst);
  String encodeMessage(const NexusMessage& msg);
  bool decodeMessage(const String& json, NexusMessage& msg);
};

// Global instance
extern NexusIO Nexus;

#endif // NEXUS_IO_H
