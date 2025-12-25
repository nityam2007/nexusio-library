# Mobile App Integration Guide (Gateway, v1.4.0)

This document describes everything a mobile/companion app needs to talk to the Nexus Gateway.

## Gateway connectivity

- Transport: TCP (plain), port 8088
- Protocol: Line‑based, one command per connection, UTF‑8 text
- Termination: `\n` (LF) or `\r\n`
- Response: Single JSON line per command, then connection closes
- Discovery: Manual IP entry for now (recommend mDNS `_nexus-gw._tcp` later)
- Auth: None (recommend pre‑shared token/TLS via local proxy)

Name-first addressing
- Wherever a command asks for <nodeId|name>, prefer using the node's human‑readable name when present; fall back to the 64‑bit id.

### Commands

- PING
- NODES
- STATUS
- SET <nodeId|name> <ep> <ON|OFF|1|0>
- TOGGLE <nodeId|name> <ep>
- GET <nodeId|name> <ep>

Notes:
- `nodeId` is 64‑bit uppercase hex, e.g., `00124B00019C2EE1`.
- `name` refers to human‑readable node name if set (exact match).
- `ep` is endpoint number (1..n).

### Responses

All responses follow the envelope:

```json
{"ok":true|false, "msg":"optional info", "data":{...}|[...]}
```

- PING → `{ "ok": true, "msg": "PONG" }`
- STATUS → `{ "ok": true, "data": { "ip": "192.168.1.x", "id":"00124B...", "name":"gateway-main" } }`
- NODES → `{ "ok": true, "data": [ { "id": "00124B...", "online": true, "name":"relay-living-room" }, ... ] }`
- SET/TOGGLE/GET → `{ "ok": true }` on accepted send; does not include device ACK

Delivery guarantees:
- Commands are forwarded into the reliable overlay; final delivery/ACK is not returned on the TCP response. For ACK tracking, the app should subscribe via a future streaming interface or poll device states via GET and REPORT wiring.

### Timeouts & retries

- Recommended socket connect timeout: 1s (LAN)
- Read deadline for a response: 250–500ms
- Retry policy: up to 2 retries for transient failures
- Backoff: 100ms base

### Error cases

- `{ "ok": false, "msg": "empty" }` – empty line received
- `{ "ok": false, "msg": "usage: ..." }` – malformed command
- `{ "ok": false, "msg": "invalid node" }` – unknown or bad node ID/name
- `{ "ok": false }` – generic failure

## Data model

- Node:
  - id: string (64‑bit hex)
  - name: string (optional; included when the node announced it)
  - online: boolean
- Endpoint:
  - ep: uint8 (1..255)
  - cluster: uint16 (e.g., 0x0006 OnOff)
  - attributes: e.g., { "on": 0|1 }

Note: Current gateway responses expose the basic node list (id, online, optional name) and gateway IP/identity. Endpoint inventory and state must be queried via device protocols (future gateway extension may add `ENDPOINTS` and `STATE`).

## App flow (current recommended)

The app should be simple, offline‑friendly, and name‑first. A minimal flow:

1) Onboarding (first run)
   - User enters Gateway IP (e.g., 192.168.1.50) and saves it in secure/local storage.
   - App calls STATUS and PING to verify connectivity and show gateway `id` and `name`.
   - App calls NODES; stores the list of nodes (id, name if present, online) locally.

2) Device typing (today)
   - Because the gateway doesn’t yet publish endpoint inventories, the app should let the user assign a device type per node: "relay" or "button". Defaults can be guessed by name patterns (e.g., names containing "relay", "button") but must be user‑overrideable.
   - Persist this mapping locally (see App storage schema below). When future `ENDPOINTS`/`STATE` commands land, the app can auto‑detect types without user input.

3) Home screen
   - Group by type:
     - Relays → show switches/toggles per endpoint (initially assume one endpoint per node unless user config says otherwise).
     - Buttons → show virtual buttons that send TOGGLE or SET to their bound targets (if the user has defined bindings in the app UI).
   - Prefer showing device `name`; when missing, show a short form of `id` (e.g., last 4–6 hex chars).

4) Control
   - Relay device card: Toggle endpoint 1 with
     - `SET <name|id> 1 1` (ON) and `SET <name|id> 1 0` (OFF), or `TOGGLE <name|id> 1`.
   - Button device card: Expose a "Press" UI that sends `TOGGLE <name|id> <ep>` to its configured target(s). If your app models cross‑device bindings, save them in app storage and send the correct target commands on press.

5) State & refresh
   - Cache last known state locally (your UI updates instantly on user action), then optionally confirm by sending `GET <name|id> <ep>` to request a report.
   - Provide pull‑to‑refresh or periodic refresh: re‑call NODES to reconcile online/offline and names.

6) Customization
   - Allow per‑device: rename label (local alias), choose icon, assign type, configure how many endpoints to show (for multi‑relay boards), and define button bindings.
   - Store all customization locally. Do not push names into devices yet (not supported over gateway).

7) Offline/edge cases
   - If STATUS or NODES fail, keep the UI responsive using cached data and mark gateway as offline.
   - Retry commands with the backoff guidance below; surface a toast on repeated failure.

## App storage schema (local)

Use a simple JSON (or database) to persist gateway settings, discovered nodes, and user customization. Example:

```json
{
  "gateway": { "ip": "192.168.1.50", "id": "00124B...", "name": "gateway-main" },
  "nodes": [
    {
      "id": "00124B00019C2EE1",
      "name": "relay-living-room",       
      "type": "relay",                   
      "endpoints": [1,2,3,4],             
      "labels": { "1": "Main", "2": "Lamp" },
      "icon": "mdi:lightbulb"
    },
    {
      "id": "00124B00019C2EE2",
      "name": "button-bedroom",
      "type": "button",
      "bindings": [                        
        {"sourceEp":1, "targetId":"00124B00019C2EE1", "targetEp":1}
      ],
      "icon": "mdi:gesture-tap"
    }
  ]
}
```

Notes:
- Always store both `id` and `name`. Use `name` to address when present; fall back to `id` if name is absent or changed.
- Until `ENDPOINTS` exists, keep a per‑device `endpoints` array for how many relays to render.
- Bindings are local app logic; the mesh also supports bindings natively, but the gateway protocol doesn’t expose a binding API yet.

## UI actions → TCP commands

- Toggle a relay endpoint on: `SET <name|id> <ep> 1`
- Toggle a relay endpoint off: `SET <name|id> <ep> 0`
- Flip a relay endpoint: `TOGGLE <name|id> <ep>`
- Request a state refresh: `GET <name|id> <ep>`

Recommended sequence for a user toggle:
1) Update UI immediately (optimistic on/off)
2) Send `SET` (or `TOGGLE`) over TCP
3) Optionally queue a `GET` after 150–300ms to confirm
4) If command fails after retries, revert the optimistic state and notify the user

## Security considerations

- The gateway TCP interface has no auth/TLS.
- Recommended approaches:
  1) Local HTTP bridge (on Pi/NAS) that connects to TCP 8088 on the gateway and exposes HTTPS + token/Auth header to apps.
  2) Mutual trust on LAN (private network) and app‑side allowlisting of gateway IPs.
  3) Add a pre‑shared token field to the line protocol, e.g., `AUTH <token>` once per session (requires gateway enhancement).

- Do not expose the raw TCP port to the internet. Always proxy through a secure service if remote access is required.

## Optional mDNS/SSDP discovery (recommended)

- mDNS service: `_nexus-gw._tcp.local` with TXT keys:
  - `ver=1.4.0`
  - `proto=tcp-line`
  - `port=8088`
  - `id=<gateway-id>`
  - `name=<gateway-name>`

This requires a small addition to the gateway sketch or a LAN companion service.

<!-- Non-mobile integrations removed to keep this guide focused on custom mobile apps. -->

## App UX guidelines

- First‑run flow:
  - Scan LAN for `_nexus-gw._tcp` (if available), else manual IP entry.
  - Test with `PING` and show gateway IP from `STATUS`.
- Device list:
  - Call `NODES`; show `name` when present, otherwise a truncated `id`. Allow users to assign custom labels and device types.
- Control:
  - Toggle/OnOff → `SET <node> <ep> <1|0>` or `TOGGLE <node> <ep>`
  - Read → `GET <node> <ep>` (ok response only indicates send; future extension may reply with state)
- Feedback:
  - Show send status immediately; confirm with a lightweight poll or subscribe when REPORT streaming is available.

## Future gateway extensions (non‑breaking)

- Add `AUTH <token>` to line protocol (optional; then required when set)
- Add `ENDPOINTS <node>` → returns endpoint inventory
- Add `STATE <node> <ep>` → returns current attribute map
- Add `EVENTS` (streaming mode) → push REPORTS to a persistent TCP client
- Add mDNS advertisement
- Add per‑command `id` for correlation

## Reference


## Direct-to-Device (no gateway) mode

When you don’t want to run a separate Gateway, a device can expose a tiny TCP line server itself so a mobile app can talk directly to it on the LAN. This keeps the Gateway option available but doesn’t lock your app to it.

- Transport: TCP (plain), default port 8088
- Protocol: Line‑based, one command per connection, UTF‑8 text
- Termination: `\n` (LF) or `\r\n`
- Response: one JSON line per command, then connection closes
- Discovery: Manual IP entry, or optional mDNS `_nexus-dev._tcp`
- Auth: None by default (same guidance as Gateway—prefer a local HTTPS proxy if you need auth/TLS)

Commands (device-local)
- PING
- STATUS
- NODES → returns just this device
- SET <ep> <ON|OFF|1|0>
- TOGGLE <ep>
- GET <ep>
 - REPORTING <ON|OFF>
 - HEARTBEAT <sec> (0 disables, default 30)

Also accepted (old gateway-style, when <node> matches this device)
- SET <nodeId|name> <ep> <ON|OFF|1|0>
- TOGGLE <nodeId|name> <ep>
- GET <nodeId|name> <ep>

Compatibility notes
- For easier app code sharing with the Gateway, devices may also accept the Gateway’s node-first form when the target matches their own ID or name:
  - SET <nodeId|name> <ep> <val>
  - TOGGLE <nodeId|name> <ep>
  - GET <nodeId|name> <ep>
- In direct mode, there is no cross-device routing from the app—your commands affect only the device you connect to. The Nexus mesh between devices still works (e.g., button-to-relay bindings), but the app will not discover or control other nodes through this device.

Responses
All responses use the same envelope as the Gateway:
`{"ok":true|false, "msg":"optional", "data":{...}|[...]}`

- PING → `{ "ok": true, "msg": "PONG" }`
- STATUS → `{ "ok": true, "data": { "ip": "192.168.1.x", "id": "00124B...", "name": "relay-living-room" } }`
- NODES → `{ "ok": true, "data": [ { "id": "<this-id>", "online": true, "name": "<this-name>" } ] }`
- SET/TOGGLE/GET → `{ "ok": true }` on accepted action

Timeouts & retries
- Same guidance as Gateway: 1s connect, 250–500ms read, 2 retries with 100ms backoff

App fallback flow
1) Try connecting to the Gateway (if configured) and use the Gateway flow in this document.
2) If you don’t have a Gateway, connect to a device directly (manual IP or mDNS) and use the simplified commands above.
3) Cache device metadata locally (id, name, endpoints). You won’t get a global node list in direct mode.

mDNS (optional)
- `_nexus-dev._tcp.local` with TXT keys:
  - `ver=1.4.0`
  - `proto=tcp-line`
  - `port=8088`
  - `id=<device-id>`
  - `name=<device-name>`

Reference implementation
- See example sketch `LeafRelayButtonGateway_v4` which combines a relay+button leaf with a minimal TCP line server for direct control. It accepts both device-local commands (SET <ep> <val>) and (optionally) the Gateway-style forms when the node matches itself.

Quick test
- echo "PING" | nc <device-ip> 8088
- echo "STATUS" | nc <device-ip> 8088
- echo "SET 1 1" | nc <device-ip> 8088      # turn endpoint 1 ON
- echo "TOGGLE 2" | nc <device-ip> 8088     # toggle endpoint 2
 - echo "REPORTING OFF" | nc <device-ip> 8088   # stop change reports
 - echo "HEARTBEAT 30" | nc <device-ip> 8088    # announce every 30s
 - echo "SET <nodeId> 1 1" | nc <device-ip> 8088  # old gateway-style, works when <nodeId> is this device

## Two integration modes: Gateway + Single Device

Support both paths in the app so users aren’t locked to the gateway:

- Gateway mode (recommended when multiple devices)
  - Pros: single IP, lists multiple nodes, central control
  - How: connect to `_nexus-gw._tcp` or manual IP; use commands PING, STATUS, NODES, SET/TOGGLE/GET (node-first)
  - Store: one gateway connection `{type:"gateway", ip, id, name}` and maintain the `nodes` list locally

- Single Device mode (direct-to-device)
  - Pros: no extra hardware; simplest for one device
  - Cons: only that device is controllable via the connection; no global NODES discovery
  - How: connect to `_nexus-dev._tcp` or manual IP; use device-local commands (SET <ep> <val>, etc.)
  - Store: one device connection `{type:"device", ip, id, name, endpoints:[1..n]}`; render UI based on local endpoints

Suggested onboarding UI
- First run: show two buttons → "Add Gateway" and "Add Device"
  1) Add Gateway: ask IP → call STATUS (show id/name) → call NODES → save `{type:"gateway", ip, id, name}` and the `nodes`
  2) Add Device: ask IP → call STATUS → default endpoints `[1]` (user can change to [1..4]) → save `{type:"device", ip, id, name, endpoints}`

Unified addressing & commands
- Prefer name-first where available.
- Gateway mode → always use node-first commands: `SET <node> <ep> <1|0>`, `TOGGLE <node> <ep>`, `GET <node> <ep>`
- Device mode → use simplified: `SET <ep> <1|0>`, `TOGGLE <ep>`, `GET <ep>`
  - Some devices also accept gateway-style commands when `<node>` matches themselves; safe for shared app code.

Local storage sketch

```json
{
  "connections": [
    { "type": "gateway", "ip": "192.168.1.50", "id": "00124B...", "name": "gateway-main" },
    { "type": "device",  "ip": "192.168.1.60", "id": "00124B...", "name": "relay-living-room", "endpoints": [1,2,3,4] }
  ],
  "nodes": [ { "id":"...", "name":"...", "type":"relay", "endpoints":[1,2] } ]
}
```

Discovery (optional)
- Scan both `_nexus-gw._tcp` and `_nexus-dev._tcp` and list results under their respective add flows.

Fallback logic
- If a gateway exists, prefer it for multi-device control; otherwise, let users add single devices directly.
- Keep both connections; the home screen can show tiles from the gateway’s node list and any direct devices alongside.
