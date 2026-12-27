---
name: add-filter
description: Add a filter type to the Domotech firmware, or change the pins, settings or saved state of an existing one, across firmware, Home Assistant, configurator and mock. Use for any change to what a filter offers or looks like from outside.
---

# Adding or changing a filter

A filter is described in several places that nothing keeps in sync for you. Work through the list that applies.

## Rules for existing filters

Installed controllers keep their files across updates, so:

- Add new pins **at the end**. Connections are stored by pin index, so never reorder or remove pins.
- Do not rename the filter type, its settings or its state keys.
- Avoid removing a setting or narrowing its range: a stored value that is no longer valid resets **all** settings of that
  filter to their defaults. If it has to happen, tell the user.
- The default of a new setting must keep the behavior that existing filters have now.

## Changing pins or settings

1. The filter in `lib/Filtering/src/Filters`, with tests in `test/Filtering`
2. The expected descriptor in `test/Application/test_KnownFiltersWriter/test_KnownFiltersWriter.cpp`
3. `FILTER_TYPES` in `configurator/mock/controller.mjs`, a hand-written copy of that descriptor
4. For a setting: `settingHint` in `configurator/src/ui/labels.ts`; for a new unit, `SettingUnit` in
   `SettingDescriptor.h` and `unitLabel` in `labels.ts`
5. The device in `lib/HomeAssistant/src/Devices` with its tests, if Home Assistant should see the change
6. The filter list in `README.md`, if its description changed

A filter can have at most 16 connections.

A filter follows a weekly schedule after `DefineScheduleValues` in its constructor. Like settings, the values are stored as
text and are in the descriptor, the mock, and `scheduleLabel` and `scheduleHint` in `labels.ts`.

## Adding a type

Everything above, and:

1. `FilterType.h` and the names in `FilterType.cpp`, with a new number
2. Both `KnownFilterTypes` in `FilterFactory.h` and `TryCreateFilter` in `FilterFactory.cpp`
3. A device and its case in `HomeAssistantBridge::RegisterAsDevice`, unless Home Assistant should not see it (like
   `HeatingSource` and `Group`)
4. The icon in `configurator/src/ui/nodes.tsx`, and `filterTypeLabel` and `filterTypeHint` in `labels.ts`
5. Tests: the filter, its device, `test_FilterType`, `test_FilterFactory` and `test_HomeAssistantBridge`

Start from `DigitalPassthroughFilter` for a simple filter, or `LightFilter` for one with settings, a timer and saved state.

## How a filter works

- The constructor creates the pins with `PinFactory`, then calls `DefineSettings`, then loads its state. Settings and
  connections are applied **after** the constructor: act on loaded state in the first `Every100Ms`, as `ResumeOnTimer` in
  `LightFilter` does.
- Settings, the schedule and connections can also change later, while the filter runs. Read them when you need them, and do
  not keep a copy. Override `OnSettingsChanged` when a setting can no longer support what the filter is doing, and
  `OnOutputsDisconnecting` when it has to switch off before its outputs move, as `ShutterFilter` does.
- Time only comes from `Every100Ms()`. Count in steps of 100 ms. For the time of day, take an `ILocalClock*`, which may be null
  and may not know the time yet, as `ClimateFilter` does.
- With a feedback input connected, the feedback decides what the state is. Without it, assume the command worked.
- Modules keep their state while the controller restarts. At its first answer, a module is sent the state of every connected
  output: what the feedback just reported, or else what the output pin was created with. That is off, unless the filter
  saved it, as `DimmerFilter` does.
- To save state, take an `IFilterStateStore*`, which may be null, pass it on in `FilterFactory`, and save only after the
  state has been stable for `SaveDelayIn100Ms`.

## How a device works

- `SubscribeToStateChanges` connects the device's own input pin to an output of the filter; its `OnPinStateChanged` only
  calls `EnqueuePublishState`.
- Build the discovery payload with `BuildCommonProperties` and `BuildTopicProperty` from `Device`. What a device sends has no
  maximum length.
- Limits for an incoming command: 64 bytes for the topic and 16 for the payload. A longer one is dropped.
- The filter id is the `unique_id` and part of the topics. Changing either loses the entity's history in Home Assistant.

Finish with the native tests and the configurator's tests.
