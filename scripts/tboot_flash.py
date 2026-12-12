# PlatformIO post-script: adapt the Arduino default flash images to T-Boot.
#  * The Arduino bootloader is replaced by the T-Boot bootloader
#    (bootloader/prebuilt/tboot_bootloader.bin, see bootloader/build.sh): it
#    starts T-Boot on every hard reset (power on) and follows otadata on soft
#    resets, so a started firmware survives its own restarts.
#  * Arduino writes boot_app0.bin to 0xE000 - in T-Boot's table that address
#    lies inside "nvs" and boot_app0 would select ota_0 as boot slot.
#  * T-Boot needs a blank otadata at 0xF000 so the bootloader starts the
#    factory partition (the launcher).
#  * The first sector of "tbstate" is blanked, so that the freshly flashed
#    T-Boot in "factory" starts even if "tboot2" was active. Its second sector
#    (finished migrations) must not be touched.
import os

Import("env")

OTADATA_OFFSET = "0xf000"
TBOOT_BOOTLOADER = os.path.join(env.subst("$PROJECT_DIR"), "bootloader", "prebuilt", "tboot_bootloader.bin")
if not os.path.isfile(TBOOT_BOOTLOADER):
    raise SystemExit("T-Boot bootloader missing: run bootloader/build.sh (%s)" % TBOOT_BOOTLOADER)
OTADATA_SIZE = 0x2000
BOOT_STATE_OFFSET = "0x12000"
BOOT_STATE_SIZE = 0x1000

build_dir = env.subst("$BUILD_DIR")
os.makedirs(build_dir, exist_ok=True)
blank = os.path.join(build_dir, "otadata_blank.bin")
with open(blank, "wb") as f:
    f.write(b"\xff" * OTADATA_SIZE)
blank_state = os.path.join(build_dir, "bootstate_blank.bin")
with open(blank_state, "wb") as f:
    f.write(b"\xff" * BOOT_STATE_SIZE)

images = []
for offset, image in env.get("FLASH_EXTRA_IMAGES", []):
    if os.path.basename(str(image)) == "boot_app0.bin":
        images.append((OTADATA_OFFSET, blank))
    elif os.path.basename(str(image)) == "bootloader.bin":
        images.append((offset, TBOOT_BOOTLOADER))
    else:
        images.append((offset, image))
images.append((BOOT_STATE_OFFSET, blank_state))
env.Replace(FLASH_EXTRA_IMAGES=images)

# main.py already expanded the images into the esptool arguments: patch them too.
flags = list(env.get("UPLOADERFLAGS", []))
for i, item in enumerate(flags):
    if str(item).endswith("boot_app0.bin") and i > 0:
        flags[i - 1] = OTADATA_OFFSET
        flags[i] = blank
    elif str(item).endswith("bootloader.bin") and i > 0:
        flags[i] = TBOOT_BOOTLOADER
if BOOT_STATE_OFFSET not in flags:
    flags += [BOOT_STATE_OFFSET, blank_state]
env.Replace(UPLOADERFLAGS=flags)
