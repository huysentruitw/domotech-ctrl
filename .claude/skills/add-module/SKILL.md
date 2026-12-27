---
name: add-module
description: Add support for a type of RS-485 bus module to the Domotech firmware, or change how an existing module is polled or commanded. Use for work in lib/Module or on the bus protocol.
---

# Adding or changing a module

A module is a physical device on the bus. The type numbers and commands are fixed by the hardware: do not guess them. If the
user or the existing code does not give them, ask.

## Adding a type

1. `ModuleType.h` and the names in `ModuleType.cpp`. Some types (`Temperature`, `Audio`) are already listed
   there without an implementation.
2. A class in `lib/Module/src/Modules`, and its case in `ModuleFactory.cpp`
3. Tests in `test/Module`, with `MockBus`
4. `MODULE_TYPES` in `configurator/mock/controller.mjs`
5. `moduleTypeLabel` and `modulePinLabel` in `configurator/src/ui/labels.ts`; for buttons, also `SHAPES` in `configurator/src/domain/buttonLabels.ts`
6. The module list in `README.md`

Start from `TeleruptorModule` for a module with outputs and feedback, or `InputModule` for one that only reports.

## How a module works

- Directions are seen from the module: a button is an **output** pin, a relay is an **input** pin, and the feedback of a relay
  is an output pin.
- `CreateFromInitialData` creates the pins from the 16 bits that the module reports during detection. `GenerateInitialData`
  must return a value from which it recreates the same pins: `Modules.ini` stores it, and it is used at every start.
- Settings work like those of a filter: describe them with `DefineSettings` in the constructor, read them with `GetSetting`,
  and override `OnSettingsChanged` to apply a change right away. `Modules.ini` stores them, so do not rename or narrow them.
  Add them to `MODULE_SETTINGS` in the mock controller, and a hint to `settingHint` in `labels.ts`.
- When a module has more to remember than settings, override `WriteStoredData` and `LoadStoredData`, as
  `PushButtonIrModule` does for IR codes. Keep anything about one type of module out of `ModuleCollection`.
- Filters connect by pin index, so never reorder the pins of an existing module.
- `Process` is one poll. Return `Success = false` when the exchange failed, so that the module is polled less often, and
  `BoostPriority = true` to be polled on every tick for a while. A module that reports what people do passes `InputPriority`
  to the constructor of `Module`, to be polled more often than the others.
- `Exchange(data, forceDataExchange)`: without forcing, a module may answer briefly that nothing changed, and then
  `RespondedWithTypeAndData` is false. Force it until the first full answer, to learn the state after a start.
- Send commands from `OnPinStateChanged` through `UpdateOutput(pin)` and override `SendOutput`. Return whether the module
  confirmed the command: if not, it is sent again after the next successful poll. A module can have at most 16 input pins.
- When a module stops answering, its pins keep their last value. Override `OnStoppedAnswering` when acting on an old value
  does harm, as `PushButtonTemperatureModule` does for its temperature, and force the next exchange to learn it again.
- The bus is slow (9600 baud, 16 ms timeout) and every module shares it. Keep the number of exchanges per poll low.
