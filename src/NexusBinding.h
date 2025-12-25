/**
 * NexusBinding.h - Device Bindings and Scenes
 * 
 * Manages relationships between endpoints:
 * - Button → Relay bindings
 * - Scenes (multiple actions)
 * - Groups (multiple targets)
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_BINDING_H
#define NEXUS_BINDING_H

#include <Arduino.h>
#include "NexusMessage.h"
#include "NexusConfig.h"

// ============================================================================
// BINDING STRUCTURE - Link between endpoints
// ============================================================================

/**
 * NexusBinding - One-to-many endpoint binding
 * 
 * Example: Button 1 → [Relay 1, Relay 2, Relay 3]
 */
struct NexusBinding {
  NexusPath source;           // Source endpoint (e.g., button)
  NexusPath targets[8];       // Target endpoints (e.g., relays)
  uint8_t targetCount;        // How many targets (0-8)
  
  // Metadata
  String label;               // Binding name ("Living Room Lights")
  bool enabled;               // Is binding active?
  
  // Constructor
  NexusBinding() : targetCount(0), label(""), enabled(true) {}
  
  NexusBinding(const NexusPath& src) 
    : source(src), targetCount(0), label(""), enabled(true) {}
  
  /**
   * Add target to binding
   */
  bool addTarget(const NexusPath& target) {
    if (targetCount >= 8) return false;  // Max 8 targets
    
    targets[targetCount++] = target;
    return true;
  }
  
  /**
   * Remove target from binding
   */
  bool removeTarget(const NexusPath& target) {
    for (uint8_t i = 0; i < targetCount; i++) {
      if (targets[i].matches(target)) {
        // Shift remaining targets
        for (uint8_t j = i; j < targetCount - 1; j++) {
          targets[j] = targets[j + 1];
        }
        targetCount--;
        return true;
      }
    }
    return false;
  }
  
  /**
   * Check if has any targets
   */
  bool hasTargets() const {
    return (targetCount > 0);
  }
  
  /**
   * Convert to JSON string
   */
  String toJSON() const {
    JsonDocument doc;
    
    // Source
    JsonObject srcObj = doc["src"].to<JsonObject>();
    srcObj["node"] = source.nodeId;
    srcObj["ep"] = source.endpoint;
    srcObj["cl"] = source.cluster;
    
    // Targets
    JsonArray targetsArr = doc["targets"].to<JsonArray>();
    for (uint8_t i = 0; i < targetCount; i++) {
      JsonObject tgtObj = targetsArr.add<JsonObject>();
      tgtObj["node"] = targets[i].nodeId;
      tgtObj["ep"] = targets[i].endpoint;
      tgtObj["cl"] = targets[i].cluster;
    }
    
    // Metadata
    if (label.length() > 0) {
      doc["label"] = label;
    }
    doc["enabled"] = enabled;
    
    String output;
    serializeJson(doc, output);
    return output;
  }
  
  /**
   * Parse from JSON string
   */
  static NexusBinding fromJSON(const String& json) {
    NexusBinding binding;
    JsonDocument doc;
    
    DeserializationError error = deserializeJson(doc, json);
    if (error) return binding;
    
    // Source
    if (doc["src"].is<JsonObject>()) {
      JsonObject srcObj = doc["src"];
      binding.source.nodeId = srcObj["node"].as<NexusNodeId>();
      binding.source.endpoint = srcObj["ep"].as<NexusEndpointId>();
      binding.source.cluster = srcObj["cl"];
    }
    
    // Targets
    if (doc["targets"].is<JsonArray>()) {
      JsonArray targetsArr = doc["targets"];
      for (JsonObject tgtObj : targetsArr) {
        if (binding.targetCount >= 8) break;
        
        NexusPath target;
        target.nodeId = tgtObj["node"].as<NexusNodeId>();
        target.endpoint = tgtObj["ep"].as<NexusEndpointId>();
        target.cluster = tgtObj["cl"];
        binding.targets[binding.targetCount++] = target;
      }
    }
    
    // Metadata
    if (doc["label"].is<const char*>()) {
      binding.label = doc["label"].as<String>();
    }
    binding.enabled = doc["enabled"] | true;
    
    return binding;
  }
};

// ============================================================================
// SCENE STRUCTURE - Multiple coordinated actions
// ============================================================================

/**
 * SceneAction - One action in a scene
 */
struct SceneAction {
  NexusPath target;         // Which endpoint
  String attribute;         // What attribute ("on", "brightness")
  JsonVariant value;        // What value
  uint16_t delayMs;         // Delay before this action (ms)
  
  SceneAction() : attribute(""), delayMs(0) {}
  
  SceneAction(const NexusPath& tgt, const String& attr, JsonVariant val, uint16_t delay = 0)
    : target(tgt), attribute(attr), value(val), delayMs(delay) {}
};

/**
 * NexusScene - Collection of actions
 * 
 * Example: "Movie Mode"
 *   - Turn off ceiling light
 *   - Dim wall lights to 30%
 *   - Turn on TV bias lighting
 */
struct NexusScene {
  uint8_t sceneId;          // Scene number (1-255)
  String name;              // Scene name ("Movie Mode")
  SceneAction actions[16];  // Up to 16 actions
  uint8_t actionCount;      // How many actions
  
  // Constructor
  NexusScene() : sceneId(0), name(""), actionCount(0) {}
  
  NexusScene(uint8_t id, const String& _name) 
    : sceneId(id), name(_name), actionCount(0) {}
  
  /**
   * Add action to scene
   */
  bool addAction(const SceneAction& action) {
    if (actionCount >= 16) return false;
    
    actions[actionCount++] = action;
    return true;
  }
  
  /**
   * Add action (simplified)
   */
  bool addAction(const NexusPath& target, const String& attr, JsonVariant value, uint16_t delayMs = 0) {
    SceneAction action(target, attr, value, delayMs);
    return addAction(action);
  }
  
  /**
   * Convert to JSON
   */
  String toJSON() const {
    JsonDocument doc;
    
    doc["id"] = sceneId;
    doc["name"] = name;
    
    JsonArray actionsArr = doc["actions"].to<JsonArray>();
    for (uint8_t i = 0; i < actionCount; i++) {
      JsonObject actObj = actionsArr.add<JsonObject>();
      
      // Target
      JsonObject tgtObj = actObj["target"].to<JsonObject>();
      tgtObj["node"] = actions[i].target.nodeId;
      tgtObj["ep"] = actions[i].target.endpoint;
      tgtObj["cl"] = actions[i].target.cluster;
      
      // Attribute and value
      actObj["attr"] = actions[i].attribute;
      actObj["val"] = actions[i].value;
      actObj["delay"] = actions[i].delayMs;
    }
    
    String output;
    serializeJson(doc, output);
    return output;
  }
  
  /**
   * Parse from JSON
   */
  static NexusScene fromJSON(const String& json) {
    NexusScene scene;
    JsonDocument doc;
    
    DeserializationError error = deserializeJson(doc, json);
    if (error) return scene;
    
    scene.sceneId = doc["id"];
    scene.name = doc["name"].as<String>();
    
    if (doc["actions"].is<JsonArray>()) {
      JsonArray actionsArr = doc["actions"];
      for (JsonObject actObj : actionsArr) {
        if (scene.actionCount >= 16) break;
        
        SceneAction action;
        
        // Target
        if (actObj["target"].is<JsonObject>()) {
          JsonObject tgtObj = actObj["target"];
          action.target.nodeId = tgtObj["node"].as<NexusNodeId>();
          action.target.endpoint = tgtObj["ep"].as<NexusEndpointId>();
          action.target.cluster = tgtObj["cl"];
        }
        
        // Attribute and value
        action.attribute = actObj["attr"].as<String>();
        action.value = actObj["val"];
        action.delayMs = actObj["delay"] | 0;
        
        scene.actions[scene.actionCount++] = action;
      }
    }
    
    return scene;
  }
};

// ============================================================================
// BINDING MANAGER - Manages all bindings
// ============================================================================

/**
 * NexusBindingManager - Storage and lookup for bindings
 */
class NexusBindingManager {
private:
  NexusBinding bindings[NEXUS_MAX_BINDINGS];
  uint8_t bindingCount;
  
  NexusScene scenes[16];  // Up to 16 scenes
  uint8_t sceneCount;
  
public:
  NexusBindingManager() : bindingCount(0), sceneCount(0) {}
  
  /**
   * Add or update binding
   */
  bool addBinding(const NexusBinding& binding) {
    // Check if binding already exists for this source
    for (uint8_t i = 0; i < bindingCount; i++) {
      if (bindings[i].source.matches(binding.source)) {
        // Update existing
        bindings[i] = binding;
        return true;
      }
    }
    
    // Add new
    if (bindingCount >= NEXUS_MAX_BINDINGS) return false;
    
    bindings[bindingCount++] = binding;
    return true;
  }
  
  /**
   * Remove binding
   */
  bool removeBinding(const NexusPath& source) {
    for (uint8_t i = 0; i < bindingCount; i++) {
      if (bindings[i].source.matches(source)) {
        // Shift remaining bindings
        for (uint8_t j = i; j < bindingCount - 1; j++) {
          bindings[j] = bindings[j + 1];
        }
        bindingCount--;
        return true;
      }
    }
    return false;
  }
  
  /**
   * Find binding by source
   */
  NexusBinding* findBinding(const NexusPath& source) {
    for (uint8_t i = 0; i < bindingCount; i++) {
      if (bindings[i].source.matches(source)) {
        return &bindings[i];
      }
    }
    return nullptr;
  }
  
  /**
   * Get all bindings
   */
  const NexusBinding* getAllBindings(uint8_t& count) const {
    count = bindingCount;
    return bindings;
  }
  
  /**
   * Clear all bindings
   */
  void clearBindings() {
    bindingCount = 0;
  }
  
  /**
   * Add or update scene
   */
  bool addScene(const NexusScene& scene) {
    // Check if scene exists
    for (uint8_t i = 0; i < sceneCount; i++) {
      if (scenes[i].sceneId == scene.sceneId) {
        scenes[i] = scene;
        return true;
      }
    }
    
    // Add new
    if (sceneCount >= 16) return false;
    
    scenes[sceneCount++] = scene;
    return true;
  }
  
  /**
   * Find scene by ID
   */
  NexusScene* findScene(uint8_t sceneId) {
    for (uint8_t i = 0; i < sceneCount; i++) {
      if (scenes[i].sceneId == sceneId) {
        return &scenes[i];
      }
    }
    return nullptr;
  }
  
  /**
   * Get all scenes
   */
  const NexusScene* getAllScenes(uint8_t& count) const {
    count = sceneCount;
    return scenes;
  }
  
  /**
   * Clear all scenes
   */
  void clearScenes() {
    sceneCount = 0;
  }
};

#endif // NEXUS_BINDING_H
