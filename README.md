# irk-door

**Your iPhone is the key. No app, no cloud, no hub. Just a ~$3 ESP32-C3.**

Walk up to the door and it unlocks and swings open. Walk away and it closes and locks behind you.
Your phone can stay locked in your pocket, with no companion app running. And if you're on the other
side of the world, you can **call the door** to let someone in.

[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32--C3-orange?logo=platformio)](https://platformio.org)
[![BLE](https://img.shields.io/badge/BLE-IRK%20resolution-blue?logo=bluetooth)](#how-your-phone-is-recognized)
[![SIP](https://img.shields.io/badge/SIP-over%20TLS-green)](#call-to-open-sip)
[![License: MIT](https://img.shields.io/badge/License-MIT-lightgrey.svg)](LICENSE)

## Highlights

- **Phone-as-key with zero apps.** iPhones hide behind a Bluetooth address that changes every
  ~15 minutes. irk-door pairs once, keeps the phone's *Identity Resolving Key*, and recognizes every
  rotating address with AES-128, the same mechanism Apple devices use to recognize each other.
- **Call to open, from anywhere.** A from-scratch SIP client (TLS on port 443, RFC 7616 digest auth,
  RFC 5626 outbound keep-alives) registers the door with a free SIP provider. Calls from an allowed
  account open the door. The call is **declined, never answered**: no audio, no cost.
- **Works behind CGNAT, with no port forwarding.** Every connection is outbound. It runs on a phone
  hotspot with no public IP.
- **One chip, ~$10 of parts.** ESP32-C3 + two SG90 servos. No Raspberry Pi, no Home Assistant, no
  server of your own.
- **Built-in web app.** Live door state, a 60-second signal graph, manual controls, threshold
  tuning, and a **browser-based serial console**: debug the board from your phone, no laptop needed.
- **Engineered for the real world.** Median-filtered RSSI with hysteresis and dwell times, eased
  servo motion that keeps current spikes low enough to run off USB, one servo moving at a time,
  and a door sensor interlock so it never shoots the bolt into an open frame.

## Architecture

```mermaid
flowchart LR
    phone["📱 iPhone<br/>(locked, in pocket)"] -- "BLE advertisements<br/>rotating private address" --> esp
    subgraph esp["ESP32-C3"]
        irk["IRK resolver<br/>AES-128"] --> prox["Proximity<br/>median + hysteresis + dwell"]
        prox --> fsm["Door state machine"]
        sip["SIP client<br/>TLS :443"] --> fsm
        web["Web app + console"] --> fsm
    end
    fsm --> lock["🔒 Lock servo"]
    fsm --> door["🚪 Door servo"]
    caller["☎️ SIP app<br/>(anywhere)"] -- call --> server["SIP provider"]
    sip -- "outbound TLS connection,<br/>kept open" --> server
    browser["🌐 Browser on<br/>same network"] -- HTTP --> web
```

The door runs a non-blocking state machine:
`LOCKED → UNLOCKING → OPENING → OPEN → CLOSING → LOCKING → LOCKED`

## How your phone is recognized

iPhones broadcast Bluetooth LE advertisements constantly, even when locked. For privacy they use a
**Resolvable Private Address (RPA)** that changes every ~15 minutes, so you can't just look for a
fixed MAC address. That's why most DIY "phone presence" projects either need an app or don't work on
iOS at all.

An RPA is `prand (3 bytes) + hash (3 bytes)`, where `hash = AES-128(IRK, prand)`. During a one-time
pairing, the phone hands the ESP32 its **Identity Resolving Key**. From then on, for every advertisement
heard, the ESP32 recomputes the hash with each known IRK (up to 4 phones). If it matches, that's
a known phone, and the packet's RSSI gives a rough distance.

Raw BLE RSSI jumps by tens of dB even when the phone is still (reflections, the three advertising
channels, your body). It's turned into a stable near/far decision with:

- a **median** over a sliding 2 s window, which ignores spikes,
- **hysteresis**: separate *near* and *far* thresholds, so it doesn't flap at the boundary,
- **dwell times**: near must hold for 0.5 s before unlocking, far for 2 s before locking,
- a **lost timeout**: no packets for 15 s counts as gone.

BLE and WiFi share one radio, so the scanner uses 60 ms of every 100 ms and leaves the rest to WiFi.

## Security model

irk-door is a proof of concept, not a product. Be clear about what it does and doesn't protect against:

| Threat | Status |
|---|---|
| Someone spoofing your phone's address | **Protected.** Without the IRK, they can't generate addresses that resolve. |
| Tracking your phone by address | Unchanged. The phone keeps rotating its address as usual. |
| **Relay attack** (signal relayed from your pocket to the door) | **Not protected.** RSSI is not secure distance measurement. Fix: UWB or BLE Channel Sounding. |
| Replay / cloned key | Partially. No challenge-response. A real product would sign a challenge with a hardware-backed key (needs a custom iOS app). |
| Call-to-open spoofing | Caller identity is checked by the SIP provider's login, which is harder to fake than phone caller ID. An allowed account that gets compromised can open the door. |
| Web app access | **Anyone on the same network** can use it. Fine on a personal hotspot, not on shared WiFi. |

The Bluetooth key is the stronger factor. Treat call-to-open as a convenience.

## Hardware

| Part | Approx. cost |
|---|---|
| ESP32-C3 dev board (e.g. SuperMini or DevKitM-1) | $3 |
| 2× SG90 micro servo (lock + door) | $4 |
| 100 µF capacitor, breadboard, jumper wires | $2 |
| Reed or limit switch (optional, door-closed sensor) | $1 |
| USB power bank (1–2 A) | — |

### Wiring

![wiring](docs/wiring.svg)

| From | To |
|---|---|
| SG90 #1 (lock) orange | ESP32 GPIO 4 |
| SG90 #2 (door) orange | ESP32 GPIO 5 |
| Both SG90 red | ESP32 **5V** pin (via the breadboard + rail) |
| Both SG90 brown | ESP32 GND (via the breadboard − rail) |
| 100 µF capacitor | across the rails, close to the servos (stripe/− side to GND) |
| Reed/limit switch (optional) | GPIO 3 ↔ GND |
| ESP32 USB-C | power bank, or a laptop while developing |

SG90s run fine with the ESP32's 3.3 V signal, so no level shifter is needed.
If you wire the door switch, set `USE_DOOR_SENSOR = true` in `src/config.h`. The firmware then refuses
to lock until the door actually reports closed.

### Power budget

The servos run from the **5V pin**, which connects straight to USB input, not the ESP32's small
regulator. **Never power servos from 3V3**: the regulator can't supply the current and the board resets.

An SG90 draws ~150–250 mA while moving and up to ~700 mA when stalled. To stay within what USB can
supply, the firmware:

- moves **one servo at a time**,
- moves with **eased motion** (smoothstep) instead of jumping, which cuts the startup current spike,
- **stops the PWM signal** once a servo is in position, so idle servos draw almost nothing
  (`SERVO_DETACH_WHEN_IDLE`).

Tips:

- Make sure the servos never push against a hard stop (tune the angles). A stalled servo draws its
  maximum current continuously and heats up.
- **Power bank turns itself off?** Many shut down at low current. BLE scanning draws ~80–100 mA,
  which usually keeps them awake. If not, look for a "low-current mode" on the bank.

## Getting started

### 1. Build and flash

Install [PlatformIO](https://platformio.org) (VS Code extension, or `pipx install platformio`), then:

```sh
cp src/secrets.example.h src/secrets.h   # fill in your WiFi + optional SIP account
pio run -t upload && pio device monitor
```

If the upload fails, hold **BOOT**, tap **RESET**, release BOOT, and retry.

<details>
<summary>Linux: serial port permissions</summary>

```sh
curl -fsSL https://raw.githubusercontent.com/platformio/platformio-core/develop/platformio/assets/system/99-platformio-udev.rules | sudo tee /etc/udev/rules.d/99-platformio-udev.rules
sudo udevadm control --reload-rules && sudo udevadm trigger
sudo usermod -aG dialout $USER   # then log out and back in
```
</details>

### 2. Pair your phone (once)

The board enters pairing mode automatically when no phone is paired. You can also type `pair` in the
console, or hold BOOT for a second right after reset (the LED blinks blue).

1. Install a BLE explorer app such as **nRF Connect** or **LightBlue**.
2. Connect to **SmartDoor**, open service `FFE0`, and read characteristic `FFE1`.
3. iOS shows a **Pair** prompt. Accept it. The console prints `paired!`.
4. Delete the app if you like. You never need it again.

To re-pair: type `forget` on the board **and** forget "SmartDoor" in the phone's Bluetooth settings.

### 3. Calibrate

Type `rssi` to stream live signal values and walk to different distances. Watch `filtered` (the median),
not `raw`. Then set the thresholds. They're saved on the board, so no re-flash is needed:

```
near -55    unlock when filtered rises above this
far  -70    lock when filtered drops below this
```

Leave 10–15 dB between them. Also tune the servo angles (`LOCK_ANGLE_*`, `DOOR_ANGLE_*`) and
`SERVO_SPEED_DEG_PER_S` in `src/config.h` for your mechanism.

## Web app

The ESP32 serves a mobile-friendly control page, with nothing to install:

- door state, bolt and door positions, and a live 60 s phone-signal graph,
- **Unlock & open**, **Close & lock**, **Phone key (auto)** modes,
- near/far threshold tuning,
- network status, and call-to-open allow-list management,
- a **console** tab that mirrors the serial monitor (last ~8 KB since boot) and accepts the same commands.

Add it to your home screen to use it like an app.

### Networking

1. Put your WiFi network (e.g. a phone's personal hotspot) in `src/secrets.h`. The ESP32-C3 is
   **2.4 GHz only**: on an iPhone hotspot, enable *Maximize Compatibility*.
2. On boot, the console prints `wifi: connected ... http://<ip>`. Open it, or try `http://smartdoor.local`.

**Fallback network:** if the configured WiFi isn't reachable within 20 s, the door creates its own
network, **SmartDoor**, and serves the app at `http://192.168.4.1`. The default password is set by
`AP_PASSWORD` in `src/config.h`, so **change it** before deploying. While on its own network, the door
checks every 30 s whether your WiFi has appeared and switches back by itself (`wifi auto on|off`).

## Call to open (SIP)

Call the door from anywhere, like a GSM gate opener but over the internet:

```
SIP app (anywhere) ──call──▶ SIP provider ◀──TLS connection kept open by the door── door
```

The door registers its own SIP account and keeps that connection open (RFC 5626 CRLF keep-alives every
25 s stop the mobile network's NAT from dropping it). Because the door connects *out*, nothing needs to
reach it from outside, so it works behind CGNAT. Incoming calls are **declined without answering**. If
the caller is on the allow list, the door opens for 15 s (`CALL_OPEN_MS`) and then returns to the
previous mode.

Setup (defaults to the free `sip.linphone.org` service; change `SIP_DOMAIN` for another provider):

1. Create **two** free SIP accounts: one for the door, one for you.
2. Put the door's account in `src/secrets.h` (`SIP_USER`, `SIP_PASSWORD`) and flash.
   The console shows `[call] ready: call sip:<door>@<domain> ...`.
3. Sign in to *your* account in any SIP app on your phone and call the door's address.
4. The first call is rejected as `not allowed`. Tap **Allow** in the web app (or `call allow <name>`),
   then call again. The door opens.

Only works while the door has internet (not on its own fallback network).

## Reference

### Status LED (onboard RGB, GPIO 8)

| Color | Meaning |
|---|---|
| blue, blinking | pairing mode |
| red | locked |
| yellow | servos moving |
| green | open |
| purple | manual servo test |

### Console commands

Type these in the serial monitor or the web app's console tab.

| Command | What it does |
|---|---|
| `status` | state, mode, servo angles, phone RSSI |
| `open` / `close` | force the full open or close sequence and hold |
| `auto` | back to phone-controlled mode |
| `rssi` | toggle live RSSI printing |
| `near <dBm>` / `far <dBm>` | set the unlock/lock thresholds (saved) |
| `lock <angle>` / `door <angle>` | move one servo to 0–180° (testing; pauses automation) |
| `wifi` / `wifi retry` / `wifi auto on\|off` | network status / rejoin now / toggle auto-retry (saved) |
| `call` / `call allow <name>` / `call remove <name>` | call-to-open status / manage allowed callers (saved) |
| `pair` / `forget` | pairing mode for 2 min / delete all paired phones |

**Testing without a phone:** use `lock 0`, `lock 90`, `door 0`, `door 100` and so on to find the angles that
match your mechanism, write them into `src/config.h`, then run `open` / `close` to test the full sequence,
and `auto` when done.

### Code layout

| File | Responsibility |
|---|---|
| `src/presence.cpp` | BLE pairing, IRK-based address resolution, RSSI filtering |
| `src/door.cpp` | servo state machine, eased motion, power-aware sequencing |
| `src/sip.cpp` | minimal SIP-over-TLS client: register, digest auth, decline + allow-list |
| `src/web.cpp`, `src/web_page.h` | WiFi with fallback AP, mDNS, JSON API, single-page web app |
| `src/console.cpp` | ring-buffered log shared by serial and the web console |
| `src/main.cpp` | proximity logic, modes, command parser, status LED |
| `src/config.h` | pins, angles, thresholds, timings |

## Possible extensions

The project is complete. These are directions for anyone who wants to fork it:

- **UWB or BLE Channel Sounding** for secure distance measurement (defeats relay attacks).
- **Challenge-response** with a hardware-backed key via a small companion app.
- **Backup key fob** built from any cheap BLE module.
- Android support (Android also uses RPAs + IRKs, so it should mostly work already, but it's untested).

## License

[MIT](LICENSE)
