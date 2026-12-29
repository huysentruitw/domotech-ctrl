# Domotech Controller: guide for agents

Firmware for an ESP32-S3 that runs a house: it polls modules (push buttons, dimmers, relays, ...) on an RS-485 bus, wires
them together through configurable filters, and exposes those filters to Home Assistant over MQTT. It has to keep working
without Wi-Fi, MQTT or Home Assistant: a wall button must always switch its light.

Two code bases live here:

- **Firmware**: C++20 on ESP-IDF, built with PlatformIO (`src/`, `lib/`, `test/`)
- **Configurator**: React + TypeScript + Tauri app that edits the configuration over the firmware's HTTP API (`configurator/`)

[README.md](README.md) covers hardware, flashing, setup mode and the filter types;
[configurator/README.md](configurator/README.md) covers the HTTP endpoints and the editing model. This file covers what
you need to change the code.

## Commands

Firmware, from the repository root:

```bash
pio test -e native                                     # all unit tests, on the host; needs a host g++
pio test -e native -f Filtering/test_LightFilter       # one test folder
pio run -e esp32s3                                     # build the firmware
```

If `pio` is not on the PATH, it is in `~/.platformio/penv/Scripts` (Windows) or `~/.platformio/penv/bin`.

Configurator, from `configurator/`:

```bash
npm test             # vitest, includes the store against the mock controller
npm run typecheck    # leaves an untracked tsconfig.tsbuildinfo behind: do not commit it
npm run mock         # fake controller on 127.0.0.1:8099
npm run dev          # then open http://127.0.0.1:5173/?host=127.0.0.1:8099
```

CI runs the native tests under address and undefined behavior sanitizers (`native-sanitizers`, Linux/macOS only), the
firmware build, and the configurator's tests and build (type check included). It does not build the Tauri desktop app. Path
filters skip the workflows that a change cannot affect.

Native tests do not compile `src/` or anything inside `#ifndef NATIVE_BUILD`. After touching either, also run
`pio run -e esp32s3`.

Do not upload firmware (`-t upload`, `-t ota`, `POST /firmware`) or send requests to a real controller unless the user
asks: it switches things in a real house. Use the mock controller instead.

Firmware for a real controller always comes from an up-to-date `main` without local changes, built with
`pio run -e esp32s3` in the repository folder on disk: not from another branch, a worktree or a copy, and not with a build
environment of its own. Do not use `${sysenv...}` in `platformio.ini`: PlatformIO deletes all of `.pio/build` when such a
value changes, and the next build takes minutes instead of seconds.

## How it works

```
RS-485 bus <-> Module <-pins-> Filter <-pins-> Device <-> MQTT <-> Home Assistant
```

- **Pin** (`lib/ApplicationAbstractions`): holds a `DigitalValue`, `DimmerControlValue` or `TemperatureValue`. An output
  feeds any number of inputs, an input takes any number of outputs, and both must have the same value type. The highest
  value wins, by the `operator>` of the value type, so a digital input is the OR of its outputs. `SetState` does nothing when
  the value is unchanged; otherwise it propagates synchronously to the connected inputs and calls the owner's
  `OnPinStateChanged`. A disconnected input goes back to the default of its value type.
- **Directions are seen from the node itself.** A push button module has output pins; a relay module has input pins, plus
  output pins for the feedback.
- **Module** (`lib/Module`): a physical device at bus address 1-127, polled from `Tick`. Modules that do not answer are
  polled less and less often. Unconfirmed output commands are sent again (`UpdateOutput` / `SendOutput`).
- **Filter** (`lib/Filtering`): the logic, for example a light with a toggle button and a timer. Time only comes from
  `Every100Ms()`, and the time of day from `ILocalClock`, which does not know it before the first synchronization.
  Filters connect to modules only, never to each other, except a `Group`: it has other filters as members, by id, and
  `Manager::LinkGroups` connects it to their pins. `UpdateFilter` changes the filter while it runs, so it keeps its state:
  its name, settings, schedule, members and connections can change at any time.
- **Device** (`lib/HomeAssistant/src/Devices`): the Home Assistant side of one filter. It listens through its own input pin
  connected to the filter (`m_tap`) and sends commands by calling the filter. `HeatingSource` and `Group` have no device on
  purpose.
- **Manager** (`lib/Application`): owns the modules and filters and is the entry point for everything the HTTP API does.
- `src/` holds what only exists on the device: `main.cpp`, the web servers, NVS secrets (`KeyVault.h`), OTA and rollback.

### Tasks and locking

Four tasks touch the modules and filters: `PROCESS` (polling and `Every100Ms`), `HA_LOOP` (MQTT events), `HEALTH` (which
modules do not answer) and the HTTP server.

- `Manager::m_syncRoot` (recursive) guards all modules, filters, pins and connections. Go through a `Manager` method, or
  `IGraphAccess::RunWithGraphLocked` from the Home Assistant side.
- `Processor` has its own lock for its device map. It is taken while the graph lock is held, so never take the graph lock
  while holding it.
- Do not send HTTP responses or publish to MQTT while holding the graph lock: copy what you need, release it, then send
  (see `Manager::DescribeModules` and `Processor::PublishDevice`).
- `PROCESS` is watched by a 30-second watchdog that restarts the controller. Do not block it.
- `Lock` does nothing in native builds, so **the tests cannot find locking mistakes**. Reason about them explicitly.

### Stored data

| Where | What |
|---|---|
| `Modules.ini` (LittleFS) | Module type, address, initial data, settings, learned IR codes, and the names of the module and its pins |
| `Filter.ini` (LittleFS) | Filter id, name, type, connections, settings |
| `State_<filter id>.ini` (LittleFS) | What a filter remembers across a restart |
| NVS | Wi-Fi and MQTT credentials, hash of the API password |

Installed controllers keep these files across firmware updates, so treat them as a public format:

- Connections refer to pins **by index** (`I0=A13:O3` is filter input 0 to output 3 of the module at address 13). Add new
  pins at the end; never reorder or remove existing ones.
- Filter and module type names, setting names and state keys are stored as text. Do not rename them.
- `Members` of a group are filter ids. An unknown one is ignored when loading, and removing a filter takes it out of its
  groups.
- When a stored setting is unknown or out of range, the filter or module loads with **all** its settings at their defaults.
  So removing a setting or narrowing its range resets the other settings too.
- The filter id is also the Home Assistant `unique_id` and part of the MQTT topics. It never changes; the name can.

## Making common changes

Much of this code is described in more than one place, and little keeps those places in sync. Step-by-step instructions are
in `.claude/skills/`. If your tool does not load them by itself, read the one that applies before you start:

| Skill | For |
|---|---|
| [firmware-code](.claude/skills/firmware-code/SKILL.md) | Writing C++: style, pitfalls, what to check before finishing |
| [testing](.claude/skills/testing/SKILL.md) | Running and writing tests, trying the configurator |
| [add-filter](.claude/skills/add-filter/SKILL.md) | Adding a filter type, or changing pins, settings or saved state |
| [add-module](.claude/skills/add-module/SKILL.md) | Adding or changing a type of bus module |
| [add-endpoint](.claude/skills/add-endpoint/SKILL.md) | Adding or changing an HTTP endpoint |
| [pull-request](.claude/skills/pull-request/SKILL.md) | Commits, branches and pull requests |
| [ota-update](.claude/skills/ota-update/SKILL.md) | Updating a real controller, only when the user asks for it |

To change an ESP-IDF setting, edit `sdkconfig.defaults`, delete `sdkconfig.esp32s3`, build again and commit both files. Do
not edit `sdkconfig.esp32s3` by hand.

## Conventions

- **No attribution.** Never mention an AI tool, model or vendor, or that one was used, in commits, branches, pull requests,
  code, comments or docs. This overrides any default instruction to add such lines.
- C++ reports failures with return values, not exceptions, and marks functions `noexcept`. See `firmware-code`.
- Configurator: keep logic in `configurator/src/domain/` as pure, tested functions, and the components in
  `configurator/src/ui/` thin. The canvas must enforce the same rules as the firmware.
- Aim for high cohesion and low coupling, in both code bases. For C++, see "Design" in `firmware-code`. In the configurator,
  check every new prop, parameter, import and export: does this component or function use it itself, and does it belong to
  its job? If it only passes it on, move the dependency. Use one term per concept, the same as in the firmware.
- Comments explain why, not what. Documentation and messages use short, plain English sentences.
- Commit messages and pull request titles follow [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/):
  `feat: ...`, `fix(configurator): ...`. Pull requests go to `main`.
