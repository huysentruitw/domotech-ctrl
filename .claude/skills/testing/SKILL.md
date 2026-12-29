---
name: testing
description: Run and write tests for the Domotech firmware (PlatformIO, Unity) and the configurator (vitest), including trying the configurator against the mock controller. Use when running tests, adding tests, or investigating a failing test or CI job.
---

# Testing

## Which tests to run

| Changed | Run |
|---|---|
| `lib/`, `test/` | `pio test -e native` |
| `src/`, or code inside `#ifndef NATIVE_BUILD` | also `pio run -e esp32s3`, the only thing that compiles it |
| Filter pins or settings, module types, HTTP API | both the native tests and the configurator's |
| `configurator/` | `npm test` and `npm run typecheck`, from `configurator/` |

One test folder: `pio test -e native -f Filtering/test_LightFilter`. Use this while working, and run everything at the end.

- If `pio` is not on the PATH, it is in `~/.platformio/penv/Scripts` (Windows) or `~/.platformio/penv/bin`. The native tests
  need a host `g++`.
- `npm run typecheck` leaves an untracked `tsconfig.tsbuildinfo` behind: do not commit it.
- CI runs all of these, but does not build the Tauri desktop app. It runs the native tests once, as `native-sanitizers`: the
  same tests under address and undefined behavior sanitizers, on Linux and macOS only.
- When the CI job `test-firmware` fails and the native tests pass on your computer, look for memory errors: the reports are
  in the step "Show sanitizer reports".

## Writing a firmware test

One folder per class: `test/<Library>/test_<Class>/test_<Class>.cpp`. Each is a program of its own.

```cpp
#include <unity.h>

#include <Filters/LightFilter.h>

void setUp(void)
{
}

void tearDown(void)
{
}

void LightFilter_ToggleInput_SwitchesOn()
{
    // Arrange
    LightFilter filter;

    // Act
    filter.GetToggleInputPin().lock()->SetState(DigitalValue(true));

    // Assert
    TEST_ASSERT_TRUE(filter.GetControlOutputPin().lock()->GetStateAs<DigitalValue>());
}

int main()
{
    UNITY_BEGIN();

    RUN_TEST(LightFilter_ToggleInput_SwitchesOn);

    return UNITY_END();
}
```

- Name tests `Class_Scenario_ExpectedResult`.
- **Add every test to `RUN_TEST` in `main`**, or it silently does not run. Check that the number of test cases went up.
- Time does not pass by itself: call `filter.Every100Ms()` ten times for a second, or `module.Tick(tick)` for a bus poll.
- Use the mocks in `test/Mocks` (`#include "../../Mocks/MockBus.h"`). `MockBus` answers from `QueueResponse` and fails when
  its queue is empty; `MockStorage` keeps files in memory and has `FailWrites`.
- For a bug, first write a test that fails because of it.
- Locks do nothing in native builds, so a passing test says nothing about locking.

## Trying the configurator

From `configurator/`, run `npm run mock` and `npm run dev`, each in the background, and open
http://127.0.0.1:5173/?host=127.0.0.1:8099. Always pass that `host`: without it, the configurator talks to a real
controller. Stop both when done.
