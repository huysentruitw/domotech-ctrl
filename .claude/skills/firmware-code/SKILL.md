---
name: firmware-code
description: C++ conventions and pitfalls of the Domotech firmware. Use when writing, changing or reviewing C++ in src/, lib/ or test/.
---

# Writing firmware code

Read "How it works" in [AGENTS.md](../../../AGENTS.md) first when you touch pins, locking or stored files.

## Style

- Report failures with return values (`bool`, `std::optional`, a status enum or a result struct), not exceptions. Mark
  functions `noexcept`.
- `PascalCase` for types, functions and constants, `m_camelCase` for members, `I` prefix for interfaces, `Try...` for
  functions that can fail to give a result. Braces on their own line, 4 spaces, no braces around a single statement.
- Prefer `final` classes, `const` members and designated initializers (`{ .Success = false }`).
- Put file-local helpers and constants in an anonymous namespace.
- Comments explain why, not what, in short plain English sentences.

## Design

Aim for high cohesion and low coupling. Before you finish, check every new constructor parameter, include and public method:

- Does this class use it itself? If it only passes it on, move the dependency.
- Does it belong to the job of this class? Keep what is specific to one type out of general classes, and a method with only
  one caller probably belongs in that caller.
- `Manager` connects the parts: it looks things up and decides when to save. Give a helper the object it works on, not the
  collection to find it in.

Use one term per concept everywhere, and start with the simplest version that works.

## Pitfalls

- Use `std::string` to own or build text. It is fine on this board: `malloc()` uses the 8 MB of PSRAM. Do not build text on
  every poll of the bus.
- Take text as `std::string_view`. It has no terminating zero: print it with `%.*s` and an `(int)` length.
- Take a `FunctionRef` for a callback that is only used during the call. It does not own the lambda, so never store it:
  use `std::function` for that.
- Task stacks are 6 to 8 KB and in the scarce internal RAM. Keep large buffers off the stack, and do not read a file
  from within the callback of another read.
- Use `snprintf` for formatting numbers in a small buffer. Check the length it returns when the text may not fit.
- `Pin::SetState` calls observers synchronously, so your own `OnPinStateChanged` can run before `SetState` returns. Update
  members first, then set pins.
- React to a button on the rising edge only: check that the new state is `DigitalValue(true)`.
- Write to flash sparingly. A filter saves its state only after it has been stable for a while (`SaveDelayIn100Ms`).

## Code that needs the hardware

Everything in `lib/` is also compiled for the native tests. Guard ESP-IDF and FreeRTOS code with `#ifndef NATIVE_BUILD`,
and put hardware behind an interface that tests can mock. A new library needs a `library.json` and its include path in
`[env:native]` in `platformio.ini`.

## Before you finish

1. Add or update tests, and run them (see the `testing` skill).
2. Run `pio run -e esp32s3` when you changed `src/` or code inside `#ifndef NATIVE_BUILD`: the tests do not compile it.
3. If you touched shared state, name the task each access runs on and the lock that guards it. The tests cannot check this.
4. If you touched anything that is stored, check that files written by older firmware still load.
