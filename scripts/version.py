import subprocess

Import("env")


def describe_version():
    try:
        return subprocess.run(
            ["git", "describe", "--tags", "--always", "--dirty"],
            cwd=env.subst("$PROJECT_DIR"),
            capture_output=True,
            text=True,
            check=True,
        ).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


env.Append(SRC_BUILD_FLAGS=['-DFIRMWARE_VERSION=\\"%s\\"' % describe_version()])
