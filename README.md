# LoRA-Particle-Gateway

This is an implementation of Jeff Skarda's mesh extension to the Radiohead RF-95 Library.

**Current Release:** v29.00 (Availability Window + NodeDB Test Utility)
- New `avail` function: runtime-configurable cloud availability window (1-5 min, FRAM-persisted)
- `sim` function repurposed into a permanent NodeDB test utility for join/reporting-stagger testing
- Fixed NodeDB in-memory cache refresh so `sim` writes are visible to real join validation and `rpt`
- Dual-platform support: Boron and Photon 2/P2 (this release hardware-tested on Photon 2/P2 only)

## Local config

This repo commits `src/config.h` as the shared operational configuration surface.
It contains tester and operator settings such as timing, timezone, diagnostics, and antenna selection.

Local WiFi credentials stay in an optional ignored `src/local_secrets.h`, which `src/config.h` includes automatically when present.
If you need local WiFi credentials, create or edit `src/local_secrets.h` with:

```cpp
#pragma once
#define WIFI_SSID "actual ssid"
#define WIFI_PASSWORD "actual password"
```

`src/config.example.h` remains a safe reference template for the shared operational settings.
The common build include point is `src/GatewayPlatform.h`, which still fails with a clear compile-time error if `src/config.h` is missing.

Time sync configuration also lives in the shared config:

- `GATEWAY_TIME_SYNC_INTERVAL_SECONDS` defaults to daily production sync.
- `GATEWAY_DEV_TIME_SYNC_INTERVAL_SECONDS` stays `0` unless you explicitly want a shorter development cadence.
- `GATEWAY_RTC_DRIFT_LOG_THRESHOLD_SECONDS` controls when a drift diagnostic is emitted after cloud time sync.

## Particle Function Commands

Gateway and node configuration is managed via Particle Functions using a JSON command format:
`{"cmd":[{"node":<nodeNumber>,"var":"<value>","fn":"<function>"}]}`

Gateway functions (node=0):

| Function | Node | Variable | Range | Description |
|----------|------|----------|-------|-------------|
| `freq` | 0 | minutes | 60, 120, 240, 480 | Set reporting frequency |
| `open` | 0 | hour | 0-12 | Set opening hour (24-hour format) |
| `close` | 0 | hour | 13-24 | Set closing hour (24-hour format) |
| `stay` | 0 | true/false | — | Enable/disable continuous connectivity |
| `avail` | 0 | minutes | 1-5 | Set cloud availability window duration after queue drain |
| `sim` | 1-10 | 1 or 0 | — | Create (1) or clear (0) simulated NodeDB entry for testing |
| `pwr` | 0 | code | 1 | Trigger device power cycle |
| `rpt` | 0 | — | — | Print node ID database |

**Note on `sim` function:** Unlike other functions, the `node` parameter targets a specific NodeDB slot (1-10) rather than the gateway (0). Use `{"cmd":[{"node":N,"var":"1","fn":"sim"}]}` to create a simulated entry at slot N, or `{"var":"0"}` to clear it. Simulated entries are marked with a `"5177"` prefix in their device ID and will not interfere with real node joins — they occupy slots but skip during real node commissioning.

## Initial Implementation - Adding LoRA to Cellular for more complete coverage!

The itent of this project is to show how data collected from remote LoRA nodes can be relayed to a server and on to the internet using a cellular connection

To get Started, you will need to setup a couple devices:
* Server(s) using a Particle Boron which has an RF-95 Module attached.
* Client(s) which can be an inexpensive microcontroller with the RF-95 module and a sensor

To make this code easier to maintain, I am breaking out the main c++ file into the following:
* device_pinout - this is the file where I will capture the pinout between the uC and the sensors and initialize the pins and main system functions
* particle_fn - Particle-specific implementation definitions and initializations like Particle variables, functions and system settings
* storage_objects - By defining system and current objects, I can easily share data and implement persistent storage - in my case FRAM
* take_measurements - Most applications involve loading drivers and accessing data from sensors - all this is done here
* LoRA_Functions - In this application, we will use a LoRA modem and the Radiohead libraries (with Jeff's extensions) all LoRA stuff is in this one place
* LoRA_Particle_Gateway - This is the top-level of the structure and where all the modules come together to realize the progam's intent:


With this program, we will collect data from remote nodes connected via LoRA and relay that data to Particle via the Publish function.  
From there, the Particle Integrations will send this data to its final destination via a Webhook.  The idea of breaking out this code this way
is to allow you to easily swap out - sensors, the platform, the persistent storage media, the connectivity and still reuse code from this effort.
Over time, these elements will mature and become building blocks for whatever comes next (your imagination here).

I hope this is helpful and please let me know if you have comments / suggestions as I am always looking for better ideas.

Chip

