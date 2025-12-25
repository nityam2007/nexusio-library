# TCP Command Reference: Gateway and Direct-to-Device

This document describes the TCP line protocol exposed by:

- Gateway mode (examples/Gateway_v3) — central controller that relays to nodes
- Direct-to-Device mode (LeafRelayButtonGateway_v4 using NexusDeviceServer) — control a single device directly

Both use the same simple interface over TCP port 8088.

## Protocol basics

- Transport: TCP
- Port: 8088
- Framing: one ASCII line per request, terminated by `\n` or `\r\n`
- Response: exactly one JSON line per request
- Errors: `{ "ok": false, "msg": "..." }`

Tip (Linux/macOS): you can test with netcat.

```bash
# Send a command and print the JSON response
printf "PING\n" | nc -w 1 <ip> 8088
```

## Common JSON shapes

- Success: `{ "ok": true }` or `{ "ok": true, "msg": "..." }`
- Data object: `{ "ok": true, "data": { ... } }`
- Array data: `{ "ok": true, "data": [ ... ] }`

## Commands overview

- Shared (Gateway and Direct-to-Device):
  - `PING`
  - `STATUS`
  - `NODES`
  - `SET <node> <ep> <val>`
  - `TOGGLE <node> <ep>`
  - `GET <node> <ep>`
- Direct-to-Device extras (device-only):
  - `SET <ep> <val>` (no node prefix)
  - `TOGGLE <ep>`
  - `GET <ep>`
  - `REPORTING <ON|OFF>`
  - `HEARTBEAT <sec>` (0 disables)
  - `HELP`

Notes:
- In Direct-to-Device mode, gateway-style forms with a node are accepted only if the node matches the device’s own ID or name.
- `val` accepts `ON|OFF|TRUE|FALSE|1|0` (case-insensitive). Any non-zero numeric becomes `1`.
- `GET` responses (Direct-to-Device) include the current state in `data` (see below). Gateway `GET` still returns an ack.

---

## Gateway mode

The Gateway is a central node relaying commands to peers. Requests must include the target node ID or name.

### PING
Request:
```
PING
```
Response:
```
{"ok":true,"msg":"PONG"}
```

### STATUS
Request:
```
STATUS
```
Response:
```
{"ok":true,"data":{"ip":"<ip>","id":"<gateway-id>","name":"<gateway-name>"}}
```

### NODES
Request:
```
NODES
```
Response (example):
```
{"ok":true,"data":[{"id":"<node-id>","online":true,"name":"relaybutton-v4"}]}
```

### SET
Request:
```
SET <nodeId|name> <ep> <val>
```
Response:
```
{"ok":true}
```

### TOGGLE
Request:
```
TOGGLE <nodeId|name> <ep>
```
Response:
```
{"ok":true}
```

### GET
Request:
```
GET <nodeId|name> <ep>
```
Response (ack only):
```
{"ok":true}
```

On value changes, devices may emit Nexus reports (out-of-band) if their reporting is enabled.

---

## Direct-to-Device (LeafRelayButtonGateway_v4)

Controls a single device directly. Supports both simplified commands and (for convenience) the gateway-style forms when the node matches this device.

### PING
Request:
```
PING
```
Response:
```
{"ok":true,"msg":"PONG"}
```

### STATUS
Request:
```
STATUS
```
Response:
```
{"ok":true,"data":{"ip":"<ip>","id":"<device-id>","name":"<device-name>"}}
```

### NODES (self)
Request:
```
NODES
```
Response:
```
{"ok":true,"data":[{"id":"<device-id>","online":true,"name":"<device-name>"}]}
```

### SET (simplified)
Request:
```
SET <ep> <val>
```
Response:
```
{"ok":true,"data":{"ep":<ep>,"value":<0|1>,"state":"OFF|ON"}}
```

### SET (gateway-style, self only)
Request:
```
SET <id|name> <ep> <val>
```
Response:
```
{"ok":true,"data":{"ep":<ep>,"value":<0|1>,"state":"OFF|ON"}}
```

### TOGGLE (simplified)
Request:
```
TOGGLE <ep>
```
Response:
```
{"ok":true,"data":{"ep":<ep>,"value":<0|1>,"state":"OFF|ON"}}
```

### TOGGLE (gateway-style, self only)
Request:
```
TOGGLE <id|name> <ep>
```
Response:
```
{"ok":true,"data":{"ep":<ep>,"value":<0|1>,"state":"OFF|ON"}}
```

### GET (simplified or gateway-style)
Request:
```
GET <ep>
```
—or—
```
GET <id|name> <ep>
```
Response:
```
{"ok":true,"data":{"ep":<ep>,"value":<0|1>,"state":"OFF|ON"}}
```

### REPORTING
Enable/disable whether the sketch emits state reports on changes.

Request:
```
REPORTING ON
```
Response:
```
{"ok":true,"msg":"reporting=ON"}
```

Request:
```
REPORTING OFF
```
Response:
```
{"ok":true,"msg":"reporting=OFF"}
```

### HEARTBEAT
Set periodic presence announces. Use `0` to disable.

Request:
```
HEARTBEAT 30
```
Response:
```
{"ok":true,"msg":"heartbeat= 30s"}
```

### HELP
Request:
```
HELP
```
Response:
```
{"ok":true,"msg":"PING,NODES,STATUS,SET,TOGGLE,GET,REPORTING <ON|OFF>,HEARTBEAT <sec>"}
```

---

## Example sessions

Replace `<ip>` with your Gateway or Device IP.

```bash
# Check connectivity
printf "PING\n" | nc -w 1 <ip> 8088

# Discover nodes (Gateway) or self (Device)
printf "NODES\n" | nc -w 1 <ip> 8088

# Turn endpoint 1 ON (Gateway -> specify node)
printf "SET <node-id> 1 ON\n" | nc -w 1 <ip> 8088

# Turn endpoint 1 ON (Device -> simplified)
printf "SET 1 ON\n" | nc -w 1 <ip> 8088

# Toggle endpoint 2
printf "TOGGLE 2\n" | nc -w 1 <device-ip> 8088

# Disable reporting (Device)
printf "REPORTING OFF\n" | nc -w 1 <device-ip> 8088

# Heartbeat every 10s (Device)
printf "HEARTBEAT 10\n" | nc -w 1 <device-ip> 8088
```

## Notes

- Responses are single-line JSON; do not parse with multi-line JSON parsers.
- `GET` responses are acknowledgements; for actual state, consume device reports or maintain local state based on `SET/TOGGLE` success.
- Names are matched case-insensitively.
- For ESP8266 pin caveats in the LeafRelayButtonGateway_v4 example (buttons on D0/D3), see inline comments in the sketch.
