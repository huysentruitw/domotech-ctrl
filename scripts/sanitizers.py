Import("env")

# Sanitizer flags have to reach both the compiler and the linker; build_flags only reach the compiler.
# AddressSanitizer needs a Linux or macOS host toolchain (MinGW's gcc ships without it).
SANITIZER_FLAGS = [
    "-fsanitize=address,undefined",
    "-fno-sanitize-recover=all",  # Make UndefinedBehaviorSanitizer findings fail the test run
    "-fno-omit-frame-pointer",
    "-g",
]

env.Append(CCFLAGS=SANITIZER_FLAGS, LINKFLAGS=SANITIZER_FLAGS)
