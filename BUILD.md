# Build and flash

This takes about 20 minutes the first time, most of it downloads. Tested on
macOS with arduino-cli 1.6.0 and the ESP32 core 3.3.12.

You need:

- the board: **Waveshare ESP32-S3-Touch-AMOLED-1.75** (the Standard or -G
  version; not -B, and not the different "1.75C" board);
- a microSD card (the creature sprites stream from it);
- a USB-C cable that carries data;
- Python 3 with Pillow (`pip3 install Pillow`), `curl`, and `arduino-cli`.

## 1. Toolchain and libraries

```bash
brew install arduino-cli
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@3.3.12
arduino-cli lib install "GFX Library for Arduino@1.7.0" "SensorLib@0.5.2" "XPowersLib@0.3.3"
```

Those are the versions this repo was last tested with. SensorLib 0.5.x ships a
second class named `SensorQMI8658`; the firmware renames its own copy to
`SensorQMI8658Legacy` so the two do not collide, and the test run fails if they
ever do again.

Clone into a folder named `TamaPoke` (arduino-cli wants the folder named after
`TamaPoke.ino`):

```bash
git clone https://github.com/brianlevu/tamapoke-plus.git TamaPoke
cd TamaPoke
```

## 2. The player character sprites

The firmware needs a file called `avatars.h`. It is **not in the repo**, on
purpose. Make it one of two ways:

**Option A, the default: original placeholder art.** No download.

```bash
python3 tools/gen_avatars_placeholder.py
```

**Option B: the original Gen 1 overworld sprites.** This fetches two images
from the [pret/pokered](https://github.com/pret/pokered) disassembly on your
own machine. They are Nintendo artwork and **not licensed for
redistribution**: keep them local. `avatars.h` is in `.gitignore`, so git
will not pick it up. Never publish a firmware binary built with them.

```bash
python3 tools/gen_avatars.py
```

Both write the same table (DENIS, DAMELI, BOM, LEIA, AIDAN), so a save made
with one loads with the other. Without either, the build stops at
`fatal error: 'avatars.h' file not found`.

## 3. The creature sprites

The creature art is [PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab)
fan art (CC BY-NC 4.0). This repo does not include it. Fetch and pack it
yourself:

```bash
python3 tools/pack_pmd.py        # every region; about 40 MB per region from SpriteCollab
python3 tools/make_thumbs.py     # Pokédex thumbnails -> tools/sdcard/mons/thumbs.bin
python3 tools/make_ello.py       # ELLO, ELLOW, ELLOMEGA, drawn in code (no download)
```

`python3 tools/pack_pmd.py kanto` packs just one region if you are in a hurry.
The output goes to `tools/sdcard/mons/`, which git ignores.

Put the sprites on the board's SD card over USB (the firmware formats the card
if it needs to):

```bash
python3 tools/send_sd.py
```

Or copy the files in `tools/sdcard/mons/` to a folder called `mons` at the
root of the card with a card reader. A board with no sprites still runs; it
draws each creature as its dex number.

## 4. Compile

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
arduino-cli compile --fqbn "$FQBN" --output-dir build .
```

| Setting | Value | Why |
|---|---|---|
| Board | ESP32S3 Dev Module | |
| Flash size | 16 MB | |
| PSRAM | OPI | Required: the 466 × 466 × 16-bit frame buffer (about 434 KB) lives in PSRAM |
| Partition scheme | `app3M_fat9M_16MB` | 3 MB app, 9 MB FAT |
| USB CDC on boot | Enabled | The serial console runs over the USB port |

## 5. Flash: four parts, never one merged image

The save (your pet) lives in NVS at `0x9000`-`0xDFFF`. A merged
single-file image writes over it and **wipes the save**. Always flash the four
parts at their own offsets, which leaves NVS alone.

**Back up first.** Open the serial console, type `EXPORT`, and keep the whole
block it prints. `IMPORT` puts it back.

```bash
PORT=$(ls /dev/cu.usbmodem* | head -1)
arduino-cli monitor -p "$PORT" --config baudrate=115200
```

**The easy way:** `tools/flash.sh` finds the port, compiles and uploads.
`arduino-cli upload` writes the four parts separately.

```bash
bash tools/flash.sh
```

**By hand, with esptool:**

```bash
PORT=$(ls /dev/cu.usbmodem* | head -1)
E="$(ls -d ~/Library/Arduino15/packages/esp32/tools/esptool_py/*/ | tail -1)"
"$E/esptool" --chip esp32s3 --port "$PORT" --baud 460800 write-flash \
  0x0     build/TamaPoke.ino.bootloader.bin \
  0x8000  build/TamaPoke.ino.partitions.bin \
  0xe000  build/boot_app0.bin \
  0x10000 build/TamaPoke.ino.bin
```

| Offset | File |
|---|---|
| `0x0` | bootloader |
| `0x8000` | partition table |
| `0xE000` | `boot_app0.bin` (from the ESP32 core) |
| `0x10000` | the app |

The compile also writes `build/TamaPoke.ino.merged.bin`. **Never flash that
file**: it is the single merged image that overwrites the save.

Opening the serial port can reset the board. That does not hurt the save, but
it ends whatever was on screen.

## 6. Run it on your computer

The emulator compiles the real firmware against stubbed hardware: click to
touch, drag to swipe, type console commands in the terminal. It needs SDL2
and the `avatars.h` from step 2. It reads sprites from `tools/sdcard/mons/`.

```bash
brew install sdl2                 # Debian: apt install libsdl2-dev
bash tools/emu/build.sh
tools/emu/tamapoke-emu --scale 2 --fast 60
```

Headless screenshots, as used for this README:

```bash
tools/emu/tamapoke-emu --shot home_day --out shot.ppm
sips -s format png shot.ppm --out shot.png        # or: convert shot.ppm shot.png
```

The emulator draws a square frame; the panel is a circle of radius 233. Pixels
outside the circle are dimmed in the PPM and do not exist on the glass.

## 7. Tests

```bash
bash tools/emu/tests/run.sh           # everything
bash tools/emu/tests/run.sh nav       # just the suites matching "nav"
```

The run compiles the real firmware with `arduino-cli` first (if it is
installed), then runs every suite against the emulator. **Do step 3 first.**
Without `tools/sdcard/mons/`, two suites skip, but five more fail
(`ello_test`, `flushpx_test`, `layout_test`, `scene_test`, `shots_test`),
because they measure the creature on screen.

## Serial console

115200 baud. Useful commands: `STATS`, `HEALTH`, `PARTY`, `BAG`, `EXPORT`,
`IMPORT`, `SND ON|OFF`, `VOL n`, `LANG`, `SLEEP`, `WAKE`, `AVATAR 0-4`,
`TOUCHLOG`. `MONEY n` **adds** n. `WIPE` erases the save; there is no undo
without an `EXPORT` block.
