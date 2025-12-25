/**
 * NexusConfig.h - Constants, Aliases, and Configuration
 * 
 * All constants and type aliases in one place!
 * Makes code super readable and easy to configure.
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_CONFIG_H
#define NEXUS_CONFIG_H

#include <Arduino.h>
#include <functional>

// ============================================================================
// PLATFORM AUTO-DETECTION
// ============================================================================

// Auto-detect platform based on Arduino board definitions
#if !defined(NEXUS_ESP32) && !defined(NEXUS_ESP8266) && !defined(NEXUS_AMB25)
  #if defined(ESP32) || defined(ARDUINO_ARCH_ESP32)
    #define NEXUS_ESP32
  #elif defined(ESP8266) || defined(ARDUINO_ARCH_ESP8266)
    #define NEXUS_ESP8266
  #elif defined(BOARD_RTL8720DN) || defined(BOARD_RTL8721D) || defined(BOARD_RTL8720DF) || defined(CONFIG_PLATFORM_8721D) || defined(ARDUINO_AMEBA)
    #define NEXUS_AMB25
  #endif
#endif

// ============================================================================
// PLATFORM-SPECIFIC INCLUDES
// ============================================================================

#if defined(NEXUS_ESP32)
  #include <WiFi.h>
  #include <WiFiUdp.h>
  #include <ArduinoJson.h>
#elif defined(NEXUS_ESP8266)
  #include <ESP8266WiFi.h>
  #include <WiFiUdp.h>
  #include <ArduinoJson.h>
#elif defined(NEXUS_AMB25)
  #include <WiFi.h>
  #include <WiFiUdp.h>
  #include <ArduinoJson.h>  // Ameba has ArduinoJson in cores/ambd/
#endif

// ============================================================================
// PROTOCOL VERSION & NETWORK
// ============================================================================

// Protocol version
constexpr uint8_t NEXUS_PROTOCOL_VERSION = 1;

// Network ports
constexpr uint16_t NEXUS_UDP_PORT = 32108;
constexpr uint16_t NEXUS_TCP_PORT = 32109;

// Multicast address for discovery
constexpr char NEXUS_MULTICAST_ADDR[] = "224.0.0.251";
constexpr uint16_t NEXUS_MULTICAST_PORT = 32108;

// BLE UUIDs
constexpr char NEXUS_BLE_SERVICE_UUID[] = "0000fff0-0000-1000-8000-00805f9b34fb";
constexpr char NEXUS_BLE_CHAR_UUID[]    = "0000fff1-0000-1000-8000-00805f9b34fb";

// ============================================================================
// TIMING CONSTANTS
// ============================================================================

// Heartbeat interval (milliseconds)
constexpr uint32_t NEXUS_HEARTBEAT_INTERVAL_MS = 30000;  // 30 seconds

// Retry settings
constexpr uint8_t  NEXUS_RETRY_COUNT = 3;
constexpr uint16_t NEXUS_RETRY_DELAY_MS = 500;

// Discovery timeout
constexpr uint32_t NEXUS_DISCOVERY_TIMEOUT_MS = 5000;

// Message timeout
constexpr uint32_t NEXUS_MESSAGE_TIMEOUT_MS = 3000;

// ============================================================================
// NODE IDENTIFICATION
// ============================================================================

// Node ID format: 64-bit IEEE 802.15.4 Extended Address
// Represented as 16-character hex string (e.g., "00124B00019C2EE1")
constexpr size_t NEXUS_NODE_ID_LENGTH = 16;

// Human-readable node name (optional)
// Format: alphanumeric + dash/underscore, max 32 chars
// Examples: "relay-node-1", "button-bedroom", "root-controller"
constexpr size_t NEXUS_NODE_NAME_MAX = 32;

// Endpoint ID format: 1-255 (0 reserved for device)
constexpr uint8_t NEXUS_ENDPOINT_MIN = 1;
constexpr uint8_t NEXUS_ENDPOINT_MAX = 255;

// ============================================================================
// BUFFER SIZES
// ============================================================================

// Maximum message size
constexpr size_t NEXUS_MAX_MESSAGE_SIZE = 512;

// Maximum bindings
constexpr size_t NEXUS_MAX_BINDINGS = 32;

// Maximum endpoints per node
constexpr size_t NEXUS_MAX_ENDPOINTS = 16;

// Maximum peer tracking for mesh routing
// Tip: Reducing this lowers static RAM usage on constrained boards (AmebaD)
constexpr size_t NEXUS_MAX_PEERS = 16;

// ============================================================================
// MESSAGE TYPES
// ============================================================================

/**
 * Message Type - What kind of message is this?
 * 
 * Using enum class for type safety!
 */
enum class MessageType : uint8_t {
  INVALID   = 255, // Invalid/unknown message
  HELLO     = 0,  // Node announcement
  GET       = 1,  // Read endpoint state
  SET       = 2,  // Write endpoint state
  REPORT    = 3,  // Endpoint state change notification
  TOGGLE    = 4,  // Flip endpoint state
  DISCOVER  = 5,  // Network discovery
  BIND      = 6,  // Create binding between endpoints
  UNBIND    = 7,  // Remove binding
  SCENE     = 8,  // Execute scene
  ACK       = 9,  // Acknowledgment
  ERROR     = 10  // Error response
};

// Backward compatibility alias (old code uses plain enum)
using NexusMessageType = MessageType;
constexpr auto MSG_INVALID  = MessageType::INVALID;
constexpr auto MSG_HELLO    = MessageType::HELLO;
constexpr auto MSG_GET      = MessageType::GET;
constexpr auto MSG_SET      = MessageType::SET;
constexpr auto MSG_REPORT   = MessageType::REPORT;
constexpr auto MSG_TOGGLE   = MessageType::TOGGLE;
constexpr auto MSG_DISCOVER = MessageType::DISCOVER;
constexpr auto MSG_BIND     = MessageType::BIND;
constexpr auto MSG_UNBIND   = MessageType::UNBIND;
constexpr auto MSG_SCENE    = MessageType::SCENE;
constexpr auto MSG_ACK      = MessageType::ACK;
constexpr auto MSG_ERROR    = MessageType::ERROR;

// ============================================================================
// NODE ROLES
// ============================================================================

/**
 * Node Role - What is this device's job in the network?
 */
enum class NodeRole : uint8_t {
  AUTO    = 0,  // Auto-detect role (default)
  ROOT    = 1,  // Controller with storage and routing
  SUBROOT = 2,  // Secondary controller, can forward messages
  LEAF    = 3   // End device (sensors, switches, relays)
};

// Backward compatibility
using NexusRole = NodeRole;
constexpr auto ROLE_AUTO    = NodeRole::AUTO;
constexpr auto ROLE_ROOT    = NodeRole::ROOT;
constexpr auto ROLE_SUBROOT = NodeRole::SUBROOT;
constexpr auto ROLE_LEAF    = NodeRole::LEAF;

// ============================================================================
// CLUSTER TYPES (Device Capabilities)
// ============================================================================

/**
 * Cluster - What can this endpoint do?
 * 
 * Like ZigBee clusters - defines endpoint behavior
 * Note: Using regular enum (not enum class) for implicit uint16_t conversion
 */
enum ClusterType : uint16_t {
  CL_ONOFF       = 0,  // ON/OFF control (relays, lights)
  CL_LEVEL       = 1,  // Dimming, brightness (0-100%)
  CL_COLOR       = 2,  // RGB color control
  CL_TEMPERATURE = 3,  // Temperature sensor
  CL_HUMIDITY    = 4,  // Humidity sensor
  CL_MOTION      = 5,  // Motion/occupancy sensor
  CL_DOOR        = 6,  // Door/window contact sensor
  CL_BUTTON      = 7,  // Button/switch input
  CL_SCENE       = 8   // Scene controller
};

// Backward compatibility
using NexusCluster = ClusterType;

// ============================================================================
// TRANSPORT TYPES
// ============================================================================

/**
 * Transport - How is message sent?
 */
enum class TransportType : uint8_t {
  UDP = 0,  // WiFi UDP (default, fast, local network)
  BLE = 1,  // Bluetooth Low Energy (mesh, low power)
  TCP = 2   // WiFi TCP (reliable, for large data)
};

// Backward compatibility - use TransportType directly
constexpr auto TRANSPORT_UDP  = TransportType::UDP;
constexpr auto TRANSPORT_WIFI = TransportType::UDP;  // Alias
constexpr auto TRANSPORT_BLE  = TransportType::BLE;
constexpr auto TRANSPORT_TCP  = TransportType::TCP;

// ============================================================================
// TYPE ALIASES - Makes code readable!
// ============================================================================

// Forward declarations
struct NexusPath;
struct NexusMessage;
struct NexusBinding;
class NexusIO;

// Function callback types (clear and readable!)
using MessageHandler = std::function<void(const NexusMessage&)>;
using StateChangeHandler = std::function<void(uint8_t endpoint, const char* attr, int value)>;
using DiscoveryHandler = std::function<void(uint32_t nodeId, NodeRole role)>;
using ErrorHandler = std::function<void(const char* error)>;

// Numeric types (makes intent clear)
using NodeId = uint32_t;      // 32-bit device ID
using EndpointId = uint8_t;   // Endpoint number (0-15)
using AttributeValue = int;   // Attribute value (int for simplicity)

// ============================================================================
// PLATFORM-SPECIFIC SETTINGS
// ============================================================================

#if defined(NEXUS_ESP32)
  // ESP32 settings
  constexpr size_t NEXUS_STACK_SIZE = 8192;
  #ifndef NEXUS_HAS_BLE
    #define NEXUS_HAS_BLE 1
  #endif
  #ifndef NEXUS_HAS_WIFI
    #define NEXUS_HAS_WIFI 1
  #endif
  
#elif defined(NEXUS_ESP8266)
  // ESP8266 settings (more limited)
  constexpr size_t NEXUS_STACK_SIZE = 4096;
  #ifndef NEXUS_HAS_BLE
    #define NEXUS_HAS_BLE 0
  #endif
  #ifndef NEXUS_HAS_WIFI
    #define NEXUS_HAS_WIFI 1
  #endif
  
#elif defined(NEXUS_AMB25)
  // AmebaD settings
  constexpr size_t NEXUS_STACK_SIZE = 8192;
  // Disable BLE on AmebaD by default to avoid API mismatches and reduce RAM
  #ifndef NEXUS_HAS_BLE
    #define NEXUS_HAS_BLE 0
  #endif
  #ifndef NEXUS_HAS_WIFI
    #define NEXUS_HAS_WIFI 1
  #endif
  
#else
  #error "Unknown platform"
#endif

// ============================================================================
// DEBUG & LOGGING
// ============================================================================

// Enable/disable debug output (default: disabled to avoid serial flooding)
#ifndef NEXUS_DEBUG
  #define NEXUS_DEBUG 0  // 1 = enabled, 0 = disabled
#endif

// Debug macros (only compile if NEXUS_DEBUG enabled)
#if NEXUS_DEBUG
  #define NEXUS_LOG(...)    Serial.printf(__VA_ARGS__)
  #define NEXUS_LOGLN(...)  Serial.println(__VA_ARGS__)
#else
  #define NEXUS_LOG(...)    // No-op
  #define NEXUS_LOGLN(...)  // No-op
#endif

// ============================================================================
// FEATURE FLAGS
// ============================================================================

// Enable/disable features (saves memory if not needed)
#ifndef NEXUS_ENABLE_SCENES
  #define NEXUS_ENABLE_SCENES 1
#endif

#ifndef NEXUS_ENABLE_BINDINGS
  #define NEXUS_ENABLE_BINDINGS 1
#endif

#ifndef NEXUS_ENABLE_DISCOVERY
  #define NEXUS_ENABLE_DISCOVERY 1
#endif

#ifndef NEXUS_ENABLE_ENCRYPTION
  #define NEXUS_ENABLE_ENCRYPTION 0  // Disabled by default (saves memory)
#endif

// ============================================================================
// PIN DEFINITIONS (Platform-specific safe GPIO)
// ============================================================================

#if defined(NEXUS_ESP32)
  // ESP32 safe GPIO pins (19 total)
  constexpr uint8_t SAFE_GPIO_PINS[] = {
    2, 4, 5, 12, 13, 14, 15, 16, 17, 18, 19, 
    21, 22, 23, 25, 26, 27, 32, 33
  };
  constexpr size_t NUM_SAFE_GPIO = 19;
  
#elif defined(NEXUS_ESP8266)
  // ESP8266 safe GPIO pins (5 super safe)
  constexpr uint8_t SAFE_GPIO_PINS[] = {4, 5, 12, 13, 14};
  constexpr size_t NUM_SAFE_GPIO = 5;
  
  // NodeMCU pin mapping (for reference)
  constexpr uint8_t D0 = 16;
  constexpr uint8_t D1 = 5;
  constexpr uint8_t D2 = 4;
  constexpr uint8_t D3 = 0;
  constexpr uint8_t D4 = 2;
  constexpr uint8_t D5 = 14;
  constexpr uint8_t D6 = 12;
  constexpr uint8_t D7 = 13;
  constexpr uint8_t D8 = 15;
  
#elif defined(NEXUS_AMB25)
  // AmebaD safe GPIO pins (16 total)
  constexpr uint8_t SAFE_GPIO_PINS[] = {
    0, 1, 3, 4, 5, 8, 9, 10, 12, 13, 16, 17, 18, 21, 22, 23
  };
  constexpr size_t NUM_SAFE_GPIO = 16;
#endif

// ============================================================================
// DEFAULT VALUES
// ============================================================================

// Default WiFi reconnect interval
constexpr uint32_t DEFAULT_WIFI_RECONNECT_MS = 10000;

// Default BLE advertising interval
constexpr uint16_t DEFAULT_BLE_ADV_INTERVAL_MS = 1000;

// Default debounce time for inputs
constexpr uint16_t DEFAULT_DEBOUNCE_MS = 50;

// Default long press threshold
constexpr uint16_t DEFAULT_LONG_PRESS_MS = 1000;

// Default pulse duration
constexpr uint16_t DEFAULT_PULSE_MS = 500;

// ============================================================================
// HELPER MACROS
// ============================================================================

// Array size helper
#define NEXUS_ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))

// Stringify helper
#define NEXUS_STRINGIFY(x) #x
#define NEXUS_TOSTRING(x) NEXUS_STRINGIFY(x)

// Version string
#define NEXUS_VERSION_STRING \
  NEXUS_TOSTRING(NEXUS_VERSION_MAJOR) "." \
  NEXUS_TOSTRING(NEXUS_VERSION_MINOR) "." \
  NEXUS_TOSTRING(NEXUS_VERSION_PATCH)

// ============================================================================
// COMPILE-TIME CHECKS
// ============================================================================

// Ensure platform is defined
#if !defined(NEXUS_ESP32) && !defined(NEXUS_ESP8266) && !defined(NEXUS_AMB25)
  #error "No platform defined! Define NEXUS_ESP32, NEXUS_ESP8266, or NEXUS_AMB25"
#endif

// Ensure ArduinoJson is available
#ifndef ARDUINOJSON_VERSION
  #error "ArduinoJson library required! Install it from Library Manager."
#endif

// Check ArduinoJson version (need v6+)
#if ARDUINOJSON_VERSION_MAJOR < 6
  #error "ArduinoJson v6 or higher required!"
#endif

#endif // NEXUS_CONFIG_H
