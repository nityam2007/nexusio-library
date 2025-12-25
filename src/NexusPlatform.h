/**
 * NexusPlatform.h - Platform Abstraction Layer
 * 
 * Handles differences between ESP32, ESP8266, and AmebaD automatically.
 * User doesn't need to worry about platform-specific code!
 * 
 * Version: 1.4.0
 */

#ifndef NEXUS_PLATFORM_H
#define NEXUS_PLATFORM_H

#include <Arduino.h>
#include "NexusConfig.h"

// ============================================================================
// PLATFORM DETECTION (already done in NexusConfig.h)
// ============================================================================

// Platforms defined: NEXUS_ESP32, NEXUS_ESP8266, NEXUS_AMB25
// Features defined: NEXUS_HAS_BLE, NEXUS_HAS_WIFI

// ============================================================================
// SERIAL PRINTF - Platform-agnostic printf
// ============================================================================

#if defined(NEXUS_AMB25)
  // AmebaD doesn't have Serial.printf, use wrapper
  #ifndef Serial_printf
    #define Serial_printf(fmt, ...) do { \
      char _buf[128]; \
      snprintf(_buf, sizeof(_buf), fmt, ##__VA_ARGS__); \
      Serial.print(_buf); \
    } while(0)
  #endif
#else
  // ESP32 and ESP8266 have Serial.printf
  #define Serial_printf Serial.printf
#endif

// ============================================================================
// WIFI ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic WiFi helper
 */
class NexusWiFiHelper {
public:
  /**
   * Check if WiFi is connected
   */
  static bool isConnected() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266) || defined(NEXUS_AMB25)
      return (WiFi.status() == WL_CONNECTED);
    #else
      return false;
    #endif
  }
  
  /**
   * Get local IP address
   */
  static String getLocalIP() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      return WiFi.localIP().toString();
    #elif defined(NEXUS_AMB25)
      // Ameba IPAddress doesn't have toString(), format manually
      IPAddress ip = WiFi.localIP();
      return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
    #else
      return "0.0.0.0";
    #endif
  }
  
  /**
   * Get MAC address
   */
  static String getMacAddress() {
    #if defined(NEXUS_ESP32)
      return WiFi.macAddress();
    #elif defined(NEXUS_ESP8266)
      return WiFi.macAddress();
    #elif defined(NEXUS_AMB25)
      uint8_t mac[6];
      WiFi.macAddress(mac);
      char macStr[18];
      snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
               mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
      return String(macStr);
    #else
      return "00:00:00:00:00:00";
    #endif
  }
  
  /**
   * Get RSSI (signal strength)
   */
  static int getRSSI() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266) || defined(NEXUS_AMB25)
      return WiFi.RSSI();
    #else
      return -100;
    #endif
  }
  
  /**
   * Get chip ID (for generating Node ID)
   */
  static uint32_t getChipId() {
    #if defined(NEXUS_ESP32)
      // ESP32: Use MAC address lower 4 bytes
      uint64_t mac = ESP.getEfuseMac();
      return (uint32_t)(mac & 0xFFFFFFFF);
      
    #elif defined(NEXUS_ESP8266)
      // ESP8266: Has dedicated chip ID
      return ESP.getChipId();
      
    #elif defined(NEXUS_AMB25)
      // AmebaD: Use MAC address
      uint8_t mac[6];
      WiFi.macAddress(mac);
      return ((uint32_t)mac[2] << 24) | 
             ((uint32_t)mac[3] << 16) | 
             ((uint32_t)mac[4] << 8) | 
             mac[5];
    #else
      return 0;
    #endif
  }
};

// ============================================================================
// GPIO ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic GPIO helper
 */
class NexusGPIOHelper {
public:
  /**
   * Check if pin is safe to use
   */
  static bool isSafePin(uint8_t pin) {
    #if defined(NEXUS_ESP32)
      // ESP32: Check against safe pin list
      for (size_t i = 0; i < NUM_SAFE_GPIO; i++) {
        if (SAFE_GPIO_PINS[i] == pin) return true;
      }
      return false;
      
    #elif defined(NEXUS_ESP8266)
      // ESP8266: Check against safe pin list
      for (size_t i = 0; i < NUM_SAFE_GPIO; i++) {
        if (SAFE_GPIO_PINS[i] == pin) return true;
      }
      return false;
      
    #elif defined(NEXUS_AMB25)
      // AmebaD: Check against safe pin list
      for (size_t i = 0; i < NUM_SAFE_GPIO; i++) {
        if (SAFE_GPIO_PINS[i] == pin) return true;
      }
      return false;
      
    #else
      return false;
    #endif
  }
  
  /**
   * Get platform-specific pin name
   */
  static String getPinName(uint8_t pin) {
    #if defined(NEXUS_ESP8266)
      // ESP8266: Convert to NodeMCU Dxx naming
      switch (pin) {
        case 16: return "D0";
        case 5:  return "D1";
        case 4:  return "D2";
        case 0:  return "D3";
        case 2:  return "D4";
        case 14: return "D5";
        case 12: return "D6";
        case 13: return "D7";
        case 15: return "D8";
        default: return "GPIO" + String(pin);
      }
    #else
      // ESP32, AmebaD: Just GPIO number
      return "GPIO" + String(pin);
    #endif
  }
};

// ============================================================================
// TIMER ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic timer helper
 */
class NexusTimerHelper {
public:
  /**
   * Get milliseconds since boot
   */
  static unsigned long getMillis() {
    return millis();
  }
  
  /**
   * Get microseconds since boot
   */
  static unsigned long getMicros() {
    return micros();
  }
  
  /**
   * Delay milliseconds
   */
  static void delayMs(unsigned long ms) {
    delay(ms);
  }
  
  /**
   * Delay microseconds
   */
  static void delayUs(unsigned long us) {
    delayMicroseconds(us);
  }
  
  /**
   * Yield to other tasks (for ESP8266)
   * Renamed to avoid conflict with Ameba's yield() macro
   */
  static void taskYield() {
    #if defined(NEXUS_ESP8266)
      ::yield();  // ESP8266 needs yield() in tight loops
    #elif defined(NEXUS_AMB25)
      delay(0);   // Ameba: yield via delay(0)
    #else
      // ESP32 handles this automatically
    #endif
  }
};

// ============================================================================
// MEMORY ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic memory helper
 */
class NexusMemoryHelper {
public:
  /**
   * Get free heap size
   */
  static size_t getFreeHeap() {
    #if defined(NEXUS_ESP32)
      return ESP.getFreeHeap();
    #elif defined(NEXUS_ESP8266)
      return ESP.getFreeHeap();
    #elif defined(NEXUS_AMB25)
      // AmebaD: Return approximate value
      return 200000;  // ~200KB typical free on AMB25
    #else
      return 0;
    #endif
  }
  
  /**
   * Get largest free block
   */
  static size_t getLargestFreeBlock() {
    #if defined(NEXUS_ESP32)
      return ESP.getMaxAllocHeap();
    #elif defined(NEXUS_ESP8266)
      return ESP.getMaxFreeBlockSize();
    #elif defined(NEXUS_AMB25)
      return 100000;  // Approximate
    #else
      return 0;
    #endif
  }
  
  /**
   * Get chip info
   */
  static String getChipInfo() {
    #if defined(NEXUS_ESP32)
      return "ESP32 @ " + String(ESP.getCpuFreqMHz()) + "MHz";
    #elif defined(NEXUS_ESP8266)
      return "ESP8266 @ " + String(ESP.getCpuFreqMHz()) + "MHz";
    #elif defined(NEXUS_AMB25)
      return "AmebaD RTL8720DN @ 200MHz";
    #else
      return "Unknown";
    #endif
  }
};

// ============================================================================
// RESET/REBOOT ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic reset helper
 */
class NexusResetHelper {
public:
  /**
   * Restart the device
   */
  static void restart() {
    #if defined(NEXUS_ESP32)
      ESP.restart();
    #elif defined(NEXUS_ESP8266)
      ESP.restart();
    #elif defined(NEXUS_AMB25)
      // AmebaD: Software reset
      NVIC_SystemReset();
    #endif
  }
  
  /**
   * Get reset reason
   */
  static String getResetReason() {
    #if defined(NEXUS_ESP32)
      return String(esp_reset_reason());
    #elif defined(NEXUS_ESP8266)
      return ESP.getResetReason();
    #elif defined(NEXUS_AMB25)
      return "Unknown";
    #else
      return "Unknown";
    #endif
  }
};

// ============================================================================
// RANDOM NUMBER ABSTRACTION
// ============================================================================

/**
 * Platform-agnostic random helper
 */
class NexusRandomHelper {
public:
  /**
   * Get random number (0 to max-1)
   */
  static uint32_t getRandom(uint32_t max) {
    #if defined(NEXUS_ESP32)
      return esp_random() % max;
    #elif defined(NEXUS_ESP8266)
      return RANDOM_REG32 % max;
    #elif defined(NEXUS_AMB25)
      return random(max);
    #else
      return random(max);
    #endif
  }
  
  /**
   * Get random bytes
   */
  static void getRandomBytes(uint8_t* buffer, size_t length) {
    #if defined(NEXUS_ESP32)
      esp_fill_random(buffer, length);
    #elif defined(NEXUS_ESP8266)
      for (size_t i = 0; i < length; i++) {
        buffer[i] = RANDOM_REG32 & 0xFF;
      }
    #elif defined(NEXUS_AMB25)
      for (size_t i = 0; i < length; i++) {
        buffer[i] = random(256);
      }
    #else
      for (size_t i = 0; i < length; i++) {
        buffer[i] = random(256);
      }
    #endif
  }
};

// ============================================================================
// PLATFORM INFO STRUCTURE
// ============================================================================

/**
 * Platform information
 */
struct NexusPlatformInfo {
  const char* platform;     // "ESP32", "ESP8266", "AmebaD"
  bool hasWiFi;             // WiFi supported?
  bool hasBLE;              // BLE supported?
  uint8_t safeGPIOCount;    // Number of safe GPIO pins
  size_t freeHeap;          // Free heap size
  String chipInfo;          // Chip information
  String macAddress;        // MAC address
  uint32_t chipId;          // Unique chip ID
  
  /**
   * Get current platform info
   */
  static NexusPlatformInfo get() {
    NexusPlatformInfo info;
    
    #if defined(NEXUS_ESP32)
      info.platform = "ESP32";
    #elif defined(NEXUS_ESP8266)
      info.platform = "ESP8266";
    #elif defined(NEXUS_AMB25)
      info.platform = "AmebaD";
    #else
      info.platform = "Unknown";
    #endif
    
    info.hasWiFi = NEXUS_HAS_WIFI;
    info.hasBLE = NEXUS_HAS_BLE;
    info.safeGPIOCount = NUM_SAFE_GPIO;
    info.freeHeap = NexusMemoryHelper::getFreeHeap();
    info.chipInfo = NexusMemoryHelper::getChipInfo();
    info.macAddress = NexusWiFiHelper::getMacAddress();
    info.chipId = NexusWiFiHelper::getChipId();
    
    return info;
  }
  
  /**
   * Print platform info
   */
  void print() const {
    Serial.println("═══════════════════════════════════════");
    Serial.println("         PLATFORM INFORMATION          ");
    Serial.println("═══════════════════════════════════════");
    Serial_printf("Platform:     %s\n", platform);
    Serial_printf("Chip:         %s\n", chipInfo.c_str());
    Serial_printf("Chip ID:      %08lX\n", (unsigned long)chipId);
    Serial_printf("MAC Address:  %s\n", macAddress.c_str());
    Serial_printf("WiFi:         %s\n", hasWiFi ? "✅ Yes" : "❌ No");
    Serial_printf("BLE:          %s\n", hasBLE ? "✅ Yes" : "❌ No");
    Serial_printf("Safe GPIO:    %d pins\n", safeGPIOCount);
    Serial_printf("Free Heap:    %zu bytes\n", freeHeap);
    Serial.println("═══════════════════════════════════════\n");
  }
};

#endif // NEXUS_PLATFORM_H
