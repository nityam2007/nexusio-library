/**
 * NexusMessage.h - Message Structures and Protocol
 * 
 * Defines all message types and structures for NEXUS-IO protocol.
 * Clean separation from transport and core logic.
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_MESSAGE_H
#define NEXUS_MESSAGE_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <type_traits>
#include "NexusConfig.h"
#include "NexusNodeId.h"

// ============================================================================
// PATH STRUCTURE - Where is the data? (Node/Endpoint/Cluster/Attribute)
// ============================================================================

/**
 * NexusPath - Address for endpoints
 * 
 * Like a postal address: NodeID/Endpoint/Cluster/Attribute
 * Example: 00124B00019C2EE1/1/ONOFF/on
 */
struct NexusPath {
  NexusNodeId nodeId;       // Device ID (64-bit unique)
  NexusEndpointId endpoint; // Endpoint number (1-255)
  uint16_t cluster;         // Cluster type (ONOFF, LEVEL, etc.)
  String attribute;         // Attribute name ("on", "brightness", etc.)
  
  // Constructors
  NexusPath() : nodeId(), endpoint(), cluster(0), attribute("") {}
  
  NexusPath(const NexusNodeId& nid, const NexusEndpointId& ep, uint16_t cl, const String& attr = "")
    : nodeId(nid), endpoint(ep), cluster(cl), attribute(attr) {}
  
  // Legacy constructor (backwards compatibility)
  NexusPath(uint32_t nid, uint8_t ep, uint16_t cl, const String& attr = "")
    : nodeId(nid), endpoint(ep), cluster(cl), attribute(attr) {}
  
  /**
   * Convert to string format
   * Format: "00124B00019C2EE1/1/0x0006/on"
   */
  String toString() const {
    char buf[128];
    snprintf(buf, sizeof(buf), "%s/%s/0x%04X/%s", 
             nodeId.toString().c_str(), 
             endpoint.toString().c_str(),
             cluster, 
             attribute.c_str());
    return String(buf);
  }
  
  /**
   * Convert to display format (with node name if available)
   */
  String toDisplayString() const {
    char buf[128];
    snprintf(buf, sizeof(buf), "%s/%s/0x%04X/%s",
             nodeId.toDisplayString().c_str(),
             endpoint.toString().c_str(),
             cluster,
             attribute.c_str());
    return String(buf);
  }
  
  /**
   * Parse from string format
   * Accepts: "00124B00019C2EE1/1/0x0006/on" or "25C19001/1/0x0006/on" (legacy)
   */
  static NexusPath fromString(const String& str) {
    NexusPath p;
    int idx1 = str.indexOf('/');
    int idx2 = str.indexOf('/', idx1 + 1);
    int idx3 = str.indexOf('/', idx2 + 1);
    
    if (idx1 > 0) {
      p.nodeId = NexusNodeId::fromString(str.substring(0, idx1));
    }
    if (idx2 > idx1) {
      p.endpoint = NexusEndpointId::fromString(str.substring(idx1 + 1, idx2));
    }
    if (idx3 > idx2) {
      String clStr = str.substring(idx2 + 1, idx3);
      p.cluster = strtoul(clStr.c_str(), NULL, 16);
    }
    if (idx3 > 0 && (unsigned int)idx3 < str.length() - 1) {
      p.attribute = str.substring(idx3 + 1);
    }
    return p;
  }
  
  /**
   * Check if path is valid
   */
  bool isValid() const {
    return (nodeId.isValid() && endpoint.isValid() && cluster != 0);
  }
  
  /**
   * Check if paths match (for routing)
   */
  bool matches(const NexusPath& other) const {
    return (nodeId == other.nodeId && 
            endpoint == other.endpoint && 
            cluster == other.cluster);
  }
};

// ============================================================================
// MESSAGE STRUCTURE - What data is being sent?
// ============================================================================

/**
 * Lightweight value wrapper to maintain backwards compatibility with code
 * that expects msg.value.is<T>() and msg.value.as<T>().
 *
 * Internally we currently store only an int. bool maps to 0/1. Any other
 * type will report is<T>() = false and as<T>() will return T{}.
 */
struct NexusValue {
  int* _ref;
  bool* _has;

  NexusValue() : _ref(nullptr), _has(nullptr) {}
  explicit NexusValue(int* ref, bool* has = nullptr) : _ref(ref), _has(has) {}

  bool isNull() const { return (_ref == nullptr) || (_has && !*_has); }

  template<typename T>
  bool is() const {
    if (isNull()) return false;
    return std::is_same<T, int>::value || std::is_same<T, bool>::value;
  }

  template<typename T>
  T as() const {
    if (std::is_same<T, int>::value) {
      return _ref ? static_cast<T>(*_ref) : static_cast<T>(0);
    }
    if (std::is_same<T, bool>::value) {
      return _ref ? static_cast<T>(*_ref != 0) : static_cast<T>(false);
    }
    // Unsupported type; return default-constructed value
    return T{};
  }

  // Optional setters for library-side use
  void set(int v) { if (_ref) *_ref = v; if (_has) *_has = true; }
  void set(bool v) { if (_ref) *_ref = v ? 1 : 0; if (_has) *_has = true; }
  void setNull() { if (_has) *_has = false; }
};

/**
 * NexusMessage - Complete message with header and payload
 * 
 * Contains everything needed to send/receive data between nodes
 * Supports reliable delivery with ACK/NACK and mesh routing
 */
struct NexusMessage {
  // Header
  uint8_t version;          // Protocol version (1)
  MessageType type;         // Message type (GET, SET, REPORT, etc.)
  NexusNodeId src;          // Source node ID (64-bit)
  NexusNodeId dst;          // Destination node ID (broadcast if all-1s)
  uint32_t msgId;           // Message ID (for ACK/retry)
  uint32_t timestamp;       // Timestamp (milliseconds since boot)
  TransportType transport;  // How sent (UDP, BLE, TCP)
  
  // Routing (for mesh support)
  NexusNodeId originator;   // Original sender (for multi-hop)
  uint8_t hopCount;         // Number of hops taken
  uint8_t maxHops;          // Maximum allowed hops
  
  // Reliability
  bool requiresAck;         // Requires acknowledgment
  bool isAck;               // This is an ACK/NACK message
  bool isRetry;             // This is a retry attempt
  uint8_t retryCount;       // Number of retries attempted
  
  // Addressing
  NexusPath path;           // Where (endpoint/cluster/attribute)
  
  // Payload
  String attribute;         // Attribute name (shortcut to path.attribute)
  int _intValue;            // Internal int storage
  bool _hasValue;           // Whether a value is present (from JSON or builder)
  NexusValue value;         // Back-compat wrapper for typed access
  // Optional device metadata (HELLO announcements)
  String nodeName;          // Human-readable node name (if provided)
  
  // Security
  String signature;         // HMAC signature (optional)
  
  // Constructors
  NexusMessage() 
    : version(NEXUS_PROTOCOL_VERSION),
      type(MessageType::SET),
      src(),
      dst(NexusNodeId::broadcast()),
      msgId(0),
      timestamp(0),
      transport(TransportType::UDP),
      originator(),
      hopCount(0),
      maxHops(5),
      requiresAck(false),
      isAck(false),
      isRetry(false),
      retryCount(0),
      attribute(""),
    _intValue(0),
    _hasValue(false),
    value(&_intValue, &_hasValue),
    nodeName("")
  {}
  
  NexusMessage(MessageType _type, const NexusNodeId& _dst, const NexusPath& _path, bool _ack = false)
    : version(NEXUS_PROTOCOL_VERSION),
      type(_type),
      src(),
      dst(_dst),
      msgId(0),
      timestamp(millis()),
      transport(TransportType::UDP),
      originator(),
      hopCount(0),
      maxHops(5),
      requiresAck(_ack),
      isAck(false),
      isRetry(false),
      retryCount(0),
      path(_path),
      attribute(_path.attribute),
    _intValue(0),
    _hasValue(false),
    value(&_intValue, &_hasValue),
    nodeName("")
  {}
  
  /**
   * Create ACK message for this message
   */
  NexusMessage createAck(bool success = true) const {
    NexusMessage ack;
    ack.type = success ? MessageType::ACK : MessageType::ERROR;
    ack.dst = src;  // Send back to sender
    ack.msgId = msgId;  // Same message ID
    ack.isAck = true;
    ack.timestamp = millis();
    return ack;
  }
  
  /**
   * Check if message is for this node
   */
  bool isForNode(const NexusNodeId& nodeId) const {
    return dst.isBroadcast() || dst == nodeId;
  }
  
  /**
   * Increment hop count (for mesh routing)
   */
  bool incrementHop() {
    hopCount++;
    return hopCount < maxHops;
  }
  
  /**
   * Convert to JSON string
   */
  String toJSON() const {
    JsonDocument doc;
    
    doc["v"] = version;
    doc["t"] = static_cast<uint8_t>(type);
    doc["src"] = src.toString();
    doc["dst"] = dst.toString();
    doc["id"] = msgId;
    doc["ts"] = timestamp;
    
    // Routing info (only if needed)
    if (hopCount > 0) {
      doc["hop"] = hopCount;
      doc["orig"] = originator.toString();
    }
    
    // Reliability flags
    if (requiresAck) doc["ack"] = 1;
    if (isAck) doc["isa"] = 1;
    if (isRetry) doc["retry"] = retryCount;
    
    // Path
    JsonObject pathObj = doc["path"].to<JsonObject>();
    pathObj["node"] = path.nodeId.toString();
    pathObj["ep"] = path.endpoint.id;
    pathObj["cl"] = path.cluster;
    if (attribute.length() > 0) {
      pathObj["attr"] = attribute;
    }
    
    // Value (use stored int value)
    doc["val"] = _intValue;

    // Optional name for HELLO announcements
    if (type == MessageType::HELLO && nodeName.length() > 0) {
      doc["name"] = nodeName;
    }
    
    // Signature
    if (signature.length() > 0) {
      doc["sig"] = signature;
    }
    
    String output;
    serializeJson(doc, output);
    return output;
  }
  
  /**
   * Parse from JSON string
   */
  static NexusMessage fromJSON(const String& json) {
    NexusMessage msg;
    JsonDocument doc;
    
    DeserializationError error = deserializeJson(doc, json);
    if (error) {
      return msg;  // Return empty message on error
    }
    
    // Header
    msg.version = doc["v"] | NEXUS_PROTOCOL_VERSION;
    msg.type = static_cast<MessageType>(doc["t"].as<uint8_t>());
    msg.src = doc["src"].as<NexusNodeId>();
    msg.dst = doc["dst"].as<NexusNodeId>();
    msg.msgId = doc["id"];
    msg.timestamp = doc["ts"];
    
    // Reliability flags
    msg.requiresAck = doc["ack"].as<uint8_t>() != 0;
    msg.isAck = doc["isa"].as<uint8_t>() != 0;
    if (doc["retry"].is<int>()) {
      msg.isRetry = true;
      msg.retryCount = doc["retry"];
    }
    
    // Routing info
    if (doc["hop"].is<int>()) {
      msg.hopCount = doc["hop"];
      msg.originator = doc["orig"].as<NexusNodeId>();
    }
    
    // Path
    if (doc["path"].is<JsonObject>()) {
      JsonObject pathObj = doc["path"];
      msg.path.nodeId = pathObj["node"].as<NexusNodeId>();
      msg.path.endpoint = pathObj["ep"].as<NexusEndpointId>();
      msg.path.cluster = pathObj["cl"];
      if (pathObj["attr"].is<const char*>()) {
        msg.path.attribute = pathObj["attr"].as<String>();
        msg.attribute = msg.path.attribute;
      }
    }
    
    // Value - store as int
    if (doc["val"].is<int>()) {
      msg._intValue = doc["val"].as<int>();
      msg._hasValue = true;
      NEXUS_LOG("[DEBUG fromJSON] Parsed _intValue = %d\n", msg._intValue);
    } else {
      msg._hasValue = false;
      NEXUS_LOGLN("[DEBUG fromJSON] No 'val' field in JSON");
    }

    // Optional name for HELLO announcements
    if (doc["name"].is<const char*>()) {
      msg.nodeName = doc["name"].as<String>();
    }
    
    // Signature
    if (doc["sig"].is<const char*>()) {
      msg.signature = doc["sig"].as<String>();
    }
    
    return msg;
  }
  
  /**
   * Check if message is valid
   */
  bool isValid() const {
    return (version == NEXUS_PROTOCOL_VERSION && 
            src != 0 && 
            path.isValid());
  }
  
  /**
   * Create reply message
   */
  NexusMessage createReply(MessageType replyType) const {
    NexusMessage reply;
    reply.type = replyType;
    reply.src = dst;      // Swap src/dst
    reply.dst = src;
    reply.msgId = msgId;  // Same ID for correlation
    reply.path = path;
    reply.attribute = attribute;
    return reply;
  }
};

// ============================================================================
// MESSAGE BUILDER - Easy message creation
// ============================================================================

/**
 * NexusMessageBuilder - Fluent API for building messages
 * 
 * Makes it easy to create messages:
 *   auto msg = NexusMessageBuilder()
 *                .setType(MessageType::SET)
 *                .setDestination(nodeId)
 *                .setEndpoint(1)
 *                .setAttribute("on", 1)
 *                .build();
 */
class NexusMessageBuilder {
private:
  NexusMessage msg;
  
public:
  NexusMessageBuilder() {}
  
  NexusMessageBuilder& setType(MessageType type) {
    msg.type = type;
    return *this;
  }
  
  NexusMessageBuilder& setSource(uint32_t src) {
    msg.src = src;
    return *this;
  }
  
  NexusMessageBuilder& setDestination(uint32_t dst) {
    msg.dst = dst;
    return *this;
  }
  
  NexusMessageBuilder& setEndpoint(uint8_t ep) {
    msg.path.endpoint = ep;
    return *this;
  }
  
  NexusMessageBuilder& setCluster(uint16_t cluster) {
    msg.path.cluster = cluster;
    return *this;
  }
  
  NexusMessageBuilder& setAttribute(const String& attr, int val) {
    msg.attribute = attr;
    msg.path.attribute = attr;
    msg._intValue = val;
    msg._hasValue = true;
    return *this;
  }
  
  NexusMessageBuilder& setPath(const NexusPath& path) {
    msg.path = path;
    msg.attribute = path.attribute;
    return *this;
  }
  
  NexusMessageBuilder& setTransport(TransportType transport) {
    msg.transport = transport;
    return *this;
  }
  
  NexusMessage build() {
    msg.timestamp = millis();
    static uint32_t msgCounter = 0;
    msg.msgId = ++msgCounter;
    return msg;
  }
};

#endif // NEXUS_MESSAGE_H
