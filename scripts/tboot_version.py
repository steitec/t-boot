# PlatformIO pre-script: version from git tags (vMAJOR.MINOR.PATCH).
#   tagged commit      -> 0.1.0
#   later commits      -> 0.1.0-3-gabc1234
#   uncommitted change -> ...-dirty
# Writes tboot_version.h into the build directory; it is rewritten only when the version changes,
# so only the files that include it are recompiled.
import os
import subprocess

Import("env")

def describe():
    try:
        out = subprocess.run(["git", "describe", "--tags", "--dirty", "--match", "v[0-9]*"],
                             cwd=env.subst("$PROJECT_DIR"), capture_output=True, text=True, check=True).stdout
        return out.strip().lstrip("v")
    except Exception:
        return "0.0.0-dev"

version = describe()
gen_dir = os.path.join(env.subst("$BUILD_DIR"), "generated")
os.makedirs(gen_dir, exist_ok=True)
header = os.path.join(gen_dir, "tboot_version.h")
content = '#pragma once\n#define TBOOT_VERSION "%s"\n' % version
if not os.path.exists(header) or open(header).read() != content:
    with open(header, "w") as f:
        f.write(content)
env.Append(CPPPATH=[gen_dir])
print("T-Boot version: " + version)
