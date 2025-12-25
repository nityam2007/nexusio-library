# NEXUS-IO Library

![Version](https://img.shields.io/badge/version-2.0.0-blue.svg)
![License](https://img.shields.io/badge/license-MIT-green.svg)
![Platforms](https://img.shields.io/badge/platforms-ESP32%20%7C%20ESP8266%20%7C%20AMB25-orange.svg)

**A simple, broker-free IoT automation library for ESP32, ESP8266, and Realtek AmebaD (RTL8720DF/AMB25).**

## Features

- **TCP Control** - Mobile app connects directly to devices on port 8088
- **UDP Mesh** - Device-to-device communication as fallback
- **No Cloud Required** - Pure local network, no internet needed
- **Multi-Platform** - ESP32, ESP8266, AMB25/26 (RTL8720DF)
- **Simple API** - Easy to use for relay control, buttons, sensors
- **Serial Console** - Built-in debugging and local control
- **WiFi Provisioning** - Configure WiFi via AP mode

## Quick Start

### Installation

1. Download or clone this repository
2. Copy to your Arduino libraries folder:
   ```
   ~/Arduino/libraries/nexus-io-library/
   ```
3. Install dependency: **ArduinoJson v7.0.0+** (via Library Manager)

### Basic Example

```cpp
#include <NexusIO.h>
#include <NexusDeviceServer.h>

const char* WIFI_SSID = "YourNetwork";
const char* WIFI_PASS = "YourPassword";

NexusDeviceServer server(8088);

void setup() {
  Serial.begin(115200);
  
  // Connect to WiFi and start mesh
  Nexus.begin(WIFI_SSID, WIFI_PASS, "my-key", ROLE_LEAF);
  Nexus.setNodeName("my-device");
  
  // Register relay endpoint
  Nexus.addEndpoint(1, CL_ONOFF, 12);  // EP1 on GPIO12
  
  // Start TCP server
  server.begin(nullptr, 30);
  server.setHandlers(
    [](uint8_t ep, int val) { digitalWrite(12, val); return true; },
    [](uint8_t ep) { digitalWrite(12, !digitalRead(12)); return true; },
    [](uint8_t ep, int& v) { v = digitalRead(12); return true; }
  );
}

void loop() {
  Nexus.loop();
  server.loop();
}
```

## TCP Commands

Connect to device IP on port 8088 (use telnet, netcat, or mobile app):

| Command | Response | Description |
|---------|----------|-------------|
| `PING` | `{"ok":true,"msg":"PONG"}` | Test connection |
| `STATUS` | `{"ok":true,"data":{...}}` | Device info |
| `RELAYS` | `{"ok":true,"data":[...]}` | All relay states |
| `SET 1 ON` | `{"ok":true}` | Turn relay 1 ON |
| `SET 1 OFF` | `{"ok":true}` | Turn relay 1 OFF |
| `TOGGLE 1` | `{"ok":true}` | Toggle relay 1 |
| `GET 1` | `{"ok":true,"data":{"ep":1,"value":1}}` | Get relay 1 state |

## Examples

| Example | Description |
|---------|-------------|
| `LeafRelay_v4` | 4-channel relay with TCP + mesh + serial console |
| `LeafRelayButton_v4` | 4 relays + 2 buttons with provisioning |
| `Gateway_v4` | Gateway to control multiple devices |
| `ESP8266_2Relays_2Buttons` | 2R+2B on safe GPIO pins |
| `ESP8266_5Relays_1Button` | 5 relays + master toggle button |

## Serial Console

All examples include serial commands (115200 baud):

```
ON 1       - Turn relay 1 ON
OFF 1      - Turn relay 1 OFF
TOGGLE 1   - Toggle relay 1
1          - Quick toggle relay 1
STATUS     - Show all states
IP         - Show network info
REBOOT     - Restart device
HELP       - Show commands
```

## Hardware Compatibility

### ESP8266 (NodeMCU)
- Safe GPIOs: D1(5), D2(4), D5(14), D6(12), D7(13)
- Avoid: D0(16) for buttons, D3(0)/D4(2) are boot-sensitive
- Serial: Keep RX/TX free for debugging

### ESP32
- Most GPIOs available (avoid 6-11 for flash)
- Use GPIO 25-27, 32-33 for relays

### AMB25/26 (RTL8720DF)
- Use PA_12 to PA_15, PA_21, PA_22
- Built-in WiFi, low power

## Architecture

```
┌──────────────────────────────────────────────┐
│              MOBILE APP                      │
│         (TCP client on port 8088)            │
└──────────────────┬───────────────────────────┘
                   │ TCP
         ┌─────────▼─────────┐
         │   NexusDeviceServer   │
         │   (each device)       │
         └─────────┬─────────┘
                   │
         ┌─────────▼─────────┐
         │     NexusIO       │
         │   (WiFi + Mesh)   │
         └─────────┬─────────┘
                   │ UDP (port 32108)
    ┌──────────────┼──────────────┐
    ▼              ▼              ▼
┌───────┐    ┌───────┐    ┌───────┐
│ Relay │    │ Relay │    │Button │
│ Node  │    │ Node  │    │ Node  │
└───────┘    └───────┘    └───────┘
```

## Dependencies

- [ArduinoJson](https://arduinojson.org/) v7.0.0 or later

## License

MIT License - see [LICENSE](LICENSE) file.

## Contributing

Issues and pull requests welcome at:
https://github.com/Nityam2007/nexusio-library
