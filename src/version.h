/**
 * NexusIO Version Information
 * 
 * This file contains version information for the NEXUS-IO library.
 * Update this file when releasing new versions.
 * 
 * V2 (2.0.0) - TCP + UDP Mesh Edition
 * - Simplified architecture: TCP primary, UDP mesh fallback
 * - Standardized 64-bit node IDs (IEEE 802.15.4)
 * - Human-readable node names
 * - Removed complex mesh routing (simple broadcast)
 * - TCP serial API fully backward compatible
 */

#ifndef NEXUS_VERSION_H
#define NEXUS_VERSION_H

// Version numbers (Semantic Versioning)
#define NEXUS_VERSION_MAJOR 2
#define NEXUS_VERSION_MINOR 0
#define NEXUS_VERSION_PATCH 0

// Version string
#define NEXUS_VERSION_STRING "2.0.0"
#define NEXUS_VERSION_NAME "V2 TCP+UDP Edition"

// Build information
#define NEXUS_BUILD_DATE __DATE__
#define NEXUS_BUILD_TIME __TIME__

// Protocol version
#define NEXUS_PROTOCOL_VERSION 1

// Release name
#define NEXUS_RELEASE_NAME "V3 Modular Edition"

// Features enabled in this build
#define NEXUS_FEATURE_WIFI           1
#define NEXUS_FEATURE_BLE            1  // Platform-dependent
#define NEXUS_FEATURE_HMAC           1
#define NEXUS_FEATURE_BINDINGS       1
#define NEXUS_FEATURE_MESH           1  // V3: Peer-to-peer mesh
#define NEXUS_FEATURE_RELIABLE       1  // V3: ACK/NACK/retry
#define NEXUS_FEATURE_NODE_ID_64BIT  1  // V3: IEEE 802.15.4 IDs
#define NEXUS_FEATURE_STORAGE   0  // v2.0.0
#define NEXUS_FEATURE_WEBUI     0  // v2.0.0
#define NEXUS_FEATURE_OTA       0  // v2.1.0
#define NEXUS_FEATURE_RULES     0  // v2.1.0
#define NEXUS_FEATURE_SCENES    0  // v2.1.0

// Platform support (defined by build system)
#if defined(NEXUS_ESP32)
  #define NEXUS_PLATFORM_NAME "ESP32"
  #define NEXUS_PLATFORM_BLE  1
#elif defined(NEXUS_ESP8266)
  #define NEXUS_PLATFORM_NAME "ESP8266"
  #define NEXUS_PLATFORM_BLE  0
#elif defined(NEXUS_AMB25)
  #define NEXUS_PLATFORM_NAME "AmebaD"
  #define NEXUS_PLATFORM_BLE  1
#else
  #define NEXUS_PLATFORM_NAME "Unknown"
  #define NEXUS_PLATFORM_BLE  0
#endif

// Helper macros
#define NEXUS_VERSION_AT_LEAST(major, minor, patch) \
  ((NEXUS_VERSION_MAJOR > (major)) || \
   (NEXUS_VERSION_MAJOR == (major) && NEXUS_VERSION_MINOR > (minor)) || \
   (NEXUS_VERSION_MAJOR == (major) && NEXUS_VERSION_MINOR == (minor) && NEXUS_VERSION_PATCH >= (patch)))

// Version as single integer for comparison
#define NEXUS_VERSION_INT ((NEXUS_VERSION_MAJOR * 10000) + (NEXUS_VERSION_MINOR * 100) + NEXUS_VERSION_PATCH)

// Function to get version string (implemented in NexusIO.cpp)
inline const char* getNexusVersion() {
  return NEXUS_VERSION_STRING;
}

// Function to get full version info
inline void printNexusVersion() {
  #if NEXUS_DEBUG
  Serial.println("=================================");
  Serial.print("NEXUS-IO v");
  Serial.print(NEXUS_VERSION_MAJOR);
  Serial.print(".");
  Serial.print(NEXUS_VERSION_MINOR);
  Serial.print(".");
  Serial.print(NEXUS_VERSION_PATCH);
  #ifdef NEXUS_RELEASE_NAME
  Serial.print(" (");
  Serial.print(NEXUS_RELEASE_NAME);
  Serial.print(")");
  #endif
  Serial.println();
  Serial.print("Platform: ");
  Serial.println(NEXUS_PLATFORM_NAME);
  Serial.print("Protocol: v");
  Serial.println(NEXUS_PROTOCOL_VERSION);
  Serial.print("Build: ");
  Serial.print(NEXUS_BUILD_DATE);
  Serial.print(" ");
  Serial.println(NEXUS_BUILD_TIME);
  Serial.println("=================================");
  #endif
}

#endif // NEXUS_VERSION_H
