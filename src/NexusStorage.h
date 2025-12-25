/**
 * NexusStorage.h - Platform-agnostic file system abstraction
 * 
 * Supports:
 * - ESP32: LittleFS
 * - ESP8266: LittleFS
 * - AmebaD: FlashMemory (built-in flash storage)
 * 
 * Usage:
 *   NexusStorage storage;
 *   storage.begin();
 *   storage.writeJSON("/config.json", jsonDoc);
 *   storage.readJSON("/config.json", jsonDoc);
 */

#ifndef NEXUS_STORAGE_H
#define NEXUS_STORAGE_H

#include <Arduino.h>
#include <ArduinoJson.h>

// Serial_printf macro for consistent formatting across platforms
#ifndef Serial_printf
  #define Serial_printf(fmt, ...) \
    do { \
      char _buf[256]; \
      snprintf(_buf, sizeof(_buf), fmt, ##__VA_ARGS__); \
      Serial.print(_buf); \
    } while(0)
#endif

// Platform-specific file system includes
#if defined(NEXUS_ESP32)
  #include <FS.h>
  #include <LittleFS.h>
  #define NEXUS_FS LittleFS
  #define NEXUS_FS_NAME "LittleFS"
  #define NEXUS_FS_AVAILABLE true
#elif defined(NEXUS_ESP8266)
  #include <FS.h>
  #include <LittleFS.h>
  #define NEXUS_FS LittleFS
  #define NEXUS_FS_NAME "LittleFS"
  #define NEXUS_FS_AVAILABLE true
#elif defined(NEXUS_AMB25)
  #include <FlashMemory.h>
  #define NEXUS_FS_NAME "FlashMemory"
  #define NEXUS_FS_AVAILABLE true
  // AmebaD flash storage settings
  #define AMB_FLASH_SECTOR_SIZE 4096
  #define AMB_CONFIG_ADDR 0x1F0000      // Config file location
  #define AMB_NODES_ADDR 0x1F1000       // Nodes file location
  #define AMB_BINDINGS_ADDR 0x1F2000    // Bindings file location
  #define AMB_BACKUP_ADDR 0x1F3000      // Backup location
  #define AMB_MAX_FILE_SIZE 4096        // Max size per file
#else
  #define NEXUS_FS_AVAILABLE false
  #define NEXUS_FS_NAME "None"
#endif

// Storage paths (used as keys for AmebaD)
#define NEXUS_CONFIG_DIR "/nexus"
#define NEXUS_CONFIG_FILE "/nexus/config.json"
#define NEXUS_NODES_FILE "/nexus/nodes.json"
#define NEXUS_BINDINGS_FILE "/nexus/bindings.json"
#define NEXUS_RULES_FILE "/nexus/rules.json"
#define NEXUS_BACKUP_DIR "/nexus/backup"

class NexusStorage {
public:
  NexusStorage() : _initialized(false), _totalBytes(0), _usedBytes(0) {}
  
  // Initialize file system
  bool begin() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      Serial.print("Initializing ");
      Serial.print(NEXUS_FS_NAME);
      Serial.print("...");
      
      if (!NEXUS_FS.begin()) {
        Serial.println(" FAILED!");
        Serial.println("Formatting file system...");
        
        if (!NEXUS_FS.format()) {
          Serial.println("Format failed!");
          return false;
        }
        
        if (!NEXUS_FS.begin()) {
          Serial.println("Mount after format failed!");
          return false;
        }
      }
      
      Serial.println(" OK");
      _initialized = true;
      updateStorageInfo();
      printStorageInfo();
      
      // Create directory structure
      createDirectories();
      
      return true;
      
    #elif defined(NEXUS_AMB25)
      Serial.print("Initializing ");
      Serial.print(NEXUS_FS_NAME);
      Serial.print("...");
      
      // FlashMemory needs base address and size (4KB sector)
      FlashMemory.begin(AMB_CONFIG_ADDR, AMB_FLASH_SECTOR_SIZE);
      
      Serial.println(" OK");
      _initialized = true;
      
      // Set storage info for AmebaD (4 sectors * 4KB each)
      _totalBytes = AMB_FLASH_SECTOR_SIZE * 4;  // Config, Nodes, Bindings, Backup
      _usedBytes = 0;  // Will be calculated on read
      
      printStorageInfo();
      
      return true;
      
    #else
      Serial.println("File system not available on this platform");
      return false;
    #endif
  }
  
  // End/unmount file system
  void end() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      if (_initialized) {
        NEXUS_FS.end();
        _initialized = false;
      }
    #endif
  }
  
  // Check if file exists
  bool exists(const char* path) {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      return NEXUS_FS.exists(path);
    #elif defined(NEXUS_AMB25)
      // Check if flash memory at this location has been written
      uint32_t addr = pathToAddress(path);
      if (addr == 0) return false;
      
      // Re-initialize FlashMemory to read from this address
      FlashMemory.begin(addr, AMB_FLASH_SECTOR_SIZE);
      FlashMemory.read();
      
      // Check first byte - 0xFF means empty, '{' or '[' means JSON
      return (FlashMemory.buf[0] != 0xFF);
    #else
      (void)path;  // Suppress unused warning
      return false;
    #endif
  }
  
  // Write string to file
  bool writeFile(const char* path, const String& content) {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      File file = NEXUS_FS.open(path, "w");
      if (!file) {
        Serial_printf("Failed to open file for writing: %s\n", path);
        return false;
      }
      
      size_t written = file.print(content);
      file.close();
      
      updateStorageInfo();
      return (written == content.length());
      
    #elif defined(NEXUS_AMB25)
      uint32_t addr = pathToAddress(path);
      if (addr == 0) {
        Serial_printf("Invalid path: %s\n", path);
        return false;
      }
      
      if (content.length() > AMB_MAX_FILE_SIZE) {
        Serial_printf("Content too large: %d bytes (max %d)\n", content.length(), AMB_MAX_FILE_SIZE);
        return false;
      }
      
      // Re-initialize FlashMemory for this address
      FlashMemory.begin(addr, AMB_FLASH_SECTOR_SIZE);
      
      // Clear buffer
      memset(FlashMemory.buf, 0xFF, AMB_FLASH_SECTOR_SIZE);
      
      // Copy content to buffer
      memcpy(FlashMemory.buf, content.c_str(), content.length());
      
      // Write to flash (will auto-erase)
      FlashMemory.update();
      
      Serial_printf("Wrote %d bytes to flash at 0x%lX\n", content.length(), (unsigned long)addr);
      updateStorageInfo();
      return true;
      
    #else
      (void)path;     // Suppress unused warnings
      (void)content;
      return false;
    #endif
  }
  
  // Read file to string
  String readFile(const char* path) {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      File file = NEXUS_FS.open(path, "r");
      if (!file) {
        Serial_printf("Failed to open file for reading: %s\n", path);
        return String();
      }
      
      String content;
      while (file.available()) {
        content += (char)file.read();
      }
      file.close();
      
      return content;
      
    #elif defined(NEXUS_AMB25)
      uint32_t addr = pathToAddress(path);
      if (addr == 0) {
        return String();
      }
      
      // Re-initialize FlashMemory for this address
      FlashMemory.begin(addr, AMB_FLASH_SECTOR_SIZE);
      FlashMemory.read();
      
      // Find null terminator or end of valid data
      size_t len = 0;
      for (size_t i = 0; i < AMB_FLASH_SECTOR_SIZE; i++) {
        if (FlashMemory.buf[i] == 0 || FlashMemory.buf[i] == 0xFF) break;
        len++;
      }
      
      if (len == 0) return String();
      
      // Convert to string
      String content;
      content.reserve(len + 1);
      for (size_t i = 0; i < len; i++) {
        content += (char)FlashMemory.buf[i];
      }
      
      return content;
      
    #else
      (void)path;  // Suppress unused warning
      return String();
    #endif
  }
  
  // Write JSON document to file
  bool writeJSON(const char* path, JsonDocument& doc) {
    String json;
    serializeJson(doc, json);
    return writeFile(path, json);
  }
  
  // Read JSON document from file
  bool readJSON(const char* path, JsonDocument& doc) {
    String content = readFile(path);
    if (content.length() == 0) {
      return false;
    }
    
    DeserializationError error = deserializeJson(doc, content);
    if (error) {
      Serial_printf("JSON parse error in %s: %s\n", path, error.c_str());
      return false;
    }
    
    return true;
  }
  
  // Delete file
  bool remove(const char* path) {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      bool result = NEXUS_FS.remove(path);
      if (result) {
        updateStorageInfo();
      }
      return result;
      
    #elif defined(NEXUS_AMB25)
      uint32_t addr = pathToAddress(path);
      if (addr == 0) return false;
      
      // Re-initialize FlashMemory for this address
      FlashMemory.begin(addr, AMB_FLASH_SECTOR_SIZE);
      
      // Fill buffer with 0xFF (erased state)
      memset(FlashMemory.buf, 0xFF, AMB_FLASH_SECTOR_SIZE);
      
      // Erase and write back
      FlashMemory.update();
      
      Serial_printf("Erased flash at 0x%lX\n", (unsigned long)addr);
      updateStorageInfo();
      return true;
      
    #else
      (void)path;  // Suppress unused warning
      return false;
    #endif
  }
  
  // List files in directory
  void listDir(const char* dirname [[maybe_unused]] = "/", uint8_t levels [[maybe_unused]] = 1) {
    #if defined(NEXUS_AMB25)
      (void)dirname;  // Suppress unused parameter warning
      (void)levels;
      Serial.println("Flash Storage Slots:");
      Serial_printf("  CONFIG  (0x%06lX): %s\n", (unsigned long)AMB_CONFIG_ADDR, exists(NEXUS_CONFIG_FILE) ? "Used" : "Empty");
      Serial_printf("  NODES   (0x%06lX): %s\n", (unsigned long)AMB_NODES_ADDR, exists(NEXUS_NODES_FILE) ? "Used" : "Empty");
      Serial_printf("  BINDINGS(0x%06lX): %s\n", (unsigned long)AMB_BINDINGS_ADDR, exists(NEXUS_BINDINGS_FILE) ? "Used" : "Empty");
      
      // Check backup slots
      char backupPath[64];
      for (int i = 0; i < 3; i++) {
        snprintf(backupPath, sizeof(backupPath), "%s/backup_%d.json", NEXUS_BACKUP_DIR, i);
        Serial_printf("  BACKUP%d (0x%06lX): %s\n", i, (unsigned long)(AMB_BACKUP_ADDR + (i * 0x400)), 
                     exists(backupPath) ? "Used" : "Empty");
      }
    #elif defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      Serial_printf("Listing directory: %s\n", dirname);
      
      #if defined(NEXUS_ESP32)
        File root = NEXUS_FS.open(dirname);
        if (!root || !root.isDirectory()) {
          Serial.println("Not a directory");
          return;
        }
        
        File file = root.openNextFile();
        while (file) {
          if (file.isDirectory()) {
            Serial.print("  DIR : ");
            Serial.println(file.name());
            if (levels > 1) {
              listDir(file.name(), levels - 1);
            }
          } else {
            Serial.print("  FILE: ");
            Serial.print(file.name());
            Serial.print("\t SIZE: ");
            Serial.println(file.size());
          }
          file = root.openNextFile();
        }
      #elif defined(NEXUS_ESP8266)
        Dir dir = NEXUS_FS.openDir(dirname);
        while (dir.next()) {
          Serial.print("  FILE: ");
          Serial.print(dir.fileName());
          Serial.print("\t SIZE: ");
          Serial.println(dir.fileSize());
        }
      #endif
    #endif
  }
  
  // Format file system (WARNING: deletes all data)
  bool format() {
    #if defined(NEXUS_AMB25)
      Serial.println("Erasing flash storage (this may take a while)...");
      
      // Erase each sector
      uint32_t addresses[] = {AMB_CONFIG_ADDR, AMB_NODES_ADDR, AMB_BINDINGS_ADDR, AMB_BACKUP_ADDR};
      for (int i = 0; i < 4; i++) {
        FlashMemory.begin(addresses[i], AMB_FLASH_SECTOR_SIZE);
        memset(FlashMemory.buf, 0xFF, AMB_FLASH_SECTOR_SIZE);
        FlashMemory.update();
      }
      
      Serial.println("Flash erase successful");
      updateStorageInfo();
      return true;
    #elif defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      Serial.println("Formatting file system (this may take a while)...");
      bool result = NEXUS_FS.format();
      if (result) {
        Serial.println("Format successful");
        updateStorageInfo();
      } else {
        Serial.println("Format failed");
      }
      return result;
    #else
      return false;
    #endif
  }
  
  // Get storage info
  void updateStorageInfo() {
    #if defined(NEXUS_AMEBAD)
      _totalBytes = AMB_SECTOR_SIZE * 4; // 4 sectors of 4KB each
      _usedBytes = 0;
      if (exists(NEXUS_CONFIG_FILE)) _usedBytes += AMB_SECTOR_SIZE;
      if (exists(NEXUS_NODES_FILE)) _usedBytes += AMB_SECTOR_SIZE;
      if (exists(NEXUS_BINDINGS_FILE)) _usedBytes += AMB_SECTOR_SIZE;
      // Check backup slots
      char backupPath[64];
      for (int i = 0; i < 3; i++) {
        snprintf(backupPath, sizeof(backupPath), "%s/backup_%d.json", NEXUS_BACKUP_DIR, i);
        if (exists(backupPath)) _usedBytes += 1024; // Approximate backup size
      }
    #elif defined(NEXUS_ESP32)
      _totalBytes = NEXUS_FS.totalBytes();
      _usedBytes = NEXUS_FS.usedBytes();
    #elif defined(NEXUS_ESP8266)
      FSInfo fs_info;
      NEXUS_FS.info(fs_info);
      _totalBytes = fs_info.totalBytes;
      _usedBytes = fs_info.usedBytes;
    #endif
  }
  
  void printStorageInfo() {
    #if defined(NEXUS_AMEBAD)
      Serial.println("Flash Storage Info:");
      Serial_printf("  Total: %u bytes (%.2f KB) - 4 sectors\n", _totalBytes, _totalBytes / 1024.0);
      Serial_printf("  Used:  %u bytes (%.2f KB)\n", _usedBytes, _usedBytes / 1024.0);
      Serial_printf("  Free:  %u bytes (%.2f KB)\n", 
                    _totalBytes - _usedBytes, 
                    (_totalBytes - _usedBytes) / 1024.0);
      Serial_printf("  Usage: %.1f%%\n", (_usedBytes * 100.0) / _totalBytes);
    #else
      Serial.println("File System Info:");
      Serial_printf("  Total: %u bytes (%.2f KB)\n", _totalBytes, _totalBytes / 1024.0);
      Serial_printf("  Used:  %u bytes (%.2f KB)\n", _usedBytes, _usedBytes / 1024.0);
      Serial_printf("  Free:  %u bytes (%.2f KB)\n", 
                    _totalBytes - _usedBytes, 
                    (_totalBytes - _usedBytes) / 1024.0);
      Serial_printf("  Usage: %.1f%%\n", (_usedBytes * 100.0) / _totalBytes);
    #endif
  }
  
  size_t getTotalBytes() const { return _totalBytes; }
  size_t getUsedBytes() const { return _usedBytes; }
  size_t getFreeBytes() const { return _totalBytes - _usedBytes; }
  bool isInitialized() const { return _initialized; }
  
private:
  bool _initialized;
  size_t _totalBytes;
  size_t _usedBytes;
  
  void createDirectories() {
    #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
      // Create main directory
      #if defined(NEXUS_ESP32)
        if (!NEXUS_FS.exists(NEXUS_CONFIG_DIR)) {
          NEXUS_FS.mkdir(NEXUS_CONFIG_DIR);
          Serial_printf("Created directory: %s\n", NEXUS_CONFIG_DIR);
        }
        if (!NEXUS_FS.exists(NEXUS_BACKUP_DIR)) {
          NEXUS_FS.mkdir(NEXUS_BACKUP_DIR);
          Serial_printf("Created directory: %s\n", NEXUS_BACKUP_DIR);
        }
      #endif
      // ESP8266 doesn't support mkdir, just create files
    #endif
  }

  #if defined(NEXUS_AMB25)
  // Map file path to flash address
  uint32_t pathToAddress(const char* path) {
    if (strcmp(path, NEXUS_CONFIG_FILE) == 0) {
      return AMB_CONFIG_ADDR;
    } else if (strcmp(path, NEXUS_NODES_FILE) == 0) {
      return AMB_NODES_ADDR;
    } else if (strcmp(path, NEXUS_BINDINGS_FILE) == 0) {
      return AMB_BINDINGS_ADDR;
    } else if (strstr(path, "backup") != NULL) {
      // Parse backup number from path (e.g., backup_0.json, backup_1.json)
      const char* numStart = strstr(path, "backup_");
      if (numStart) {
        int backupNum = atoi(numStart + 7); // Skip "backup_"
        if (backupNum >= 0 && backupNum < 3) {
          return AMB_BACKUP_ADDR + (backupNum * 0x400); // 1KB per backup slot
        }
      }
      return AMB_BACKUP_ADDR; // Default to first backup slot
    }
    return AMB_CONFIG_ADDR; // Default to config address
  }
  #endif
};

// ===== Configuration Manager =====
// Manages nodes, bindings, and system config
class NexusConfigManager {
public:
  NexusConfigManager(NexusStorage& storage);
  
  // Node registry structures
  struct NodeInfo {
    char nodeId[33];
    char nodeType[16];
    char room[32];
    uint32_t lastSeen;
    uint8_t endpointCount;
    
    struct Endpoint {
      char id[16];
      char type[16];
      char state[16];
    } endpoints[8];
  };
  
  struct Binding {
    char sourceNode[33];
    char sourceEndpoint[16];
    char targetNode[33];
    char targetEndpoint[16];
    char condition[16];
  };
  
  struct SystemConfig {
    char nodeId[33];
    char nodeType[16];
    char room[32];
    char wifiSSID[33];
    char wifiPassword[65];
    char networkKey[65];
    uint16_t meshPort;
    bool useEncryption;
  };
  
  // Node management
  bool saveNode(const NodeInfo& node);
  bool loadNode(const char* nodeId, NodeInfo& node);
  bool deleteNode(const char* nodeId);
  void listNodes();
  int getNodeCount();
  
  // Binding management  
  bool saveBinding(const Binding& binding);
  bool loadBinding(int index, Binding& binding);
  bool deleteBinding(int index);
  void listBindings();
  int getBindingCount();
  
  // Config management
  bool saveConfig(const SystemConfig& config);
  bool loadConfig(SystemConfig& config);
  void printConfig();
  
  // Backup/restore
  bool backup(const char* name = "auto");
  bool restore(const char* name = "auto");
  
private:
  NexusStorage& _storage;
};

#endif // NEXUS_STORAGE_H
