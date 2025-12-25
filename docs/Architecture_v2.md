# NEXUS-IO V2 Architecture

## Overview

**Version 2.0.0** simplifies the architecture to focus on two communication methods:

1. **TCP (Primary)**: Mobile app connects directly to devices via TCP on port 8088
2. **UDP Mesh (Fallback)**: Simple broadcast mesh between devices on the same subnet

This removes the complex mesh routing, peer tracking, and reliable delivery system from V1, while keeping the **TCP serial API fully backward compatible** with existing mobile apps.

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────┐
│                     MOBILE APP                              │
│                  (TCP Client on :8088)                      │
└────────────────────────┬────────────────────────────────────┘
                         │ TCP (Primary)
                         ▼
┌─────────────────────────────────────────────────────────────┐
│                   WiFi NETWORK                              │
└────────┬────────────────┬────────────────┬──────────────────┘
         │                │                │
    TCP  │           TCP  │           TCP  │
         ▼                ▼                ▼
   ┌──────────┐    ┌──────────┐    ┌──────────┐
   │ Device 1 │◄──►│ Device 2 │◄──►│ Device 3 │
   │  :8088   │    │  :8088   │    │  :8088   │
   └──────────┘    └──────────┘    └──────────┘
         ▲                ▲                ▲
         └────────────────┴────────────────┘
                    UDP Mesh (Fallback)
                   Broadcast :32108
```

## Why This Change?

### Problems with V1 Mesh
- Complex routing tables and peer tracking
- Memory overhead from ACK/retry queues
- Difficult to debug message flow
- Root/Subroot roles were confusing
- BLE mesh was unused in practice

### Benefits of V2
- **Simpler**: Just TCP + UDP broadcast
- **Smaller**: ~50% less code and RAM
- **Debuggable**: Easy to trace messages
- **Compatible**: TCP API unchanged for apps
- **Reliable**: TCP is inherently reliable

## Components

### NexusTransport
Handles all network communication:
- WiFi connection
- UDP broadcast for mesh
- No BLE (saves RAM and complexity)

```cpp
class NexusTransport {
  bool setupWiFi(ssid, password);
  bool beginUDP(port);
  bool sendUDP(json);           // Broadcast
  bool sendUDP(json, targetIP); // Unicast
  void processUDP();            // Call in loop()
};
```

### NexusIO
Main library interface:
- Node ID generation (64-bit from MAC)
- Human-readable names
- Endpoint management
- Message handlers

```cpp
class NexusIO {
  bool begin(ssid, password, fabricKey, role);
  void loop();
  
  // Messaging (UDP mesh)
  bool sendSet(dst, ep, cluster, attr, value);
  bool sendToggle(dst, ep, cluster);
  bool sendReport(ep, cluster, attr, value);
  void announce();
  
  // Event handlers
  void onSet(handler);
  void onToggle(handler);
  void onReport(handler);
  void onHello(handler);
};
```

### NexusDeviceServer
TCP server for mobile app control (unchanged from V1):

```cpp
class NexusDeviceServer {
  bool begin(reportingPtr, heartbeatSeconds);
  void loop();
  void setHandlers(onSet, onToggle, onGet);
  void setCustomHandler(onCustom);
};
```

## TCP Command Reference

All TCP commands remain **100% backward compatible**:

| Command | Response |
|---------|----------|
| `PING` | `{"ok":true,"msg":"PONG"}` |
| `STATUS` | `{"ok":true,"data":{"ip":"...","id":"...","name":"..."}}` |
| `NODES` | `{"ok":true,"data":[...]}` |
| `RELAYS` | `{"ok":true,"data":[{"ep":1,"value":0,"state":"OFF"},...]}`|
| `SET <ep> <val>` | `{"ok":true,"data":{"ep":1,"value":1,"state":"ON"}}` |
| `TOGGLE <ep>` | `{"ok":true,"data":{"ep":1,"value":1,"state":"ON"}}` |
| `GET <ep>` | `{"ok":true,"data":{"ep":1,"value":0,"state":"OFF"}}` |
| `REPORTING ON\|OFF` | `{"ok":true,"msg":"reporting=ON"}` |
| `HEARTBEAT <sec>` | `{"ok":true,"msg":"heartbeat=30s"}` |
| `HELP` | List of commands |

### Provisioning Commands (via custom handler)

| Command | Description |
|---------|-------------|
| `WIFI.STATUS` | Get WiFi mode and IPs |
| `WIFI.SET <ssid> <pass>` | Save WiFi credentials |
| `WIFI.GET` | Get saved SSID |
| `WIFI.JOIN` | Connect to saved WiFi |
| `WIFI.AP ON [ssid] [pass]` | Start AP |
| `WIFI.AP OFF` | Stop AP |
| `NAME <name>` | Set device name |
| `SAVE` | Save config to flash |
| `REBOOT` | Restart device |

## Platform Support

| Platform | WiFi | UDP Mesh | TCP | BLE |
|----------|------|----------|-----|-----|
| ESP32 | ✅ | ✅ | ✅ | ❌ (removed) |
| ESP8266 | ✅ | ✅ | ✅ | N/A |
| AMB25/26 | ✅ | ✅ | ✅ | ❌ (removed) |

## Migration from V1

### What Changed
1. Removed: `NexusMesh.h`, `NexusReliable.h`, `NexusMessageHandler.h`
2. Simplified: `NexusTransport.h` (no BLE)
3. Simplified: `NexusIO.h` (no mesh routing)
4. Removed: `getMesh()`, `getReliable()` methods
5. Removed: `sendSet(..., reliable)` parameter

### What's the Same
- All TCP commands work identically
- Node IDs and names work the same
- Endpoint and cluster system unchanged
- Message handlers unchanged
- NexusDeviceServer unchanged
- NexusProvisioning unchanged

### Code Changes

**V1:**
```cpp
Nexus.begin(ssid, pass, key, ROLE_LEAF);
Nexus.sendSet(dst, ep, CL_ONOFF, "on", 1, true);  // reliable=true
Nexus.getMesh().getStats(active, total, routes);
```

**V2:**
```cpp
Nexus.begin(ssid, pass, key, ROLE_LEAF);          // Same!
Nexus.sendSet(dst, ep, CL_ONOFF, "on", 1);        // No reliable param
// getMesh() removed - not needed
```

## Examples

### Recommended: LeafRelayButton_v4
All-in-one device with TCP server + UDP mesh. Mobile app connects directly.

### Gateway_v4
Optional central gateway for multi-device control. Tracks devices and relays commands.

### LeafRelay_v4
Simple relay-only device.

## Archived Files

Old V1 mesh files moved to `src/_archive_mesh_v1/`:
- NexusMesh.h
- NexusReliable.h
- NexusMessageHandler.h/.cpp
- NexusGateway.h/.cpp
- Old NexusTransport.h/.cpp
- Old NexusIO.h/.cpp
