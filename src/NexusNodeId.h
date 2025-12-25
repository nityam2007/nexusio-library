/**
 * NexusNodeId.h - Standardized Node Identification System
 * 
 * Industry-standard 64-bit Extended Address format (IEEE 802.15.4)
 * Consistent ID representation across all nodes and transports
 * 
 * Features:
 * - 64-bit unique hardware-based IDs
 * - Consistent string format: "00124B00019C2EE1"
 * - Optional human-readable names: "relay-node-1"
 * - Validation and parsing utilities
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_NODE_ID_H
#define NEXUS_NODE_ID_H

#include <Arduino.h>
#include "NexusConfig.h"

/**
 * NexusNodeId - 64-bit Extended Address with string conversion
 * 
 * Hardware-derived unique identifier for each node
 * Format: 16-character uppercase hex (e.g., "00124B00019C2EE1")
 */
class NexusNodeId {
private:
  uint64_t _id;
  String _humanName;

public:
  // Constructors
  NexusNodeId() : _id(0), _humanName("") {}
  
  explicit NexusNodeId(uint64_t id) : _id(id), _humanName("") {}
  
  NexusNodeId(uint64_t id, const String& name) : _id(id), _humanName(name) {
    validateName(name);
  }
  
  // Get raw 64-bit ID
  uint64_t getId() const { return _id; }
  
  // Get 32-bit short ID (for backwards compatibility)
  uint32_t getShortId() const { return (uint32_t)(_id & 0xFFFFFFFF); }
  
  // Set ID
  void setId(uint64_t id) { _id = id; }
  
  // Human-readable name
  String getName() const { return _humanName; }
  
  bool hasName() const { return _humanName.length() > 0; }
  
  bool setName(const String& name) {
    if (validateName(name)) {
      _humanName = name;
      return true;
    }
    return false;
  }
  
  /**
   * Convert to standard hex string format
   * Format: "00124B00019C2EE1" (16 chars, uppercase hex)
   */
  String toString() const {
    char buf[17];
    snprintf(buf, sizeof(buf), "%08lX%08lX", 
             (unsigned long)(_id >> 32), 
             (unsigned long)(_id & 0xFFFFFFFF));
    return String(buf);
  }
  
  /**
   * Convert to display string (with name if available)
   * Format: "relay-node-1 [00124B00019C2EE1]"
   */
  String toDisplayString() const {
    if (_humanName.length() > 0) {
      return _humanName + " [" + toString() + "]";
    }
    return toString();
  }
  
  /**
   * Parse from hex string
   * Accepts: "00124B00019C2EE1" or "0x00124B00019C2EE1"
   */
  static NexusNodeId fromString(const String& str) {
    String clean = str;
    clean.trim();
    
    // Remove "0x" prefix if present
    if (clean.startsWith("0x") || clean.startsWith("0X")) {
      clean = clean.substring(2);
    }
    
    // Parse as 64-bit hex
    if (clean.length() == 16) {
      uint64_t high = strtoull(clean.substring(0, 8).c_str(), NULL, 16);
      uint64_t low = strtoull(clean.substring(8, 16).c_str(), NULL, 16);
      return NexusNodeId((high << 32) | low);
    }
    
    // Legacy: Parse as 32-bit hex (backwards compatibility)
    if (clean.length() == 8) {
      uint64_t val = strtoull(clean.c_str(), NULL, 16);
      return NexusNodeId(val);
    }
    
    return NexusNodeId(0);
  }
  
  /**
   * Generate unique ID from hardware MAC address
   */
  static NexusNodeId generateFromHardware() {
    uint64_t id = 0;
    
#if defined(NEXUS_ESP32)
    // ESP32: Use EFuse MAC (48-bit)
    uint64_t mac = ESP.getEfuseMac();
    // Extend to 64-bit: Organizationally Unique Identifier prefix + MAC
    id = 0x00124B0000000000ULL | (mac & 0xFFFFFFFFFFFFULL);
    
#elif defined(NEXUS_ESP8266)
    // ESP8266: Use Chip ID (32-bit)
    uint32_t chipId = ESP.getChipId();
    id = 0x00124B0000000000ULL | (uint64_t)chipId;
    
#elif defined(NEXUS_AMB25)
    // AmebaD: Use WiFi MAC address (48-bit)
    byte mac[6];
    WiFi.macAddress(mac);
    id = 0x00124B0000000000ULL |
         ((uint64_t)mac[0] << 40) |
         ((uint64_t)mac[1] << 32) |
         ((uint64_t)mac[2] << 24) |
         ((uint64_t)mac[3] << 16) |
         ((uint64_t)mac[4] << 8) |
         ((uint64_t)mac[5]);
    
#else
    // Fallback: Random ID (not ideal for production)
    id = 0x00124B0000000000ULL | ((uint64_t)random(0x10000000, 0xFFFFFFFF));
#endif
    
    return NexusNodeId(id);
  }
  
  // Validation
  bool isValid() const { return _id != 0; }
  
  /**
   * Validate human-readable name
   * Rules: alphanumeric + dash/underscore, 1-32 chars
   */
  static bool validateName(const String& name) {
    if (name.length() == 0 || name.length() > NEXUS_NODE_NAME_MAX) {
      return false;
    }
    
    for (size_t i = 0; i < name.length(); i++) {
      char c = name[i];
      bool valid = (c >= 'a' && c <= 'z') ||
                   (c >= 'A' && c <= 'Z') ||
                   (c >= '0' && c <= '9') ||
                   c == '-' || c == '_';
      if (!valid) {
        return false;
      }
    }
    
    return true;
  }
  
  // Comparison operators
  bool operator==(const NexusNodeId& other) const { return _id == other._id; }
  bool operator!=(const NexusNodeId& other) const { return _id != other._id; }
  bool operator<(const NexusNodeId& other) const { return _id < other._id; }
  
  // Comparison with integers (for backward compatibility)
  bool operator==(int val) const { return (val == 0 && _id == 0); }
  bool operator!=(int val) const { return !(*this == val); }
  
  // Assignment from uint32_t (legacy 32-bit IDs)
  NexusNodeId& operator=(uint32_t legacyId) {
    _id = static_cast<uint64_t>(legacyId);
    return *this;
  }
  
  // Broadcast ID (all nodes)
  static NexusNodeId broadcast() { return NexusNodeId(0xFFFFFFFFFFFFFFFFULL); }
  
  bool isBroadcast() const { return _id == 0xFFFFFFFFFFFFFFFFULL; }
};

/**
 * NexusEndpointId - Standardized endpoint identification
 * 
 * Endpoint IDs: 1-255 (0 reserved for device-level commands)
 */
struct NexusEndpointId {
  uint8_t id;
  
  NexusEndpointId() : id(0) {}
  explicit NexusEndpointId(uint8_t _id) : id(_id) {}
  
  bool isValid() const { 
    // id is uint8_t (0-255), NEXUS_ENDPOINT_MAX is 255, so only check > 0
    return id >= NEXUS_ENDPOINT_MIN; 
  }
  
  String toString() const {
    char buf[4];
    snprintf(buf, sizeof(buf), "%u", id);
    return String(buf);
  }
  
  static NexusEndpointId fromString(const String& str) {
    return NexusEndpointId((uint8_t)str.toInt());
  }
  
  // Assignment from uint8_t
  NexusEndpointId& operator=(uint8_t val) {
    id = val;
    return *this;
  }
  
  // Implicit conversion to uint8_t
  operator uint8_t() const { return id; }
  
  // Comparison
  bool operator==(const NexusEndpointId& other) const { return id == other.id; }
  bool operator!=(const NexusEndpointId& other) const { return id != other.id; }
};

/**
 * NexusAddress - Complete node + endpoint address
 * 
 * Combines node ID and endpoint ID for routing
 * Format: "00124B00019C2EE1/1" or "relay-node-1/1"
 */
struct NexusAddress {
  NexusNodeId nodeId;
  NexusEndpointId endpointId;
  
  NexusAddress() : nodeId(), endpointId() {}
  
  NexusAddress(const NexusNodeId& node, const NexusEndpointId& ep) 
    : nodeId(node), endpointId(ep) {}
  
  NexusAddress(uint64_t nodeIdVal, uint8_t epVal)
    : nodeId(nodeIdVal), endpointId(epVal) {}
  
  bool isValid() const {
    return nodeId.isValid() && endpointId.isValid();
  }
  
  String toString() const {
    return nodeId.toString() + "/" + endpointId.toString();
  }
  
  String toDisplayString() const {
    return nodeId.toDisplayString() + "/" + endpointId.toString();
  }
  
  static NexusAddress fromString(const String& str) {
    int idx = str.lastIndexOf('/');
    if (idx > 0) {
      String nodeStr = str.substring(0, idx);
      String epStr = str.substring(idx + 1);
      
      return NexusAddress(
        NexusNodeId::fromString(nodeStr),
        NexusEndpointId::fromString(epStr)
      );
    }
    return NexusAddress();
  }
  
  bool operator==(const NexusAddress& other) const {
    return nodeId == other.nodeId && endpointId == other.endpointId;
  }
};

// ============================================================================
// ARDUINOJSON V7 CONVERTERS
// ============================================================================

#if defined(ARDUINOJSON_VERSION_MAJOR) && ARDUINOJSON_VERSION_MAJOR >= 7
namespace ArduinoJson {
  // Converter for NexusNodeId
  template <>
  struct Converter<NexusNodeId> {
    static void toJson(const NexusNodeId& src, JsonVariant dst) {
      dst.set(src.toString());
    }
    static NexusNodeId fromJson(JsonVariantConst src) {
      return NexusNodeId::fromString(src.as<String>());
    }
    static bool checkJson(JsonVariantConst src) {
      return src.is<const char*>() || src.is<String>();
    }
  };

  // Converter for NexusEndpointId  
  template <>
  struct Converter<NexusEndpointId> {
    static void toJson(const NexusEndpointId& src, JsonVariant dst) {
      dst.set(src.id);
    }
    static NexusEndpointId fromJson(JsonVariantConst src) {
      return NexusEndpointId(src.as<uint8_t>());
    }
    static bool checkJson(JsonVariantConst src) {
      return src.is<int>();
    }
  };
}
#endif

#endif // NEXUS_NODE_ID_H
