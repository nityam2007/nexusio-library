/**
 * NexusTransport.h - Simplified WiFi Transport Layer (TCP + UDP Mesh)
 * 
 * Architecture:
 * - TCP: Primary control from mobile app (via NexusDeviceServer)
 * - UDP Broadcast: Simple mesh between devices (fallback relay)
 * 
 * No complex routing - just broadcast on same subnet.
 * 
 * Version: 2.0.0
 */

#ifndef NEXUS_TRANSPORT_H
#define NEXUS_TRANSPORT_H

#include <Arduino.h>
#include "NexusConfig.h"
#include "NexusPlatform.h"

#if defined(NEXUS_ESP32) || defined(NEXUS_ESP8266) || defined(NEXUS_AMB25)
  #include <WiFiUdp.h>
#endif

// TransportType is defined in NexusConfig.h

/**
 * NexusTransport - Simplified network communication
 * 
 * - WiFi connection management
 * - UDP broadcast for device mesh
 * - No BLE (keeps it simple and RAM-efficient)
 */
class NexusTransport {
public:
  // Callback for received UDP messages
  typedef std::function<void(const String& json, IPAddress senderIP)> UdpReceiveCallback;
  
  NexusTransport();
  
  // WiFi Setup
  bool setupWiFi(const char* ssid, const char* password, uint32_t timeoutMs = 15000);
  bool isWiFiConnected() const;
  void disconnect();
  
  // UDP Mesh (device-to-device)
  bool beginUDP(uint16_t port = NEXUS_UDP_PORT);
  void stopUDP();
  bool sendUDP(const String& json);                    // Broadcast to all devices
  bool sendUDP(const String& json, IPAddress target);  // Send to specific IP
  void processUDP();                                    // Call in loop()
  
  // Callbacks
  void onUdpReceive(UdpReceiveCallback cb) { _udpCallback = cb; }
  
  // Status
  String getLocalIP() const;
  String getMacAddress() const;
  IPAddress getBroadcastIP() const;
  
private:
  WiFiUDP _udp;
  uint16_t _udpPort;
  bool _udpReady;
  bool _wifiReady;
  UdpReceiveCallback _udpCallback;
  
  // Prevent processing own messages
  IPAddress _localIP;
};

#endif // NEXUS_TRANSPORT_H
