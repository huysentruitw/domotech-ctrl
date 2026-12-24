---
name: add-endpoint
description: Add or change an endpoint of the Domotech controller's HTTP API, in the firmware, configurator, mock controller, docs and Yaak requests. Use for changes to src/WebServer.cpp routes or to requests and responses the configurator depends on.
---

# Adding or changing an HTTP endpoint

1. **Handler** in `src/WebServer.cpp`
   - Wrap it in `RequirePassword<...>` when registering it. Only `GET /` works without a password.
   - Raise `config.max_uri_handlers` for a new one: it is exactly the number of handlers.
   - Set `Connection: close`. Answer in plain text, or INI for structured data.
   - Give errors a fitting status and a message that a user can act on: the configurator shows it.
   - Use `POST` for anything that changes something, with ids in the query and content in the body.
2. **Logic** in `lib/`, usually a `Manager` method that takes the lock and returns a status, so that it can be tested. The
   handler itself is not compiled by the tests.
   - Validate everything before changing anything, and leave the old state in place when storing fails.
   - Do not send the response while holding the lock. For long answers, copy first and send in chunks, like
     `Manager::DescribeModules`.
3. **Mock controller** in `configurator/mock/controller.mjs`, with the same statuses and messages
4. **Configurator**: `configurator/src/api/device.ts`, parsing in `model.ts`, and tests
5. **Docs**: the endpoint table in `configurator/README.md`
6. **Yaak**: a request in `yaak/`. Copy an existing file, and give it a new `id` that matches its file name.

The configurator and firmware are updated separately. When you change an existing response, check that the current
configurator still reads it, and that the new configurator still works with older firmware. If not, tell the user.

Finish with the native tests, `pio run -e esp32s3`, and the configurator's tests and type check.
