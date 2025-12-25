# Examples

## Main Examples (Recommended)

| Example | Platform | Description |
|---------|----------|-------------|
| **LeafRelay_v4** | ESP32/ESP8266/AMB25 | 4-channel relay controller with TCP + mesh + serial console |
| **LeafRelayButton_v4** | ESP32/ESP8266/AMB25 | 4 relays + 2 buttons with WiFi provisioning |
| **Gateway_v4** | ESP32/ESP8266/AMB25 | Gateway to control multiple devices on mesh |

## ESP8266-Specific Examples

| Example | Relays | Buttons | Notes |
|---------|--------|---------|-------|
| **ESP8266_2Relays_2Buttons** | 2 | 2 | Uses safest GPIO pins only |
| **ESP8266_5Relays_1Button** | 5 | 1 | Maximum relays, master toggle |
| **ESP8266_RelayMax** | 6 | 0 | Maximum relay count |
| **ESP8266_ButtonMax** | 0 | 6 | 6 buttons for remote control |
| **ESP8266_ButtonMax8_NoSerial** | 0 | 8 | Uses RX/TX as GPIO (no Serial) |
| **ESP8266_ButtonSafeMax** | 0 | 5 | Safe pins only |

## GPIO Reference (ESP8266/NodeMCU)

| Pin | GPIO | Safe for Output | Safe for Input | Notes |
|-----|------|-----------------|----------------|-------|
| D1 | 5 | ✅ | ✅ | Best choice |
| D2 | 4 | ✅ | ✅ | Best choice |
| D5 | 14 | ✅ | ✅ | Best choice |
| D6 | 12 | ✅ | ✅ | Best choice |
| D7 | 13 | ✅ | ✅ | Best choice |
| D0 | 16 | ✅ | ⚠️ | No interrupt, no INPUT_PULLUP |
| D3 | 0 | ⚠️ | ⚠️ | Boot mode - avoid pressing at boot |
| D4 | 2 | ⚠️ | ⚠️ | Must be HIGH at boot (LED) |
| D8 | 15 | ⚠️ | ❌ | Must be LOW at boot |
| RX | 3 | ⚠️ | ⚠️ | Serial - loses debugging |
| TX | 1 | ⚠️ | ⚠️ | Serial - loses debugging |

## Quick Test

1. Open example in Arduino IDE
2. Update WiFi credentials:
   ```cpp
   const char* WIFI_SSID = "YourNetwork";
   const char* WIFI_PASSWORD = "YourPassword";
   ```
3. Upload to device
4. Open Serial Monitor (115200 baud)
5. Type `HELP` for commands
6. Connect via TCP: `telnet <device-ip> 8088`
