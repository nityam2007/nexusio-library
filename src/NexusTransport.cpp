/**
 * NexusTransport.cpp - Simplified WiFi Transport Implementation
 * 
 * Version: 2.0.0
 */

#include "NexusTransport.h"

NexusTransport::NexusTransport() 
  : _udpPort(NEXUS_UDP_PORT),
    _udpReady(false),
    _wifiReady(false),
    _udpCallback(nullptr)
{}

bool NexusTransport::setupWiFi(const char* ssid, const char* password, uint32_t timeoutMs) {
  Serial_printf("[Transport] Connecting to WiFi: %s\n", ssid);
  
  #if defined(NEXUS_AMB25)
    WiFi.begin((char*)ssid, password);
  #else
    WiFi.begin(ssid, password);
  #endif
  
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Transport] WiFi connection failed!");
    return false;
  }
  
  _localIP = WiFi.localIP();
  _wifiReady = true;
  
  Serial_printf("[Transport] WiFi connected, IP: %s\n", getLocalIP().c_str());
  return true;
}

bool NexusTransport::isWiFiConnected() const {
  return _wifiReady && (WiFi.status() == WL_CONNECTED);
}

void NexusTransport::disconnect() {
  stopUDP();
  WiFi.disconnect();
  _wifiReady = false;
}

bool NexusTransport::beginUDP(uint16_t port) {
  if (!_wifiReady) {
    Serial.println("[Transport] WiFi not ready, cannot start UDP");
    return false;
  }
  
  _udpPort = port;
  
  #if defined(NEXUS_AMB25)
    // Ameba uses simple begin
    if (!_udp.begin(_udpPort)) {
      Serial.println("[Transport] UDP begin failed");
      return false;
    }
  #elif defined(NEXUS_ESP8266)
    // ESP8266 - use regular begin for broadcast
    if (!_udp.begin(_udpPort)) {
      Serial.println("[Transport] UDP begin failed");
      return false;
    }
  #elif defined(NEXUS_ESP32)
    // ESP32 - use regular begin for broadcast
    if (!_udp.begin(_udpPort)) {
      Serial.println("[Transport] UDP begin failed");
      return false;
    }
  #else
    if (!_udp.begin(_udpPort)) {
      Serial.println("[Transport] UDP begin failed");
      return false;
    }
  #endif
  
  _udpReady = true;
  Serial_printf("[Transport] UDP listening on port %d\n", _udpPort);
  return true;
}

void NexusTransport::stopUDP() {
  if (_udpReady) {
    _udp.stop();
    _udpReady = false;
  }
}

bool NexusTransport::sendUDP(const String& json) {
  // Broadcast to all devices on subnet
  return sendUDP(json, getBroadcastIP());
}

bool NexusTransport::sendUDP(const String& json, IPAddress target) {
  if (!_udpReady) return false;
  
  _udp.beginPacket(target, _udpPort);
  _udp.write((const uint8_t*)json.c_str(), json.length());
  return (_udp.endPacket() == 1);
}

void NexusTransport::processUDP() {
  if (!_udpReady) return;
  
  int packetSize = _udp.parsePacket();
  if (packetSize > 0) {
    char buffer[NEXUS_MAX_MESSAGE_SIZE];
    int len = _udp.read(buffer, sizeof(buffer) - 1);
    if (len > 0) {
      buffer[len] = '\0';
      IPAddress senderIP = _udp.remoteIP();
      
      // Ignore own messages
      if (senderIP != _localIP && _udpCallback) {
        _udpCallback(String(buffer), senderIP);
      }
    }
  }
}

String NexusTransport::getLocalIP() const {
  #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
    return WiFi.localIP().toString();
  #elif defined(NEXUS_AMB25)
    IPAddress ip = WiFi.localIP();
    return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
  #else
    return "0.0.0.0";
  #endif
}

String NexusTransport::getMacAddress() const {
  #if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266)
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

IPAddress NexusTransport::getBroadcastIP() const {
  // Subnet broadcast: x.x.x.255
  IPAddress broadcast = _localIP;
  broadcast[3] = 255;
  return broadcast;
}
