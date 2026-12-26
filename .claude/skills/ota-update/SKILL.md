---
name: ota-update
description: Build the Domotech firmware and update a real controller over the network, then check that the new firmware was kept.
argument-hint: "[controller address]"
disable-model-invocation: true
---

# Updating a controller over the network

This restarts a controller that runs a real house: its buttons do not work for a few seconds. Update only the controller the
user named, in `$ARGUMENTS` or in `DOMOTECH_HOST`. If neither is set, ask; do not take an address from the docs or the code.

## 1. Check what will be installed

Always build and upload from `main`, in the repository folder on disk. Do not use another branch, a worktree, a copy of the
repository or a separate build environment or folder: they install something else than `main`, or compile everything again.

- Run `git status`. If there are uncommitted changes, stop and ask the user what to do with them: do not install, stash or
  discard them yourself.
- `git switch main` and `git pull --ff-only`. Stop if `main` has commits that are not on `origin/main`.
- `git describe --tags --always --dirty` becomes the version. It must not end in `-dirty`.
- Run `pio test -e native` and `pio run -e esp32s3`. Stop if either fails. Skip what already passed on this same commit.
- If pins, settings or stored files changed since the running version, say what that does to the stored configuration. Advise
  saving a backup in the configurator's device panel first: going back to the previous firmware does not undo changes to the
  stored files.

## 2. Note what is running now

`GET http://<address>/` needs no password. Write down `Version` and `Partition`, and check `MQTT`.

## 3. Confirm

Tell the user the address, the running version and the new version, and wait for a clear yes.

## 4. Upload

The upload reads `DOMOTECH_HOST` and `DOMOTECH_API_PASSWORD` from the environment. Check only **whether** the password is set;
never print it, ask for it in the chat, write it to a file or run the upload with `-v`.

- If both are set, and `DOMOTECH_HOST` is the confirmed address, run `pio run -e esp32s3 -t ota`. It uploads the build of
  step 1, so it takes seconds. If it starts to compile everything again, find out why.
- Otherwise, let the user do it: either in a terminal of their own, after setting both variables, or with
  `.pio/build/esp32s3/firmware.bin` in the configurator's device panel.

```powershell
$env:DOMOTECH_HOST = "<address>"
$env:DOMOTECH_API_PASSWORD = "<password>"
pio run -e esp32s3 -t ota
```

## 5. Check that it was kept

The new firmware is kept only once it has joined Wi-Fi and started its web server within 60 seconds. Poll `GET /` every few
seconds, for up to 2 minutes, then compare it with step 2:

| Partition | Meaning |
|---|---|
| The other one (`app0` / `app1`) | The update worked. Check that `Version` is the new one. |
| The same one | The new firmware did not start properly and the controller went back. Report this as a failure. |

Then ask the user to check that a wall button works and that Home Assistant shows the entities. `GET /diagnostics` needs the
password: it lists the modules that do not answer and the reason for the last restart, and the configurator's device panel
shows it too.

## When it fails

| Answer | Cause |
|---|---|
| `401` | Wrong or missing password |
| `400` Not an ESP32 app image | Another file than `firmware.bin` was sent |
| `400` Invalid firmware image | Corrupt, or built for another chip |
| `413` | Larger than the app partition of 4 MB |
| `500` No partition to update | This board was never flashed with the OTA partition table: it needs one flash over USB |
| No answer after 2 minutes | Check the power and Wi-Fi first, then the serial output over USB with `pio run -e esp32s3 -t monitor` |

Do not upload again before you know why it failed. Never use `POST /reset` to recover: it clears the Wi-Fi, MQTT and API
credentials.
