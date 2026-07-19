# AR-002 - Reference Gateway Architecture Discovery

Baseline: `v27.0.0-production` at commit `2b90ac8c385b2ab44198daff3e8efdd307acadac`

## Evidence Base

This discovery was performed against the Reference Gateway repository only:

- Repository: `/Users/chipmc/Documents/Maker/Particle/Projects/LoRA-Particle-Gateway-Legacy`
- Verified HEAD commit: `2b90ac8c385b2ab44198daff3e8efdd307acadac`
- Verified exact tag at HEAD: `v27.0.0-production`
- Verified tag target: `2b90ac8c385b2ab44198daff3e8efdd307acadac`

Governing and project documents inspected:

- `AI_DEVELOPMENT_WORKFLOW.md`
- `README.md`
- `project.properties`

Expected documents not present in the Reference repository at this baseline:

- `docs/AI_DEVELOPMENT_WORKFLOW.md`
- `docs/security/secrets-management.md`
- `docs/architecture.md`
- `docs/operations.md`
- `docs/reliability/*`

Source files inspected:

- `src/config.h`
- `src/device_pinout.h`
- `src/device_pinout.cpp`
- `src/GatewayPlatform.h`
- `src/GatewayPlatform.cpp`
- `src/LoRA_Functions.h`
- `src/LoRA_Functions.cpp`
- `src/LoRA_Particle_Gateway.cpp`
- `src/MyPersistentData.h`
- `src/MyPersistentData.cpp`
- `src/Particle_Functions.h`
- `src/Particle_Functions.cpp`
- `src/take_measurements.h`
- `src/take_measurements.cpp`

The optional ignored `src/local_secrets.h` file was not inspected.

## 1. Executive Summary

The Reference Gateway firmware is a Particle Device OS C++ application whose runtime is coordinated by `setup()` and `loop()` in `src/LoRA_Particle_Gateway.cpp`. The application uses `SYSTEM_MODE(SEMI_AUTOMATIC)` and `STARTUP(System.enableFeature(FEATURE_RESET_INFO))` from `src/Particle_Functions.cpp`, then explicitly controls Particle Cloud connectivity through `startNetworkConnect()`, `isCloudConnected()`, and `disconnectNetworkForSleep()` in `src/GatewayPlatform.cpp`.

The main runtime model is a top-level state machine in `src/LoRA_Particle_Gateway.cpp` with these states: `INITIALIZATION_STATE`, `ERROR_STATE`, `IDLE_STATE`, `SLEEPING_STATE`, `LoRA_STATE`, `CONNECTING_STATE`, `DISCONNECTING_STATE`, and `REPORTING_STATE`. That state machine coordinates local measurements, LoRa receive and acknowledge cycles, queued cloud publishing, sleep entry, wake handling, reset handling, and the AB1805 watchdog.

Platform-specific network and battery behavior is isolated behind the `GatewayPlatform` module in `src/GatewayPlatform.h` and `src/GatewayPlatform.cpp`. The module exposes platform labels, transport labels, battery telemetry, WiFi/cellular connect and disconnect operations, signal metrics, and charge-policy calls used by `take_measurements.cpp` and `LoRA_Particle_Gateway.cpp`.

LoRa communication, RadioHead/RF95 objects, packet decoding, ACK construction, and node database access are owned by `src/LoRA_Functions.cpp` and declared by `src/LoRA_Functions.h`. The persistent NodeDB JSON string is owned by the FRAM-backed `nodeIDData` singleton in `src/MyPersistentData.h` and `src/MyPersistentData.cpp`; the parsed operational representation is the global `JsonParserStatic<nodeIDData::NODEDB_JSON_BYTES, nodeIDData::NODEDB_JSON_TOKENS> jp` in `src/LoRA_Functions.cpp`.

Persistent state is represented by three FRAM-backed singleton objects declared in `src/MyPersistentData.h`: `sysStatusData`, `currentStatusData`, and `nodeIDData`. These are exposed through global references `sysStatus`, `current`, and `nodeDatabase`, and are loaded in `setup()` before the state machine enters normal operation.

## Architecture at a Glance

### Subsystem Dependency Diagram

```mermaid
flowchart TD
    App[LoRA_Particle_Gateway.cpp setup and loop]
    StateMachine[Gateway state machine]
    Platform[GatewayPlatform]
    Measurements[take_measurements]
    Pins[device_pinout]
    Persistent[MyPersistentData]
    SysStatus[sysStatusData]
    Current[currentStatusData]
    NodeData[nodeIDData]
    LoRA[LoRA_Functions]
    Radio[RH_RF95 and RHMesh]
    Parser[JsonParserStatic jp]
    Commands[Particle_Functions]
    PublishQueue[PublishQueuePosix]
    Cloud[Particle Cloud]
    RTC[AB1805]
    Time[LocalTimeRK]
    FRAM[MB85RC FRAM]
    POSIX[POSIX filesystem]

    App -->|runs| StateMachine
    App -->|initializes and services| Persistent
    App -->|initializes and services| LoRA
    App -->|initializes and services| Commands
    App -->|services queue| PublishQueue
    App -->|services watchdog and sleep| RTC
    App -->|uses time conversion| Time
    StateMachine -->|calls| Measurements
    StateMachine -->|connects and disconnects| Platform
    StateMachine -->|listens and acknowledges| LoRA
    StateMachine -->|publishes queued events| PublishQueue
    StateMachine -->|enters sleep| RTC
    Platform -->|uses pins and power config| Pins
    Measurements -->|reads and writes| Current
    Measurements -->|uses battery APIs| Platform
    Persistent -->|owns| SysStatus
    Persistent -->|owns| Current
    Persistent -->|owns| NodeData
    SysStatus -->|stored in| FRAM
    Current -->|stored in| FRAM
    NodeData -->|stored in primary and backup| FRAM
    LoRA -->|uses radio driver and mesh| Radio
    LoRA -->|parses NodeDB| Parser
    LoRA -->|loads and saves JSON| NodeData
    LoRA -->|reads and writes current packet state| Current
    LoRA -->|reads gateway configuration| SysStatus
    LoRA -->|preserves bad NodeDB JSON| POSIX
    Commands -->|mutates configuration and node state| SysStatus
    Commands -->|mutates node database| LoRA
    Commands -->|publishes command responses| Cloud
    PublishQueue -->|publishes queued events| Cloud
```

### Primary State Ownership Diagram

```mermaid
flowchart TD
    SysObject[sysStatus global]
    SysClass[sysStatusData]
    SysStruct[SysData fields]
    CurrentObject[current global]
    CurrentClass[currentStatusData]
    CurrentStruct[CurrentData fields]
    NodeObject[nodeDatabase global]
    NodeClass[nodeIDData]
    NodeStruct[NodeData nodeIDJson]
    NodeParser[LoRA_Functions global jp]
    NodeMutators[LoRA_Functions node mutators]
    LoRAAccessor[LoRA_Functions]
    PlatformAccessor[GatewayPlatform]
    MeasurementAccessor[take_measurements]
    CommandParser[Particle_Functions jsonFunctionParser]
    FRAM0[FRAM offset 0]
    FRAM100[FRAM offset 100]
    FRAM200[FRAM offset 200]
    FRAMBackup[FRAM backup offset]
    PlatformTelemetry[GatewayPlatform battery telemetry cache]

    SysObject -->|instance of| SysClass
    SysClass -->|contains| SysStruct
    SysStruct -->|persisted at| FRAM0
    CurrentObject -->|instance of| CurrentClass
    CurrentClass -->|contains| CurrentStruct
    CurrentStruct -->|persisted at| FRAM100
    NodeObject -->|instance of| NodeClass
    NodeClass -->|contains| NodeStruct
    NodeStruct -->|primary persisted at| FRAM200
    NodeStruct -->|backup persisted at| FRAMBackup
    NodeClass -->|loads JSON string for| LoRAAccessor
    LoRAAccessor -->|parses JSON into| NodeParser
    NodeMutators -->|modify parsed model| NodeParser
    NodeMutators -->|serialize and save through| NodeClass
    CommandParser -->|calls| NodeMutators
    CommandParser -->|updates| SysObject
    LoRAAccessor -->|writes decoded packet fields through| CurrentObject
    PlatformAccessor -->|stores last read| PlatformTelemetry
    MeasurementAccessor -->|copies telemetry into| CurrentObject
```

## 2. Repository Inventory

The Reference repository is a Particle firmware project. Its top-level project manifest is `project.properties`, which names the application `LoRA_Particle_Gateway` and declares dependencies on `PublishQueuePosixRK`, `LocalTimeRK`, `RF9X-RK`, `CryptoLW-RK`, `AB1805_RK`, `MB85RC256V-FRAM-RK`, `StorageHelperRK`, and `JsonParserGeneratorRK`.

The top-level `README.md` identifies the production release as `v27.00` and describes a shared committed configuration model using `src/config.h`, an optional ignored `src/local_secrets.h`, and a safe template `src/config.example.h`. It identifies `src/GatewayPlatform.h` as the include point for Boron and Photon 2/P2 platform behavior.

The firmware source is organized around these modules:

| Module | Primary files | Architectural role |
| --- | --- | --- |
| Application lifecycle | `src/LoRA_Particle_Gateway.cpp` | Owns `setup()`, `loop()`, state machine, sleep, watchdog servicing, queued publishing, and webhook payload construction. |
| Platform abstraction | `src/GatewayPlatform.h`, `src/GatewayPlatform.cpp` | Wraps platform label, transport label, network connect/disconnect, signal metrics, battery telemetry, and charge policy. |
| LoRa and NodeDB runtime | `src/LoRA_Functions.h`, `src/LoRA_Functions.cpp` | Owns RadioHead/RF95 objects, packet decoding, ACK construction, node lookup, node mutation, parsed NodeDB cache, and LoRa diagnostics. |
| Persistent state | `src/MyPersistentData.h`, `src/MyPersistentData.cpp` | Defines FRAM-backed `sysStatusData`, `currentStatusData`, and `nodeIDData`, plus global references `sysStatus`, `current`, and `nodeDatabase`. |
| Cloud command ingress | `src/Particle_Functions.h`, `src/Particle_Functions.cpp` | Registers the Particle function `Commands` and parses JSON command payloads. |
| Measurements | `src/take_measurements.h`, `src/take_measurements.cpp` | Reads TMP36 temperature, platform battery state, charge policy, signal strength, and local counts. |
| Hardware pins and power config | `src/device_pinout.h`, `src/device_pinout.cpp` | Defines RFM95, button, LED, wake, TMP36, sensor, and power pins; initializes pin modes and cellular charge configuration. |

## 3. Application Lifecycle

`setup()` in `src/LoRA_Particle_Gateway.cpp` initializes serial logging, the platform boot header, pin modes through `initializePinModes()`, persistent storage through `sysStatus.setup()`, `current.setup()`, and `nodeDatabase.setup()`, local measurements through `takeMeasurements()`, Particle command handling through `Particle_Functions::instance().setup()`, AB1805 watchdog handling, the out-of-memory handler, PublishQueuePosix, LoRa setup through `LoRA_Functions::instance().setup(true)`, DIO0 diagnostics, LocalTimeRK, gateway time sync, user switch interrupt handling, and the initial state.

`loop()` in `src/LoRA_Particle_Gateway.cpp` executes the state machine and then services common runtime tasks at the bottom of the loop: `PublishQueuePosix::instance().loop()`, `ab1805.loop()`, `sysStatus.loop()`, `current.loop()`, `nodeDatabase.loop()`, `LoRA_Functions::instance().loop()`, `Particle.process()`, and out-of-memory reset handling.

The state machine transitions through these operational phases:

| State | Owner | Role |
| --- | --- | --- |
| `INITIALIZATION_STATE` | `src/LoRA_Particle_Gateway.cpp` | Boot-time initialization before normal operation. |
| `IDLE_STATE` | `src/LoRA_Particle_Gateway.cpp` | Waits for scheduled work, button input, and cloud conditions. |
| `LoRA_STATE` | `src/LoRA_Particle_Gateway.cpp` with `LoRA_Functions` | Opens the LoRa listening window and calls `listenForLoRAMessageGateway()`. |
| `CONNECTING_STATE` | `src/LoRA_Particle_Gateway.cpp` with `GatewayPlatform` | Starts and monitors Particle transport/cloud connection. |
| `REPORTING_STATE` | `src/LoRA_Particle_Gateway.cpp` with `PublishQueuePosix` | Publishes node and gateway webhook events through `publishWebhook()`. |
| `DISCONNECTING_STATE` | `src/LoRA_Particle_Gateway.cpp` with `GatewayPlatform` | Maintains a command window, drains queued publishes, and disconnects transport for sleep. |
| `SLEEPING_STATE` | `src/LoRA_Particle_Gateway.cpp` with `SystemSleepConfiguration` and `AB1805` | Configures wake sources and calls `System.sleep(config)`. |
| `ERROR_STATE` | `src/LoRA_Particle_Gateway.cpp` | Handles error-path reset and deep power-down paths. |

## 4. Major Subsystems

### State Machine and Scheduling

`src/LoRA_Particle_Gateway.cpp` owns the gateway `State` enum, `state`, `oldState`, and `stateNames`. It contains scheduling helpers such as `isParkOpenNow()`, `nextWakeIntervalSeconds()`, `refreshGatewayLocalTimeCache()`, `syncGatewayTimeIfNeeded()`, `formatGatewayLocalTime()`, `formatGatewayUtcTime()`, and `formatGatewaySyncAge()`.

The file also owns `SystemSleepConfiguration config`, `AB1805 ab1805(Wire)`, `LocalTimeConvert conv`, `outOfMemory`, and `userSwitchDectected`. It publishes state transitions with `publishStateTransition()` and builds cloud webhook payloads with `publishWebhook(uint8_t nodeNumber)`.

### Platform Abstraction

`src/GatewayPlatform.h` and `src/GatewayPlatform.cpp` define the platform boundary used by the rest of the firmware. `gatewayPlatformName()` returns `Boron` for `HAL_PLATFORM_CELLULAR` and `Photon 2/P2` for `HAL_PLATFORM_WIFI`; `gatewayTransportName()` returns `Cellular` or `WiFi` for the same platform macros.

`startNetworkConnect()` controls WiFi setup and `Particle.connect()`. `disconnectNetworkForSleep()` performs `Particle.disconnect()`, then turns off Cellular or WiFi according to the platform. `isNetworkReady()` and `isCloudConnected()` provide readiness checks to the state machine.

Battery state is represented by `GatewayBatteryTelemetry`. `GatewayPlatform::readBatteryTelemetry()` reads `System.batteryCharge()` and `FuelGauge::getVCell()` on cellular platforms, and reads `analogRead(A6)` with a conservative voltage-to-SOC estimate on WiFi platforms. `GatewayPlatform::lastBatteryTelemetry()` returns the module-local `lastBatteryTelemetryCache`.

### LoRa Communication and NodeDB Runtime

`src/LoRA_Functions.cpp` owns the RadioHead driver and mesh objects: `DiagnosticRH_RF95 driver(RFM95_CS, RFM95_INT)` and `DiagnosticRHMesh manager(driver, GATEWAY_ADDRESS)`. `LoRA_Functions::initializeRadio()` resets the RFM95 pin, calls `manager.init()`, sets frequency `RF95_FREQ`, transmit power `GATEWAY_TX_POWER_DBM`, modem registers `GATEWAY_MODEM_CONFIG`, low-data-rate mode, and manager timeout `GATEWAY_MANAGER_TIMEOUT_MS`.

`LoRA_Functions::listenForLoRAMessageGateway()` receives packets with `manager.recvfromAck()`, validates the gateway magic number against `sysStatus.get_magicNumber()`, writes packet metadata into `current`, checks node configuration with `nodeConfigured()`, dispatches DATA_RPT packets to `decipherDataReportGateway()`, dispatches JOIN_REQ packets to `decipherJoinRequestGateway()`, and sends DATA_ACK or JOIN_ACK responses.

`decipherDataReportGateway()` copies report counters, sensor type, temperature, battery state, reset count, message counts, RSSI, and SNR into `current`. `acknowledgeDataReportGateway()` builds a 12-byte ACK containing gateway time, schedule interval, alert code, sensor type, open-hours flag, and message number, then updates pending alert, node success, node frequency fields, and gateway frequency backoff through NodeDB mutators.

`decipherJoinRequestGateway()` copies the joining node device ID from the packet, calls `findNodeNumber()`, records sensor type through `changeType()`, and prepares JOIN_ACK. `acknowledgeJoinRequestGateway()` sends the assigned node number and sensor type, then writes node frequency fields and synchronizes gateway frequency backoff.

### Persistent State

`src/MyPersistentData.h` declares three singleton classes derived from `StorageHelperRK::PersistentDataFRAM`:

- `sysStatusData` owns gateway configuration and counters in `SysData`.
- `currentStatusData` owns the current node/gateway report snapshot in `CurrentData`.
- `nodeIDData` owns the persistent NodeDB JSON string in `NodeData::nodeIDJson`.

`src/MyPersistentData.cpp` constructs the global FRAM device as `MB85RC64 fram(Wire, 0)`. The global references `sysStatus`, `current`, and `nodeDatabase` are the application accessors for these singleton objects.

### Particle Cloud Commands

`Particle_Functions::setup()` registers `Particle.function("Commands", &Particle_Functions::jsonFunctionParser, this)`. `jsonFunctionParser(String command)` parses a JSON command document using `JsonParserStatic<1024, 80>` and supports command functions including `reset`, `freq`, `rpt`, `open`, `close`, `type`, `sim`, `pwr`, and `stay`.

The command parser mutates `sysStatus` fields for gateway configuration, calls LoRa node mutators such as `LoRA_Functions::instance().changeAlert()` and `LoRA_Functions::instance().changeType()`, publishes command responses through `Particle.publish("cmd", ...)`, and can call `System.reset()` for reset-oriented commands.

### Measurements and Hardware Pins

`takeMeasurements()` in `src/take_measurements.cpp` calls `platformPrepareBatteryMeasurement()`, reads TMP36 temperature with `tmp36TemperatureC(analogRead(TMP36_SENSE_PIN))`, writes internal temperature to `current`, calls `batteryState()`, applies charge policy through `isItSafeToCharge()`, and logs signal strength for the gateway node.

`recordCount()` updates `current.lastCountTime`, `current.hourlyCount`, and `current.dailyCount`, with LED indication on `BLUE_LED`.

`src/device_pinout.cpp` defines RFM95 pins `RFM95_CS`, `RFM95_RST`, and `RFM95_INT`; platform-specific TMP36, button, LED, and wake pins; sensor pins `INT_PIN` and `MODULE_POWER_PIN`; and `initializePinModes()`. `initializePowerCfg(bool enableCharging)` applies cellular `SystemPowerConfiguration` when `HAL_PLATFORM_CELLULAR` is active and returns true on non-cellular platforms.

## 5. Control Flow

### Boot Flow

1. `setup()` logs the platform boot header through `logGatewayBootHeader()`.
2. `initializePinModes()` configures RFM95, button, wake, TMP36, LED, and sensor power pins.
3. `sysStatus.setup()`, `current.setup()`, and `nodeDatabase.setup()` load FRAM-backed state.
4. `takeMeasurements()` writes current temperature and battery fields.
5. `Particle_Functions::instance().setup()` registers the cloud command handler.
6. `ab1805.setup()` and watchdog handling are initialized.
7. `PublishQueuePosix::instance().setup()` initializes queued publish support.
8. `LoRA_Functions::instance().setup(true)` initializes radio and loads NodeDB JSON into the LoRa parser.
9. Local time conversion and gateway time sync decisions are initialized.
10. The state machine is set for runtime operation.

### LoRa Data Report Flow

1. `LoRA_STATE` calls `LoRA_Functions::instance().listenForLoRAMessageGateway()`.
2. `DiagnosticRHMesh::recvfromAck()` receives application packets through RadioHead routing.
3. `listenForLoRAMessageGateway()` validates magic number and writes node metadata to `current`.
4. `nodeConfigured()` checks the parsed NodeDB `jp` for configured node/radio ID pairing.
5. `decipherDataReportGateway()` copies the node report payload into `current`.
6. `acknowledgeDataReportGateway()` builds the ACK payload, sends it with `manager.sendtoWait()`, updates NodeDB fields through `changeAlert()`, `nodeUpdate()`, `writeNodeFrequencyState()`, and `syncGatewayFrequencyWithBatteryBackoff()`, then publishes a direct `status` event when Particle Cloud is connected.
7. The state machine later calls `publishWebhook()` to enqueue cloud webhook payloads through `PublishQueuePosix::instance().publish()`.

### LoRa Join Flow

1. `listenForLoRAMessageGateway()` identifies JOIN_REQ from the packet flag.
2. `decipherJoinRequestGateway()` extracts the node device ID, validates the radio ID through `findNodeNumber()`, appends a node object to `jp` when needed, and records the node sensor type through `changeType()`.
3. `acknowledgeJoinRequestGateway()` sends JOIN_ACK with gateway time, schedule interval, node number, and sensor type.
4. Node frequency fields are written through `writeNodeFrequencyState()` and gateway backoff is synchronized through `syncGatewayFrequencyWithBatteryBackoff()`.

### Cloud Reporting Flow

`publishWebhook(uint8_t nodeNumber)` in `src/LoRA_Particle_Gateway.cpp` builds JSON payloads for node and gateway webhook events. Node payloads include node identity from `LoRA_Functions::instance().findDeviceID()`, packet counters and telemetry from `current`, gateway signal metrics from `getGatewaySignalMetrics()`, and battery context from `gatewayBatteryContext()`. Gateway payloads include release, platform, transport, local/UTC time fields, reset metadata, gateway battery fields, and NodeDB persistence stats from `nodeDatabase.getPersistStats()`.

Webhook events are submitted with `PublishQueuePosix::instance().publish()` using event names `Ubidots-LoRA-Node-v1` and `Ubidots-LoRA-Gateway-v2`. `DISCONNECTING_STATE` uses `PublishQueuePosix::instance().getNumEvents()` and `getCanSleep()` to hold the cloud command window until queued events drain or a hard timeout path is reached.

### Connection Failure, Queue, and Maintenance Paths

`CONNECTING_STATE` starts Particle connectivity through `startNetworkConnect()` and `startParticleConnectGuard()`. If `hasExceededParticleConnectGuardTimeout()` returns true, the state machine clears the guard, sets `sysStatus.alertCodeGateway` and `sysStatus.alertTimestampGateway`, and transitions to `ERROR_STATE`. A separate 10-minute connect timeout logs connection metrics, sets `sysStatus.connectivityMode` to `0`, clears the connect guard, and transitions to `DISCONNECTING_STATE`.

`DISCONNECTING_STATE` holds a minimum cloud command window using `MIN_CLOUD_COMMAND_WINDOW_MS`, logs queued event counts every 15 seconds when events are pending, and checks `PublishQueuePosix::instance().getCanSleep()`. When the minimum window has elapsed and `getCanSleep()` is true, it calls `Particle_Functions::instance().disconnectFromParticle()` when connectivity mode is `0` and transitions to `SLEEPING_STATE`. If `DISCONNECTING_HARD_TIMEOUT_MS` elapses first, it attempts the same disconnect path; a failed disconnect sets the gateway alert fields and transitions to `ERROR_STATE`.

The application source establishes queued publish submission and queue-drain checks through `PublishQueuePosix::instance().publish()`, `getNumEvents()`, `getCanSleep()`, and `loop()`. The inspected application source does not define the queue storage format used during an outage; that behavior is inside the `PublishQueuePosixRK` library dependency.

The inspected application source does not establish a recurring scheduled `System.reset()` path. `System.reset()` is called after the out-of-memory event path persists dirty NodeDB state and waits with `softDelay(2000)`, and it is also reachable from command handling in `Particle_Functions::jsonFunctionParser()`. `ERROR_STATE` establishes a scheduled 30-second path to `nodeDatabase.persistIfDirty()`, `softDelay(2000)`, and `ab1805.deepPowerDown()`.

Other scheduled maintenance visible in `src/LoRA_Particle_Gateway.cpp` includes gateway time sync through `syncGatewayTimeIfNeeded()`, daily current-data reset when `isNewGatewayLocalDaySince(sysStatus.get_lastConnection())` is true in `CONNECTING_STATE`, queue servicing through `PublishQueuePosix::instance().loop()`, watchdog and RTC servicing through `ab1805.loop()`, and storage flush/service calls through `sysStatus.loop()`, `current.loop()`, and `nodeDatabase.loop()`.

### Sleep and Wake Flow

`SLEEPING_STATE` configures `SystemSleepConfiguration config`, including wake sources for the user switch and AB1805 watchdog path, then calls `System.sleep(config)`. After waking, `setup()` is not rerun; execution resumes after `System.sleep(config)` in `loop()`. The state machine then continues through measurement, connectivity, and LoRa/reporting decisions according to the current state and wake cause.

## 6. Data Ownership

| Data | Owner | Runtime access path |
| --- | --- | --- |
| Gateway configuration and gateway counters | `sysStatusData::SysData` in `src/MyPersistentData.h` | Global `sysStatus`; mutated by setup defaults, command parser, state machine, and LoRa frequency synchronization. |
| Current packet/report snapshot | `currentStatusData::CurrentData` in `src/MyPersistentData.h` | Global `current`; written by `takeMeasurements()`, LoRa packet decode, count recording, and platform battery functions. |
| Persistent NodeDB JSON string | `nodeIDData::NodeData::nodeIDJson` in `src/MyPersistentData.h` | Global `nodeDatabase`; loaded and saved through `nodeIDData` methods. |
| Parsed NodeDB operational model | Global `JsonParserStatic` named `jp` in `src/LoRA_Functions.cpp` | Loaded by `LoRA_Functions::setup()`, read and modified by LoRa node management functions. |
| Radio driver and mesh manager | `DiagnosticRH_RF95 driver` and `DiagnosticRHMesh manager` in `src/LoRA_Functions.cpp` | Used by `LoRA_Functions::initializeRadio()`, `listenForLoRAMessageGateway()`, DATA_ACK, and JOIN_ACK paths. |
| Battery telemetry cache | `lastBatteryTelemetryCache` in `src/GatewayPlatform.cpp` | Written by `GatewayPlatform::readBatteryTelemetry()` and read by `GatewayPlatform::lastBatteryTelemetry()`. |
| Time conversion state | `LocalTimeConvert conv` in `src/LoRA_Particle_Gateway.cpp` | Used by local time cache and formatting helpers. |
| Publish queue | `PublishQueuePosix::instance()` | Initialized, serviced, inspected, and used by `src/LoRA_Particle_Gateway.cpp`. |

The NodeDB has split ownership. `nodeIDData` owns persistence of the JSON string, while `LoRA_Functions.cpp` owns the parsed `jp` buffer used for lookup and mutation. Mutator functions in `LoRA_Functions.cpp` change `jp` through `JsonModifier`, then call `nodeDatabase.saveNodeIDJson(jp.getBuffer(), jp.getOffset(), force)` when persistence is requested. If a save fails after mutation, the function reloads JSON from FRAM into `jp`.

## 7. Memory Map

The firmware uses FRAM through `MB85RC64 fram(Wire, 0)` in `src/MyPersistentData.cpp` and `StorageHelperRK::PersistentDataFRAM` subclasses.

| Region | Offset | Object | Source declaration |
| --- | --- | --- | --- |
| Gateway system status | `0` | `sysStatusData::SysData` | `sysStatusData::sysStatusData()` constructor in `src/MyPersistentData.cpp` |
| Current status | `100` | `currentStatusData::CurrentData` | `currentStatusData::currentStatusData()` constructor in `src/MyPersistentData.cpp` |
| NodeDB primary copy | `200` | `nodeIDData::NodeData` | `NODEID_PRIMARY_OFFSET` in `src/MyPersistentData.h` |
| NodeDB backup copy | `NODEID_PRIMARY_OFFSET + sizeof(NodeData)` | `nodeIDData::NodeData` | `NODEID_BACKUP_OFFSET` in `src/MyPersistentData.h` |

`nodeIDData::NODEDB_JSON_BYTES` is `1024`, `nodeIDData::NODEDB_JSON_TOKENS` is `256`, and `nodeIDData::NODEDB_MAX_NODES` is `10`. The operational parser in `src/LoRA_Functions.cpp` and the validation parser in `src/MyPersistentData.cpp` use the same JSON byte and token limits.

The only POSIX filesystem path observed in application source is the corrupt NodeDB preservation path in `src/LoRA_Functions.cpp`: `/usr/nodedb.bad` with temporary path `/usr/nodedb.bad.tmp`, written by `preserveCorruptNodeDb()`.

No retained variable declaration was observed in the inspected `src` files.

Compact source-supported memory inventory:

| Category | Source-supported inventory |
| --- | --- |
| Global and static objects | `SystemSleepConfiguration config`, `AB1805 ab1805(Wire)`, `LocalTimeConvert conv`, `MB85RC64 fram(Wire, 0)`, `DiagnosticRH_RF95 driver`, `DiagnosticRHMesh manager`, `GatewayBatteryTelemetry lastBatteryTelemetryCache`, `SerialLogHandler logHandler`, and singleton `_instance` pointers in `LoRA_Functions`, `Particle_Functions`, `sysStatusData`, `currentStatusData`, and `nodeIDData`. |
| Function-local static state | State-machine timers such as `startLoRAWindow`, `connectionWindowSeconds`, `connectingTimeout`, WiFi connect timing fields, `cloudCommandWindowStart`, `disconnectHardTimeout`, `lastQueueLog`, and `resetTimeout`; platform `antennaSelected`; LoRa diagnostic counters `lastLoggedDio0Count` and `lastSnapshotMs`. |
| JSON parsers | Global NodeDB parser `JsonParserStatic<nodeIDData::NODEDB_JSON_BYTES, nodeIDData::NODEDB_JSON_TOKENS> jp` in `src/LoRA_Functions.cpp`; validation parser `nodeDbValidator` with the same NodeDB limits in `src/MyPersistentData.cpp`; command parser `JsonParserStatic<1024, 80> jp` inside `Particle_Functions::jsonFunctionParser()`. |
| Command `String` use | `Particle_Functions::jsonFunctionParser(String command)` uses local `String variable` and `String function`; LoRa NodeDB functions use `String` for device IDs, restored JSON, formatted time strings, and `stringCheckSum(String str)`. |
| Packet and payload buffers | `uint8_t buf[RH_MESH_MAX_MESSAGE_LEN]`, `uint8_t diagnosticMessage[RH_ROUTER_MAX_MESSAGE_LEN]`, temporary LoRa buffers such as `bufT`, ACK/status buffers such as `char messageString[128]`, join buffer `char nodeDeviceID[25]`, webhook payload buffer `char data[...]`, parser previews `char preview[61]`, state/release label arrays `stateNames`, `loraStateNames`, and `currentPointRelease`. |
| Caches and counters | Gateway local time cache in `src/LoRA_Particle_Gateway.cpp`, platform battery telemetry cache in `src/GatewayPlatform.cpp`, NodeDB persistence stats in `nodeIDData`, LoRa battery backoff state in `src/LoRA_Functions.cpp`, and DIO0 interrupt count in `src/LoRA_Functions.cpp`. |
| Explicit heap allocation | Singleton `instance()` methods allocate with `new LoRA_Functions()`, `new Particle_Functions()`, `new sysStatusData()`, `new currentStatusData()`, and `new nodeIDData()`. |
| STL use | No `std::` use or C++ STL container include was observed in the inspected `src` files. |

## 8. Persistent State

`sysStatusData::setup()` calls `fram.begin()`, applies a 500 ms save delay with `withSaveDelayMs(500)`, and loads `sysStatus`. `sysStatusData::initialize()` sets gateway defaults including node number `0`, structures version, magic number, connectivity mode, reset count, message count, last time sync, frequency minutes, gateway alert fields, open/close hours, and Verizon SIM flag.

`currentStatusData::setup()` follows the same FRAM load pattern for `current`. `currentStatusData::initialize()` calls `resetEverything()`, which sets defaults for node number, temporary node number, node ID, alert fields, daily/hourly/message/success counters, and last count time, and also resets selected `sysStatus` counters.

`nodeIDData::setup()` loads the NodeDB object. `nodeIDData::load()` first reads the primary FRAM NodeDB copy and validates it; if that does not validate, it reads and validates the backup copy, logs restore from backup, and rewrites the primary copy. If neither copy validates, it calls `initialize()`.

`nodeIDData::initialize()` writes the empty JSON database `{"nodes":[]}` through `saveNodeIDJson()`, then verifies both primary and backup FRAM regions. `saveNodeIDJson()` rejects null, zero-length, and oversized input; validates syntax and shape through `validateNodeDbJsonCandidate()`; writes the string into `nodeData.nodeIDJson`; updates the hash; and flushes immediately when `force` is true.

`nodeIDData::save()` writes the backup copy before the primary copy, records persistence timing through `recordPersistSave()`, and calls `PersistentDataBase::save()`. `persistIfDirty()` flushes deferred NodeDB changes, and `maybeLogPersist24h()` logs daily NodeDB persistence counters when Particle time is valid and the 24-hour window has elapsed.

## 9. External Interfaces

| Interface | Source owner | Direction | Data / action |
| --- | --- | --- | --- |
| Particle function `Commands` | `Particle_Functions::setup()` | Cloud to device | JSON command payload handled by `jsonFunctionParser()`. |
| Particle direct publishes | `Particle_Functions.cpp`, `LoRA_Functions.cpp`, `LoRA_Particle_Gateway.cpp` | Device to cloud | Command responses, alerts, status messages, and state transition messages. |
| PublishQueue webhook events | `publishWebhook()` in `LoRA_Particle_Gateway.cpp` | Device to cloud | Queued `Ubidots-LoRA-Node-v1` and `Ubidots-LoRA-Gateway-v2` payloads with `PRIVATE | WITH_ACK`. |
| LoRa mesh radio | `LoRA_Functions.cpp` | Bidirectional local radio | DATA_RPT, DATA_ACK, JOIN_REQ, and JOIN_ACK packet handling through RadioHead RF95/RHMesh. |
| FRAM | `MyPersistentData.cpp` | Device local storage | `sysStatus`, `current`, and primary/backup `nodeDatabase` persistence. |
| AB1805 | `LoRA_Particle_Gateway.cpp` | Device local RTC/watchdog | Watchdog servicing, wake handling, and deep power-down path. |
| TMP36 and battery inputs | `take_measurements.cpp`, `GatewayPlatform.cpp`, `device_pinout.cpp` | Hardware to firmware | Internal temperature, battery SOC, voltage, and battery context fields. |
| POSIX filesystem | `LoRA_Functions.cpp` | Device local file write | Corrupt NodeDB preservation to `/usr/nodedb.bad`. |

`src/config.h` controls local compile-time configuration for diagnostic flags, time sync intervals, timezone, LoRa listen window, cloud timing, WiFi credential loading behavior, and platform antenna selection. It optionally includes `local_secrets.h` when present.

## 10. Runtime Observability

The Reference Gateway uses Particle logging through `Log.info()`, `Log.warn()`, and `Log.error()` throughout the inspected source. Logging surfaces include boot header, reset reason, platform and transport labels, pin mode initialization, Particle connection/disconnection timing, signal strength, state transitions, command parser outcomes, LoRa setup, packet receipt, ACK status, node database loading, NodeDB persistence timing, and PublishQueue status.

`SYSTEM_VERBOSE_LOG(...)` is controlled by `VERBOSE_SYSTEM_LOGS` in `src/config.h`. `LORA_DIAG_LOG(...)` is controlled by `LORA_DIAGNOSTICS` in `src/config.h` and is used by the LoRa diagnostic interrupt, DIO0 snapshots, route discovery diagnostics, and radio setup logging.

`publishStateTransition()` in `src/LoRA_Particle_Gateway.cpp` publishes state transitions to Particle Cloud when connected. `publishWebhook()` includes gateway release, platform, transport, reset metadata, local and UTC time fields, signal metrics, battery telemetry, and NodeDB persistence stats in gateway payloads.

`nodeIDData::recordPersistSave()` logs persistence timing at info, warning, and critical thresholds using `Persist`, `PersistWarn`, and `PersistCrit` messages. `LoRA_Functions.cpp` also records pre-ACK persistence windows with `logPersistWindow()` for join and data ACK paths.

## 11. Architecture Questions

These questions identify architecture boundaries visible in the Reference source and do not assert behavior beyond the inspected baseline:

1. Where are the synchronization and access boundaries between the parsed NodeDB model `jp` in `LoRA_Functions.cpp` and the persistent NodeDB JSON string owned by `nodeIDData`?
2. Which cloud events are considered part of the queued publish contract versus immediate diagnostic/status publishes through `Particle.publish()`?
3. Which gateway time source is authoritative for ACK timestamps when Particle time, LocalTimeRK conversion, and AB1805 RTC state are all present?
4. Which state transitions are externally observable contract points for cloud consumers of `publishStateTransition()` and webhook events?
5. Which platform-specific behavior belongs inside `GatewayPlatform` versus `device_pinout` when adding hardware variants under the current include model?