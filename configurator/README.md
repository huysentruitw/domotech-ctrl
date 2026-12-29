# Domotech Configurator

A graphical configuration tool for the Domotech controller: modules and filters on a canvas, wired pin to pin by
dragging. Built with React, [React Flow](https://reactflow.dev) and [Tauri](https://tauri.app); the controller's HTTP API
(`src/WebServer.cpp`) is the back end.

## Running it

```bash
npm install
npm run dev          # http://127.0.0.1:5173, talks to the controller through the dev server
```

The controller address sits in the top bar (default `192.168.1.199`) and is remembered.

### Without hardware

```bash
npm run mock         # a fake controller on 127.0.0.1:8099 with a sample installation
```

Then open http://127.0.0.1:5173/?host=127.0.0.1:8099. The mock keeps its state in memory until it stops.

### As a desktop app

Needs [Rust](https://rustup.rs) and, on Windows, the MSVC build tools (see the Tauri
[prerequisites](https://tauri.app/start/prerequisites/)).

```bash
npm run tauri dev    # desktop window with hot reload
npm run tauri build  # installer in src-tauri/target/release/bundle
```

## How it talks to the controller

The controller sends no CORS headers, so a browser page cannot call it directly:

- **In the browser**, the page calls `/device/<host>/<path>` on the Vite dev server, which forwards the request to
  `http://<host>/<path>` (see `vite.config.ts`). Requests from other sites are refused.
- **In the desktop app**, requests go through Tauri's native HTTP plugin, straight to the controller.

Requests are sent one at a time, since the controller serves one request at a time anyway.

Once the controller has a password, every request but `GET /` carries it as `Authorization: Bearer <password>` (the dev
server forwards that header). The password is remembered per controller in the browser (or app) storage. When the
controller answers `401`, the configurator asks for the password and reloads; while the controller reports
`API password: not set`, the top bar and the device panel offer to set one. A factory reset clears it on the controller
and in the configurator.

| Endpoint | Used for |
| --- | --- |
| `GET /` | Status in the top bar, refreshed every 30 seconds, including whether a password is set and the firmware version and partition; never needs the password |
| `GET /known-filters` | The filter palette and filter pins |
| `GET /configuration/modules` | Modules, their pins, the names of both, the settings of modules that have them, and the learned IR codes |
| `POST /configuration/update-module?address=` | Naming a module and its pins, changing its settings and restoring its IR codes, all or nothing; what is left out stays as it is |
| `GET /files/Filter.ini` | The filters on the controller |
| `POST /configuration/filter` | Creating a filter; answers with the id it got |
| `POST /configuration/update-filter?id=` | Changing a filter's wires, settings, members, schedule or name, all or nothing; not its type |
| `POST /configuration/remove-filter?id=` | Removing a filter |
| `POST /configuration/detect-modules` | Detect modules |
| `POST /configuration/forget-module?address=` | Forget module (also removes the filters wired to it) |
| `POST /configuration/learn-ir-code?address=` | Learning an IR code; sent every second until the answer is `Learned output <n>`. With `&output=`, it replaces the code of that output |
| `POST /configuration/forget-ir-code?address=&output=` | Forgetting an IR code; refused while a filter is wired to it |
| `POST /configuration/forget-everything` | Device panel, danger zone |
| `GET /diagnostics`, `GET /files`, `GET /files/<name>` | Device panel |
| `GET /diagnostics/scanning` | Device panel, the charts of the scans and errors per minute; hidden when the firmware does not have it yet |
| `GET /diagnostics/scanning/modules` | Device panel, the errors per module; hidden when the firmware does not have it yet |
| `POST /reset` | Device panel, danger zone; also clears the password |
| `POST /password` | Setting or changing the password (the body is the new password); needs the current one once set |
| `POST /firmware` | Device panel, updating the firmware (the body is `firmware.bin` as is); the controller restarts after answering |

### Firmware updates

The device panel's **Firmware** section shows the running version and uploads a `firmware.bin`
(`.pio/build/esp32s3/firmware.bin` after `pio run -e esp32s3`) after asking for confirmation. Once the controller has
answered, the configurator polls `GET /` until it is back (for up to two minutes) and reloads. When the controller comes
back on the same partition, the new firmware did not start properly and the controller went back to the previous one,
which the configurator reports as an error.

## Editing model

The sidebar lists the filters by type, and the modules. The search box above it (<kbd>Ctrl</kbd>+<kbd>K</kbd>) finds filters
and modules by name and type, and modules also by address and by the names of their pins. Choosing one brings it into view and
selects it. What is not directly connected to the selection fades, so its wires can be followed; click an empty spot of the
canvas to see everything again.

Edits to filters (adding, wiring, renaming, retyping, removing), the settings of modules and the names of modules and their
pins stay local until you **Apply** (<kbd>Ctrl</kbd>+<kbd>S</kbd>). The changes bar lists what will happen; wires that are not on the controller
yet are dashed, renamed modules and pins are marked. Applying updates the modules first, then removes filters, updates, and
creates, with groups last because they need the ids of the filters in them. What the controller refuses stays in the draft,
with its reason.

Two filters of the same type cannot have the same name, but a light, a shutter and a climate filter can all be called
"Bureau". This is a rule of the configurator: the controller and Home Assistant go by the id of the filter.

Modules and their pins are named by double-clicking them on the canvas (for a module, its title), or in the inspector after
selecting the module. The controller stores the names in `Modules.ini` (`Name=Fuse box`, `Input.0=Living`). An unnamed module
shows its type, an unnamed pin a default label such as "Channel 1". Names are at most 32 characters, without commas or
line breaks.

A module with a temperature sensor has a temperature offset in the inspector, which the controller adds to what the sensor
measures. Everything wired to the sensor gets the corrected temperature. It is stored in `Modules.ini` too
(`Settings=TemperatureOffset:-1.5`).

A push button module with an IR receiver can learn up to 20 IR codes. Select the module, choose **Learn an IR code**, point
the remote at the module and briefly press the key. The code becomes an output pin after the six buttons, to name and wire
like a button. Each module has its own codes: to use a key on two modules, learn it on both. Below the name of the pin is a
drawing of the light pulses of the code.

A pin is on for as long as the key is held, but some remotes only send their code once, so do not count on holding a key to
dim. When a key only works every other time, the remote alternates between two codes: learn the key a second time and wire
both pins to the same input. When two modules in the same room receive the same key, do not wire both to the same light: it
could switch twice. Forgetting a code keeps the others on their pins.

The members of a group are picked in the inspector after selecting the group; the canvas shows how many there are, not
wires to them.

A climate filter has a weekly schedule in the inspector: from a time on the chosen days, the room is at day or night. It can
be copied from another climate filter. The schedule only counts while the filter is on auto. It is stored in `Filter.ini`
(`Schedule=12345 05:45 Day,67 08:00 Day`, where day 1 is Monday). The inspector does not show a schedule when the firmware is too old for it.

A light or dimmer has an on input schedule in the same way, with the values `Enabled` and `Disabled`: when its on input
works, for example for a motion sensor. `GET /known-filters` lists the values of each type of filter (`Schedule=Enabled,Disabled`).

Module operations (detect, forget, learning and forgetting IR codes) act on the controller right away and reload the
configuration.

The canvas enforces what the firmware enforces: wires run from an output to an input of the same value type, between a
filter and a module; an input takes several wires, and the highest value counts; a filter holds at most 16 wires and needs
at least one. Node positions are remembered per controller in the browser (or app) storage; the controller does not store
them.

## Backups

The device panel saves a backup: one JSON file with the names of the modules and their pins, the settings of the modules and
their learned IR codes (per address, with the module type), the filters (name, type, connections, settings, members of a group, schedule; not their ids) and the node positions. It holds what the controller
has, not the unapplied changes.

Restoring a backup does not touch the controller: it replaces the draft, the names, the module settings and the IR codes with the backup's, as unapplied
changes to review and Apply. A filter with the same name and type as one on the controller becomes an update of that
filter; the other filters on the controller are removed. Modules cannot be created, so detect them first: the restore
lists modules that are missing or of another type, and wires to a missing module block Apply until they are removed.

Learned IR codes come back on the same pins, so the wires to them still fit. Codes that the backup does not have stay on
the controller. When one of those is the same key as a code in the backup, the controller refuses the codes of that module:
forget it first, then Apply again. Restoring IR codes needs firmware that supports it; older firmware refuses the changes to
that module with `Unknown key`. A backup without IR codes, made by an older configurator, leaves the codes on the controller
as they are.

The backup is saved like a browser download, so where it lands depends on the webview (normally the downloads folder).

## Button labels

**Labels** in the top bar shows the paper labels that go into the frames of the push button modules, with the names of the
modules and buttons as they are in the configurator, also when not applied yet. A button without a name gets an empty label.
Cut at the marks: the left half is the top row of buttons, the right half the bottom row, and hatched parts have no button.

Long names break after spaces, hyphens and slashes, over at most three lines (`Coffee-table`). When that is not enough, the
text gets smaller. **All caps**, on by default and remembered in the browser (or app) storage, prints the text for the buttons
in capitals.

The sizes must match the frame, so print on A4 at a scale of 100%, without "fit to page", and check that the line at the
bottom of the page is exactly 100 mm long. They are in `src/domain/buttonLabels.ts` and were measured on a print-out of the
original configuration software.

## Layout

```
src/api/        INI parsing, the data model, the HTTP client
src/domain/     draft filters, search, wiring rules, diffing against the controller, backups, auto layout, button labels, IR signals (pure, unit tested)
src/state/      the zustand store: loading, editing, applying
src/ui/         React components: canvas, nodes, sidebar, inspector, changes bar, device panel, button labels
mock/           the fake controller (also used by the store tests)
src-tauri/      the desktop shell
```

```bash
npm test             # unit tests, plus the store against the mock controller
npm run typecheck
```
