# Mobile App Provisioning (TCP over AP)

This document defines a simple, TCP-only provisioning flow for ESP devices (ESP8266/ESP32):
- Device exposes a Wi‑Fi hotspot (AP) for a short window after boot
- Your mobile app connects to the AP and sends TCP commands on port 8088
- Device saves Wi‑Fi credentials (and other settings), joins the router (STA), and starts the Nexus mesh
- State persists across reboots using on-device storage

Scope: ESP8266/ESP32. AMB25/others can be added later via their platform storage/Wi‑Fi APIs.

## Boot behavior

- AP provisioning window: Enabled for 5 minutes after boot (configurable). AP SSID: `Nexus-Setup-<last4>`.
- AP password: Recommended (e.g., 8–63 chars). Disable AP when provisioning completes or the window expires.
- TCP server: Listens on port 8088 in AP and STA modes. Default AP IP is typically `192.168.4.1`.
- Mesh: Start Nexus (STA) after joining router. If STA connect fails repeatedly or storage is empty → stay/return to AP mode.

## Settings that persist

Stored in non-volatile storage (NVS/EEPROM via NexusStorage):
- wifi.ssid, wifi.pass
- mesh.fabricKey
- node.name, node.role (LEAF/SUBROOT)
- reporting.enabled (bool)
- heartbeat.seconds (uint32)

Validate storage using a version byte and checksum; if invalid, enter AP mode.

## TCP provisioning commands

All commands are 1-line ASCII requests; each returns a single JSON line. Port 8088.

Important: For security, do not echo plaintext passwords in responses. Mask as needed.

### WIFI.AP
- Turn AP on/off (optional SSID/pass override when turning ON)

Request examples:
```
WIFI.AP ON
WIFI.AP ON Nexus-Setup-ABCD my-pass-123
WIFI.AP OFF
```
Response (ON):
```
{"ok":true,"data":{"ap":{"enabled":true,"ssid":"Nexus-Setup-ABCD","ip":"192.168.4.1"}}}
```
Response (OFF):
```
{"ok":true,"data":{"ap":{"enabled":false}}}
```

### WIFI.AP.TIMEOUT
- Set/inspect AP auto-off window (seconds); 0 disables auto-off

Request:
```
WIFI.AP.TIMEOUT 300
```
Response:
```
{"ok":true,"data":{"ap":{"timeout":300}}}
```

### WIFI.SET
- Save router Wi‑Fi credentials to storage (masked in response)

Request:
```
WIFI.SET MyHomeWifi my-secret-pass
```
Response:
```
{"ok":true,"data":{"wifi":{"ssid":"MyHomeWifi","saved":true}}}
```

### WIFI.JOIN
- Switch to STA and attempt connection using saved credentials; stop AP on success

Request:
```
WIFI.JOIN
```
Success response:
```
{"ok":true,"data":{"sta":{"connected":true,"ssid":"MyHomeWifi","ip":"192.168.1.45"}}}
```
Failure response (still in AP):
```
{"ok":false,"msg":"sta-connect-failed"}
```

### WIFI.STATUS
- Report current Wi‑Fi state

Request:
```
WIFI.STATUS
```
Response (example):
```
{"ok":true,"data":{"mode":"AP+STA","ap":{"enabled":true,"ssid":"Nexus-Setup-ABCD","ip":"192.168.4.1"},"sta":{"connected":true,"ssid":"MyHomeWifi","ip":"192.168.1.45"}}}
```

### WIFI.GET
- Return stored SSID and flags (mask the password)

Request:
```
WIFI.GET
```
Response:
```
{"ok":true,"data":{"wifi":{"ssid":"MyHomeWifi","present":true}}}
```

### FABRIC.SET
- Set Nexus mesh fabric key (stored)

Request:
```
FABRIC.SET my-secure-network-key-12345
```
Response:
```
{"ok":true}
```

### NAME
- Set device name (stored) and announce to mesh if STA connected

Request:
```
NAME living-room-relay
```
Response:
```
{"ok":true,"data":{"name":"living-room-relay"}}
```

### SAVE / LOAD / CLEAR
- Persist all cached settings (SAVE), reload from storage (LOAD), or clear settings (CLEAR)

Requests:
```
SAVE
LOAD
CLEAR
```
Responses:
```
{"ok":true,"msg":"saved"}
{"ok":true,"msg":"loaded"}
{"ok":true,"msg":"cleared"}
```

### REBOOT
- Reboot the device after provisioning

Request:
```
REBOOT
```
Response:
```
{"ok":true,"msg":"rebooting"}
```

## Example app flow

1) User powers on device. AP starts for 5 minutes: `Nexus-Setup-ABCD`.
2) App connects to AP, opens TCP to `192.168.4.1:8088`.
3) Optionally set/confirm AP timeout:
   - `WIFI.AP.TIMEOUT 300`
4) Send Wi‑Fi credentials:
   - `WIFI.SET MyHomeWifi my-secret-pass`
5) Set mesh key and a friendly name:
   - `FABRIC.SET my-secure-network-key-12345`
   - `NAME living-room-relay`
6) Persist:
   - `SAVE`
7) Join router:
   - `WIFI.JOIN`
   - If success, the device reports STA IP and turns AP OFF.
8) Optional: reboot to start clean in STA+mesh mode:
   - `REBOOT`
9) After STA is up, you can use normal control commands:
   - `SET 1 ON`, `GET 1`, `RELAYS`, `STATUS`, etc.

## Security notes

- Require an AP password and use a short window (e.g., 5 minutes) to reduce exposure.
- Do not echo passwords or fabric keys in responses.
- Consider rate-limiting provisioning commands and adding a simple PIN challenge.
- Provide a long-press hardware reset to CLEAR settings and re-enter AP mode if needed.

## Mesh notes

- Once STA is connected, start/continue Nexus mesh with the stored fabric key.
- Keep periodic announces (heartbeat) to maintain presence and peer routes.
- Device-to-device commands work via Nexus regardless of a gateway.

## Compatibility

- TCP command shapes follow the existing device server patterns (`{"ok":true}`, `{"ok":true,"data":...}`) and should integrate cleanly with your current mobile app.
- Gateway remains optional; provisioning runs entirely device-local via AP+TCP.
