[![Firmware build](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/platformio-build.yml/badge.svg)](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/platformio-build.yml)
[![Firmware tests](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/platformio-test.yml/badge.svg)](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/platformio-test.yml)
[![Configurator build](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/configurator-build.yml/badge.svg)](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/configurator-build.yml)
[![Configurator tests](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/configurator-test.yml/badge.svg)](https://github.com/huysentruitw/domotech-ctrl/actions/workflows/configurator-test.yml)

# Domotech Controller

ESP32-based home automation controller for managing various modules like dimmers, push buttons, and teleruptors through a modular RS-485 bus system. Features WiFi connectivity, Home Assistant integration via MQTT, and a comprehensive filtering system for advanced input processing.

## Features

- **Built on ESP32** using ESP-IDF framework
- **Modular architecture** supporting multiple device types:
  - Dimmer modules for light control with brightness adjustment
  - Push button modules (plain, with LEDs, with a temperature sensor, or with an IR receiver)
  - Input modules for digital inputs
  - Relais and teleruptor modules for switching outputs
- **RS-485 bus communication** for reliable device-to-controller communication
- **WiFi connectivity** with station and access point modes
- **Home Assistant integration** via MQTT for seamless home automation
- **Configuration management** through INI files stored in LittleFS
- **Advanced filtering system** for input processing and debouncing
- **Persistent storage** with LittleFS file system support
- **Thread-safe operations** with built-in locking mechanisms
- **Comprehensive unit testing** support for native environment

## Requirements

- PlatformIO (the `espressif32@8.0.0` platform, ESP-IDF 6.1, is installed automatically)
- ESP32-S3-DevKitC-1 with an ESP32-S3-WROOM-1 **N16R8** module (16 MB flash, 8 MB PSRAM); see [Hardware](#hardware)
- Visual Studio Code with PlatformIO extension (recommended)

## Project Structure

- `src/` - Main application source code
  - `main.cpp` - Application entry point
  - `WebServer.*` - HTTP server for normal operation
  - `SetupWebServer.*` - HTTP server for setup mode
  - `SystemClock.*` - SNTP time synchronization and time zone
  - `KeyVault.h` - Credentials management (stored in NVS)
  - `OtaFirmwareWriter.h`, `FirmwareRollback.*` - Firmware updates over the network and rolling back a failed one
- `lib/` - Project libraries
  - `Application/` - Core application logic and module management
  - `ApplicationAbstractions/` - Interface definitions
  - `Bus/` - RS-485 bus communication system
  - `Filtering/` - Input filtering and processing implementations
  - `Firmware/` - Validating and writing a firmware update
  - `HomeAssistant/` - MQTT integration and device bridge
  - `Ini/` - Configuration file handling (reading/writing)
  - `Locking/` - Thread-safe synchronization primitives
  - `Module/` - Module type implementations and bus scanner
  - `Storage/` - Persistent storage abstraction (LittleFS)
  - `Wifi/` - WiFi connectivity management
- `test/` - Comprehensive unit tests for all major components
- `configurator/` - Graphical configuration tool (React, React Flow, Tauri) that uses the HTTP API
- `yaak/` - [Yaak](https://yaak.app) requests for every HTTP endpoint
- `include/` - Header files
- `partitions/` - Flash partition table

## Hardware

The firmware targets the ESP32-S3-DevKitC-1 with an ESP32-S3-WROOM-1 N16R8 module. Connections:

| Signal | GPIO |
|---|---|
| RS-485 TX | 42 |
| RS-485 RX | 41 |
| RS-485 DE/RE | 40 |
| Status LED | 39 |
| 5 V supply | 5V0 |

### Memory

| | |
|---|---|
| Flash | 16 MB: two 4 MB app partitions, a 64 KB core dump, ~7.9 MB LittleFS (`partitions/esp32s3_16mb.csv`) |
| Internal RAM | 512 KB, for task stacks, DMA and code that must run from RAM |
| PSRAM | 8 MB octal: `malloc()` puts all other data here, Wi-Fi and network buffers included |

`sdkconfig.defaults` holds every setting that differs from the ESP-IDF defaults; `sdkconfig.esp32s3` is generated
from it. `GET /` and `GET /diagnostics` show internal RAM and PSRAM separately. `GET /diagnostics` also lists the
modules that do not answer on the bus, and why the controller last restarted.

`GET /diagnostics/scanning` shows how well the modules could be polled in the last 24 hours, since the controller started
at most. It has one line for each minute, the oldest first: the scans (polls and commands), the retries before a module
answered, and the scans that got no answer at all. Zeros at the end of a line are left out, and the first line tells how
many seconds ago the last minute ended. When a module stops answering, only its first five failures count. The
configurator shows this as charts. Many retries or failures point to a bad cable or connector.

`GET /diagnostics/scanning/modules` helps to find it: it has the totals of each module for the same 24 hours, one line
per module. A module that did not answer in that time has no line.

A watchdog restarts the controller when the loop that handles the modules and filters hangs for 30 seconds.

## Building and Testing

### Setup

1. Install [PlatformIO](https://platformio.org/)
2. Clone this repository
3. Open in VS Code with PlatformIO extension

### Building

```bash
# Build the firmware
pio run -e esp32s3

# Build tests (native environment)
pio run -e native
```

### Testing

```bash
# Run all unit tests
pio test -e native

# Run specific test
pio test -e native -f Application/test_FilterCollection
```

### Flashing

Connect the board's USB-C port marked **UART** and run:

```bash
pio run -e esp32s3 -t upload

# Monitor serial output
pio run -e esp32s3 -t monitor
```

PlatformIO finds the COM port by itself; with more than one serial device connected, pass `--upload-port COMx`.
Windows may need WCH's CH343 driver for that port.

### Firmware Updates Over the Network

The flash holds two app partitions of 4 MB (`app0` and `app1`, see `partitions/esp32s3_16mb.csv`): an update goes to
the one that is not running, so the running firmware stays as a fallback. `POST /firmware` takes the image
(`.pio/build/esp32s3/firmware.bin`) as its body, needs the API password like any other request, and restarts the
controller after answering; the [configurator](configurator/README.md)'s device panel does all of this. `GET /` shows
the running version (from `git describe`) and partition.

The `ota` target builds the firmware and uploads it this way, without a USB cable. It uses the same build as a USB upload,
and takes the controller's address and API password from environment variables:

```powershell
$env:DOMOTECH_HOST = "192.168.1.50"
$env:DOMOTECH_API_PASSWORD = "..."
pio run -e esp32s3 -t ota
```

In VS Code it is in the project tasks of `esp32s3`, under Custom. Set the variables as user environment variables and
restart VS Code first.

The new firmware has to prove itself: it is only kept once it has joined the Wi-Fi network and started its web server
within 60 seconds. If it crashes or hangs before that, the controller goes back to the previous firmware.

A new board needs one USB flash first, which writes the partition table and a bootloader that can roll back. From then
on, updates can go over the network.

To move from an earlier controller, back up its configuration with the configurator, flash the new board over USB, go
through setup mode (Wi-Fi, MQTT and the API password live in NVS and do not move) and restore the backup. Home
Assistant entities keep their IDs, which come from the filters, not from the board. Do not run both controllers on
the same broker at once.

## Configuration

The device automatically enters setup mode in the following scenarios:
- No WiFi credentials are stored in NVS (Non-Volatile Storage)
- After a start, the configured WiFi network stays out of reach for 5 minutes. The modules and filters keep running, and setup mode closes by itself once the network is back

The modules and filters start without waiting for the network, so wall buttons work right after a power cut, also when the router starts slower or not at all. When the connection is lost later on, the controller keeps reconnecting and does not enter setup mode; restart it after changing the name or password of the network.

### Setup Mode

When in setup mode:
1. The device starts an **Access Point** with:
   - **SSID**: `DOMOTECH_CTRL`
   - **Password**: `domotech`
2. Connect to this access point and open **http://192.168.4.1/** in a browser. The page does not open by itself, so type the address. If a phone stays on mobile data because the access point has no internet, turn mobile data off.
3. On the setup page:
   - Pick your WiFi network from the list of networks in range (**Scan again** refreshes it), or type its name for a hidden network, and enter its password
   - Set the MQTT broker details (URI such as `mqtt://192.168.1.10:1883`, username, password)
   - The page does not show stored passwords. Leave a password empty to keep it; after changing the network, the broker or its username, enter the password again
   - Press **Save and reboot**: the device restarts and joins your WiFi network
4. Without stored WiFi credentials the LED blinks slowly while in setup mode; otherwise it shows the running modules as usual

<img src="docs/images/setup-page.png" alt="Setup page with the WiFi networks in range and the MQTT broker details" width="320">

Modules and filters are configured over the HTTP API of the normal web server once the device is on your network, most easily with the graphical [configurator](configurator/README.md): wire modules and filters together on a canvas.

![Configurator with push buttons on the left wired through filters to a dimmer and teleruptors on the right](docs/images/configurator.png)

### API Password

Until a password is set, anyone on the network can use the HTTP API. Set one with `POST /password` (the body is the password: 1 to 64 printable ASCII characters, without surrounding spaces), or from the configurator's device panel; whoever does so first claims the controller. From then on every request except `GET /` must carry `Authorization: Bearer <password>`, or is answered with `401`; that includes changing the password. `GET /` tells whether a password is set (`API password: set`).

The controller stores only a SHA-256 hash of the password in NVS. A factory reset (`POST /reset`) clears it along with the Wi-Fi and MQTT credentials. A forgotten password can only be cleared over USB, by erasing the NVS partition, for example with `esptool --chip esp32s3 --port COMx erase-region 0x9000 0x5000`: that also clears the Wi-Fi and MQTT credentials, so the device starts in setup mode, but modules and filters on LittleFS are kept.

### Configuration File

Device settings are persisted in NVS (Non-Volatile Storage) and on the device's LittleFS storage:
- WiFi SSID and password
- Home Assistant MQTT connection details (URI, username, password)
- A hash of the API password, once one is set
- Module configurations (addresses, types, names, pins)
- Filter definitions and connections
- What a filter has to remember: the last brightness of a dimmer and whether it is on, a timer that is running, and the mode and preset of a climate filter
- Bus parameters

After a firmware update, another restart or a power cut, lights, switches and shutters go on with what their feedback reports. Without feedback connected, they go off. Dimmers have no feedback and go back to the level they had. A heating source switches off its boiler and lets the pump run on.

After initial setup, the device will automatically connect to the configured WiFi network and Home Assistant MQTT broker on startup.

## Supported Module Types

Modules are the physical devices found on the RS-485 bus:

- **Dimmer**: Dimmable light outputs
- **Input**: Digital inputs
- **Push Button**: Momentary push buttons
- **Push Button with IR**: Six push buttons combined with an infrared receiver, which can learn up to 20 IR codes of a remote control. Learned codes work like extra push buttons
- **Push Button with LED**: Push buttons with controllable LEDs
- **Push Button with Temperature**: Push buttons combined with a temperature sensor, with a setting to correct what the sensor measures by up to 5 °C
- **Relais**: Relay outputs with feedback
- **Teleruptor**: Toggle relay outputs

## Supported Filter Types

Filters connect module pins together and expose them to Home Assistant:

- **Switch**: On/off control with separate toggle, on and off inputs, exposed as a switch
- **Light**: On/off control with separate toggle, on and off inputs and an optional timer and weekly schedule for the on input, exposed as a light
- **Dimmer**: Brightness control with separate toggle, on and off inputs and an optional timer, level and weekly schedule for the on input, exposed as a dimmable light
- **Shutter**: Open/close/stop motor control with feedback, a limited run time and a pause before reversing, exposed as a cover; with its open and close times set, also with a position
- **Climate**: Room thermostat that drives a valve, with day and night temperatures, a weekly schedule and separate day, night, off and auto inputs, exposed as a climate device; closes the valve when the module that measures the temperature stops answering
- **DigitalPassthrough**: Forwards a digital input to a digital output, exposed as a binary sensor
- **HeatingSource**: Runs a boiler and circulation pump while any of up to six inputs asks for heat, with a start delay for the boiler and an overrun for the pump; not exposed to Home Assistant
- **TemperatureSensor**: Reads a module's temperature, exposed as a temperature sensor
- **Group**: Switches off all its members (switches, lights and dimmers) with one or more buttons, and tells whether any of them is on, for the LED of those buttons; not exposed to Home Assistant

A climate filter in the mode **auto** goes to day or night by its weekly schedule, for example to warm up the bathroom before you wake on weekdays. The time in the schedule is when heating starts, not when the room is warm. Day, night and off leave auto until it is chosen again, with the auto input or in Home Assistant. A target temperature set during auto lasts until the next time in the schedule. The controller follows the schedule by itself, but gets the time from the internet: after a power cut, it stays at the last preset until it knows the time. The time zone is that of Belgium (`POSIX_TIMEZONE` in `src/main.cpp`).

A light or dimmer can have an **on input schedule**, which tells when its on input works. So a motion sensor can switch on the light in the storage room during the day only, and the one upstairs at night only: `Schedule=1234567 22:00 Enabled,1234567 06:30 Disabled`. While the on input is disabled, the toggle and off inputs and Home Assistant still work. A light that is on when the input gets disabled finishes its timer, and new motion does not extend it. The schedule applies to everything that is wired to the on input, so wire a wall button to the toggle input. The on input always works without a schedule, and after a power cut until the controller knows the time.

A schedule is stored with the filter as days, time and value, where day 1 is Monday: `Schedule=12345 05:45 Day,12345 08:00 Night,67 08:00 Day`. Each value lasts until the next time in the schedule, also past midnight and into the next week.

An input takes several wires, and the highest value counts: an on/off input is on while any of them is on, a dimmer channel follows the brightest, and a thermostat the warmest sensor. So to control a light with several buttons, wire each button to the same toggle input. A filter holds at most 16 wires in total.

## Health in Home Assistant

The controller itself is the device **Domotech Controller** in Home Assistant, with these sensors:

| Sensor | Shows |
|---|---|
| Modules not answering | The modules that do not answer, for example `A11, A13`, or `none` |
| Wi-Fi signal | The signal strength |
| Running since | When the controller started; unknown until it got the time from the internet |
| Reason of last restart | For example a power cut, a crash or the watchdog |

## License

This project is licensed under the MIT License - see the LICENSE file for details.

