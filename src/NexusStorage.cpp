/**
 * NexusStorage.cpp - Configuration and data persistence
 * 
 * Manages:
 * - Node registry (discovered nodes, capabilities)
 * - Bindings (endpoint connections)
 * - System configuration (WiFi, Root settings)
 * - Automation rules (future)
 */

#include "NexusStorage.h"
#include "NexusIO.h"  // For Serial_printf macro

// ===== NexusConfigManager Implementation =====

NexusConfigManager::NexusConfigManager(NexusStorage& storage) : _storage(storage) {}

bool NexusConfigManager::saveNode(const NodeInfo& node) {
    JsonDocument doc;
    
    // Load existing nodes
    if (_storage.exists(NEXUS_NODES_FILE)) {
      _storage.readJSON(NEXUS_NODES_FILE, doc);
    }
    
    // Add or update this node
    JsonObject nodeObj = doc[node.nodeId].to<JsonObject>();
    nodeObj["type"] = node.nodeType;
    nodeObj["room"] = node.room;
    nodeObj["lastSeen"] = node.lastSeen;
    
    JsonArray endpoints = nodeObj["endpoints"].to<JsonArray>();
    for (uint8_t i = 0; i < node.endpointCount; i++) {
      JsonObject ep = endpoints.add<JsonObject>();
      ep["id"] = node.endpoints[i].id;
      ep["type"] = node.endpoints[i].type;
      ep["state"] = node.endpoints[i].state;
    }
    
    return _storage.writeJSON(NEXUS_NODES_FILE, doc);
  }
  
bool NexusConfigManager::loadNode(const char* nodeId, NodeInfo& node) {
    JsonDocument doc;
    
    if (!_storage.readJSON(NEXUS_NODES_FILE, doc)) {
      return false;
    }
    
    if (!doc[nodeId].is<JsonObject>()) {
      return false;
    }
    
    JsonObject nodeObj = doc[nodeId];
    strncpy(node.nodeId, nodeId, sizeof(node.nodeId) - 1);
    strncpy(node.nodeType, nodeObj["type"] | "Unknown", sizeof(node.nodeType) - 1);
    strncpy(node.room, nodeObj["room"] | "Default", sizeof(node.room) - 1);
    node.lastSeen = nodeObj["lastSeen"] | 0;
    
    JsonArray endpoints = nodeObj["endpoints"];
    node.endpointCount = min((int)endpoints.size(), 8);
    
    for (uint8_t i = 0; i < node.endpointCount; i++) {
      JsonObject ep = endpoints[i];
      strncpy(node.endpoints[i].id, ep["id"] | "", sizeof(node.endpoints[i].id) - 1);
      strncpy(node.endpoints[i].type, ep["type"] | "", sizeof(node.endpoints[i].type) - 1);
      strncpy(node.endpoints[i].state, ep["state"] | "", sizeof(node.endpoints[i].state) - 1);
    }
    
    return true;
  }
  
void NexusConfigManager::listNodes() {
    JsonDocument doc;
    
    if (!_storage.readJSON(NEXUS_NODES_FILE, doc)) {
      Serial.println("No nodes stored");
      return;
    }
    
    Serial.println("\n=== Stored Nodes ===");
    for (JsonPair kv : doc.as<JsonObject>()) {
      Serial_printf("Node: %s\n", kv.key().c_str());
      JsonObject node = kv.value();
      Serial_printf("  Type: %s\n", node["type"].as<const char*>());
      Serial_printf("  Room: %s\n", node["room"].as<const char*>());
      Serial_printf("  Last Seen: %lu\n", (unsigned long)node["lastSeen"].as<uint32_t>());
      
      JsonArray endpoints = node["endpoints"];
      Serial_printf("  Endpoints: %d\n", endpoints.size());
      for (JsonObject ep : endpoints) {
        Serial_printf("    - %s (%s): %s\n", 
                      ep["id"].as<const char*>(),
                      ep["type"].as<const char*>(),
                      ep["state"].as<const char*>());
      }
    }
  }
  
  // ===== Bindings =====
  
  bool NexusConfigManager::saveBinding(const Binding& binding) {
    JsonDocument doc;
    
    // Load existing bindings
    if (_storage.exists(NEXUS_BINDINGS_FILE)) {
      _storage.readJSON(NEXUS_BINDINGS_FILE, doc);
    }
    
    // Add new binding
    JsonArray bindings = doc["bindings"].to<JsonArray>();
    if (bindings.isNull()) {
      bindings = doc["bindings"].to<JsonArray>();
    }
    
    JsonObject b = bindings.add<JsonObject>();
    b["source"]["node"] = binding.sourceNode;
    b["source"]["endpoint"] = binding.sourceEndpoint;
    b["target"]["node"] = binding.targetNode;
    b["target"]["endpoint"] = binding.targetEndpoint;
    b["condition"] = binding.condition;
    
    return _storage.writeJSON(NEXUS_BINDINGS_FILE, doc);
  }
  
void NexusConfigManager::listBindings() {
    JsonDocument doc;
    
    if (!_storage.readJSON(NEXUS_BINDINGS_FILE, doc)) {
      Serial.println("No bindings stored");
      return;
    }
    
    Serial.println("\n=== Stored Bindings ===");
    JsonArray bindings = doc["bindings"];
    int count = 0;
    
    for (JsonObject b : bindings) {
      count++;
      Serial_printf("%d. %s/%s -> %s/%s [%s]\n",
                    count,
                    b["source"]["node"].as<const char*>(),
                    b["source"]["endpoint"].as<const char*>(),
                    b["target"]["node"].as<const char*>(),
                    b["target"]["endpoint"].as<const char*>(),
                    b["enabled"].as<bool>() ? "ENABLED" : "DISABLED");
    }
    
    if (count == 0) {
      Serial.println("  (none)");
    }
  }
  
  // ===== System Configuration =====
  
  bool NexusConfigManager::saveConfig(const SystemConfig& config) {
    JsonDocument doc;
    
    doc["nodeId"] = config.nodeId;
    doc["nodeType"] = config.nodeType;
    doc["room"] = config.room;
    doc["wifi"]["ssid"] = config.wifiSSID;
    doc["wifi"]["password"] = config.wifiPassword;
    doc["network"]["key"] = config.networkKey;
    doc["network"]["meshPort"] = config.meshPort;
    doc["network"]["useEncryption"] = config.useEncryption;
    
    return _storage.writeJSON(NEXUS_CONFIG_FILE, doc);
  }
  
bool NexusConfigManager::loadConfig(SystemConfig& config) {
    JsonDocument doc;
    
    if (!_storage.readJSON(NEXUS_CONFIG_FILE, doc)) {
      return false;
    }
    
    strncpy(config.nodeId, doc["nodeId"] | "", sizeof(config.nodeId) - 1);
    strncpy(config.nodeType, doc["nodeType"] | "Leaf", sizeof(config.nodeType) - 1);
    strncpy(config.room, doc["room"] | "Default", sizeof(config.room) - 1);
    strncpy(config.wifiSSID, doc["wifi"]["ssid"] | "", sizeof(config.wifiSSID) - 1);
    strncpy(config.wifiPassword, doc["wifi"]["password"] | "", sizeof(config.wifiPassword) - 1);
    strncpy(config.networkKey, doc["network"]["key"] | "", sizeof(config.networkKey) - 1);
    config.meshPort = doc["network"]["meshPort"] | 8888;
    config.useEncryption = doc["network"]["useEncryption"] | true;
    
    return true;
  }
  
void NexusConfigManager::printConfig() {
    SystemConfig config;
    if (!loadConfig(config)) {
      Serial.println("No configuration stored");
      return;
    }
    
    Serial.println("\n=== System Configuration ===");
    Serial_printf("Node ID: %s\n", config.nodeId);
    Serial_printf("Node Type: %s\n", config.nodeType);
    Serial_printf("Room: %s\n", config.room);
    Serial_printf("WiFi SSID: %s\n", config.wifiSSID);
    Serial_printf("WiFi Password: %s\n", config.wifiPassword[0] ? "***" : "(not set)");
    Serial_printf("Network Key: %s\n", config.networkKey[0] ? "***" : "(not set)");
    Serial_printf("Mesh Port: %u\n", config.meshPort);
    Serial_printf("Use Encryption: %s\n", config.useEncryption ? "Yes" : "No");
  }
  
  // ===== Backup/Restore =====
  
bool NexusConfigManager::backup(const char* backupName) {
    char backupPath[64];
    snprintf(backupPath, sizeof(backupPath), "%s/%s_config.json", NEXUS_BACKUP_DIR, backupName);
    
    // Copy config
    JsonDocument configDoc;
    if (_storage.readJSON(NEXUS_CONFIG_FILE, configDoc)) {
      _storage.writeJSON(backupPath, configDoc);
    }
    
    // Copy nodes
    snprintf(backupPath, sizeof(backupPath), "%s/%s_nodes.json", NEXUS_BACKUP_DIR, backupName);
    JsonDocument nodesDoc;
    if (_storage.readJSON(NEXUS_NODES_FILE, nodesDoc)) {
      _storage.writeJSON(backupPath, nodesDoc);
    }
    
    // Copy bindings
    snprintf(backupPath, sizeof(backupPath), "%s/%s_bindings.json", NEXUS_BACKUP_DIR, backupName);
    JsonDocument bindingsDoc;
    if (_storage.readJSON(NEXUS_BINDINGS_FILE, bindingsDoc)) {
      _storage.writeJSON(backupPath, bindingsDoc);
    }
    
    Serial_printf("Backup created: %s\n", backupName);
    return true;
  }
  
bool NexusConfigManager::restore(const char* backupName) {
    char backupPath[64];
    
    // Restore config
    snprintf(backupPath, sizeof(backupPath), "%s/%s_config.json", NEXUS_BACKUP_DIR, backupName);
    JsonDocument configDoc;
    if (_storage.readJSON(backupPath, configDoc)) {
      _storage.writeJSON(NEXUS_CONFIG_FILE, configDoc);
    }
    
    // Restore nodes
    snprintf(backupPath, sizeof(backupPath), "%s/%s_nodes.json", NEXUS_BACKUP_DIR, backupName);
    JsonDocument nodesDoc;
    if (_storage.readJSON(backupPath, nodesDoc)) {
      _storage.writeJSON(NEXUS_NODES_FILE, nodesDoc);
    }
    
    // Restore bindings
    snprintf(backupPath, sizeof(backupPath), "%s/%s_bindings.json", NEXUS_BACKUP_DIR, backupName);
    JsonDocument bindingsDoc;
    if (_storage.readJSON(backupPath, bindingsDoc)) {
      _storage.writeJSON(NEXUS_BINDINGS_FILE, bindingsDoc);
    }
    
    Serial_printf("Restored from backup: %s\n", backupName);
    return true;
  }

// Missing method implementations

bool NexusConfigManager::deleteNode(const char* nodeId) {
  JsonDocument doc;
  
  if (!_storage.readJSON(NEXUS_NODES_FILE, doc)) {
    return false;
  }
  
  doc.remove(nodeId);
  return _storage.writeJSON(NEXUS_NODES_FILE, doc);
}

int NexusConfigManager::getNodeCount() {
  JsonDocument doc;
  
  if (!_storage.readJSON(NEXUS_NODES_FILE, doc)) {
    return 0;
  }
  
  return doc.size();
}

bool NexusConfigManager::loadBinding(int index, Binding& binding) {
  JsonDocument doc;
  
  if (!_storage.readJSON(NEXUS_BINDINGS_FILE, doc)) {
    return false;
  }
  
  JsonArray bindings = doc["bindings"];
  if (bindings.isNull() || index >= (int)bindings.size()) {
    return false;
  }
  
  JsonObject b = bindings[index];
  strncpy(binding.sourceNode, b["source"]["node"] | "", sizeof(binding.sourceNode) - 1);
  strncpy(binding.sourceEndpoint, b["source"]["endpoint"] | "", sizeof(binding.sourceEndpoint) - 1);
  strncpy(binding.targetNode, b["target"]["node"] | "", sizeof(binding.targetNode) - 1);
  strncpy(binding.targetEndpoint, b["target"]["endpoint"] | "", sizeof(binding.targetEndpoint) - 1);
  strncpy(binding.condition, b["condition"] | "always", sizeof(binding.condition) - 1);
  
  return true;
}

bool NexusConfigManager::deleteBinding(int index) {
  JsonDocument doc;
  
  if (!_storage.readJSON(NEXUS_BINDINGS_FILE, doc)) {
    return false;
  }
  
  JsonArray bindings = doc["bindings"];
  if (bindings.isNull() || index >= (int)bindings.size()) {
    return false;
  }
  
  bindings.remove(index);
  return _storage.writeJSON(NEXUS_BINDINGS_FILE, doc);
}

int NexusConfigManager::getBindingCount() {
  JsonDocument doc;
  
  if (!_storage.readJSON(NEXUS_BINDINGS_FILE, doc)) {
    return 0;
  }
  
  JsonArray bindings = doc["bindings"];
  return bindings.isNull() ? 0 : bindings.size();
}
