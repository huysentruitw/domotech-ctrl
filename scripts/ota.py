import os
import subprocess

Import("env")


# Reads the address and password only when it uploads. Do not refer to them in platformio.ini, not even in another
# environment: PlatformIO deletes every build in .pio/build when a value in there changes.
def upload_over_network(target, source, env):
    host = os.environ.get("DOMOTECH_HOST")
    if not host:
        print("Set DOMOTECH_HOST to the address of the controller")
        return 1

    headers = ["Content-Type: application/octet-stream"]
    password = os.environ.get("DOMOTECH_API_PASSWORD")
    if password:
        headers.append("Authorization: Bearer " + password)

    print("Uploading %s to %s" % (source[0], host), flush=True)
    try:
        # The headers go through stdin, so the password does not show in the list of processes
        result = subprocess.run(
            [
                "curl", "--fail-with-body", "-sS", "--connect-timeout", "10",
                "-X", "POST", "-H", "@-", "--data-binary", "@" + source[0].get_abspath(),
                "http://%s/firmware" % host,
            ],
            input="\n".join(headers).encode(),
        )
    except OSError as error:
        print("Could not run curl: %s" % error)
        return 1

    print(flush=True)
    return result.returncode


env.AddCustomTarget(
    name="ota",
    dependencies="$BUILD_DIR/${PROGNAME}.bin",
    actions=env.Action(upload_over_network, None),
    title="Upload over the network",
    description="Build the firmware and send it to the controller at DOMOTECH_HOST",
)
