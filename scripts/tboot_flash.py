# PlatformIO post-script: adapt the Arduino default flash images to the T-Boot
# partition table.
#  * Arduino writes boot_app0.bin to 0xE000 - in T-Boot's table that address
#    lies inside "nvs" and boot_app0 would select ota_0 as boot slot.
#  * T-Boot needs a blank otadata at 0xF000 so the bootloader starts the
#    factory partition (the launcher).
import os

Import("env")

OTADATA_OFFSET = "0xf000"
OTADATA_SIZE = 0x2000

build_dir = env.subst("$BUILD_DIR")
os.makedirs(build_dir, exist_ok=True)
blank = os.path.join(build_dir, "otadata_blank.bin")
with open(blank, "wb") as f:
    f.write(b"\xff" * OTADATA_SIZE)

images = []
for offset, image in env.get("FLASH_EXTRA_IMAGES", []):
    if os.path.basename(str(image)) == "boot_app0.bin":
        images.append((OTADATA_OFFSET, blank))
    else:
        images.append((offset, image))
env.Replace(FLASH_EXTRA_IMAGES=images)

# main.py already expanded the images into the esptool arguments: patch them too.
flags = list(env.get("UPLOADERFLAGS", []))
for i, item in enumerate(flags):
    if str(item).endswith("boot_app0.bin") and i > 0:
        flags[i - 1] = OTADATA_OFFSET
        flags[i] = blank
env.Replace(UPLOADERFLAGS=flags)
