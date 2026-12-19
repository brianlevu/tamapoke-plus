#!/bin/bash
# Headless tests. They compile the REAL firmware sources against the emulator's
# hardware stubs, so they assert against Pet/Party/Combatant themselves rather
# than restating their rules -- a harness that re-implements a formula only
# proves the transcription.
#
#   bash tools/emu/tests/run.sh          # everything
#   bash tools/emu/tests/run.sh battle   # just the ones matching "battle"
#
# Two of these exist because nothing else can catch what they catch:
#   flush_test  -- a screen that never calls gfx->flush() leaves the panel
#                  frozen, and headless screenshots CANNOT see it: --shot reads
#                  gfx->buffer() straight out and never consults frameReady.
#                  The training submenu shipped frozen exactly this way.
#   i18n_test   -- STRINGS is positional; a short language row is zero-padded by
#                  the compiler with no diagnostic, silently shifting every
#                  string after the gap in that language only.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
EMU="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$EMU/../.." && pwd)"
FILTER="${1:-}"
SPRITE_DIR="$ROOT/tools/sdcard/mons"

command -v sdl2-config >/dev/null || { echo "SDL2 not found (brew install sdl2)" >&2; exit 1; }

# sketch.cpp + proto.h come from the normal build; this also proves the emulator
# still compiles before anything is tested against it
OUT="$(mktemp -d)"
OUT_FW="$OUT/firmware.log"
trap 'rm -rf "$OUT"' EXIT

bash "$EMU/build.sh" >/dev/null

# The emulator generates proto.h with every prototype at the top, so it will
# happily compile a sketch that arduino-cli rejects for using a function before
# it is declared. That shipped once. If arduino-cli is installed, the firmware
# build is the one that decides.
if command -v arduino-cli >/dev/null; then
  FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
  # arduino-cli refuses a sketch whose folder is not named after its .ino, and
  # a git worktree is usually called something else (TamaPoke-design2). Such a
  # checkout compiles from a copy named TamaPoke -- only the sketch's own
  # top-level files; tools/, web/ and docs/ are not part of the firmware.
  FW_SRC="$ROOT"
  if [ "$(basename "$ROOT")" != TamaPoke ]; then
    FW_SRC="$OUT/fwsrc/TamaPoke"
    mkdir -p "$FW_SRC"
    find "$ROOT" -maxdepth 1 -type f \( -name '*.ino' -o -name '*.cpp' -o -name '*.h' -o -name '*.c' \) \
      -exec cp {} "$FW_SRC/" \;
  fi
  if ! arduino-cli compile --fqbn "$FQBN" --output-dir "$OUT/fwbin" "$FW_SRC" >"$OUT_FW" 2>&1; then
    echo "=== THE FIRMWARE DOES NOT COMPILE (the emulator does; that is not the same thing)"
    # the compiler's own words: error lines if there are any, else the tail --
    # a sketch-folder or board-package problem has no line saying "error:"
    if grep -qi "error" "$OUT_FW"; then grep -i -A2 "error" "$OUT_FW" | head -20
    else tail -20 "$OUT_FW"; fi
    exit 1
  fi
  # ODR guard (v11e panicked on every boot, InstrFetchProhibited at PC 0x10000):
  # SensorLib ships two different classes named SensorQMI8658. The emulator uses
  # stubs and never links SensorLib, so only the real link can show this. If a
  # plain SensorQMI8658 symbol is in the ELF, the legacy class pedometer.cpp uses
  # is colliding with the library's new one; pedometer.cpp renames its own.
  NM="$(ls "$HOME"/Library/Arduino15/packages/esp32/tools/esp-x32/*/bin/xtensa-esp32s3-elf-nm 2>/dev/null | head -1)"
  ELF="$OUT/fwbin/$(basename "$FW_SRC").ino.elf"
  if [ -n "$NM" ] && [ -f "$ELF" ]; then
    echo "=== ODR guard (SensorQMI8658 must appear only as SensorQMI8658Legacy)"
    if "$NM" -C "$ELF" | grep -E "SensorQMI8658" | grep -v "SensorQMI8658Legacy" | grep -q .; then
      echo "=== SensorQMI8658 symbols from two classes are in the firmware (ODR clash):"
      "$NM" -C "$ELF" | grep -E "SensorQMI8658" | grep -v "SensorQMI8658Legacy" | head
      exit 1
    fi
  else
    echo "=== ODR guard: SKIPPED (no xtensa nm or no ELF)"
  fi
fi

# The browser half of the save backup. It is JavaScript, so it cannot run in the
# C++ harness below -- and it went untested for exactly that reason while the
# firmware side had two suites. Gated on node being present, the same way the
# arduino-cli check above is, so a machine without it still runs everything else.
if command -v node >/dev/null; then
  echo "=== check_savefile (web/savefile.js)"
  node "$ROOT/tools/check_savefile.mjs" || { echo "    ^ check_savefile FAILED"; exit 1; }
else
  echo "=== check_savefile: SKIPPED (node not installed)"
fi

# arrays, not a string: the sprite dir has to reach the compiler still quoted,
# and passing these through eval silently strips them
CORE=("$ROOT/gbsynth.cpp" "$ROOT/soundseq.cpp" "$ROOT/pet.cpp" "$ROOT/i18n.cpp" "$ROOT/party.cpp" "$ROOT/battle.cpp" "$ROOT/link.cpp" "$ROOT/save.cpp" "$ROOT/inventory.cpp" "$ROOT/wild.cpp" "$ROOT/usblink.cpp" "$EMU/nvsinfo_stub.cpp")
FLAGS=(-std=c++17 -O1 -w -I"$EMU" -I"$ROOT" -DSPRITE_DIR="\"$SPRITE_DIR\"")

# these drive setup()/loop()/render(), so they need the sketch itself
needs_sketch() { case "$1" in ello_test|layout_test|touch_test|flush_test|joy_test|anim_test|swipe_test|lan_test|console_test|hit_test|starter_test|release_test|focus_test|explore_test|power_test|avatar_test|nav_test|scene_test|kbd_test|cost_test|flushpx_test|usblink_test|dexgrid_test|martart_test|careicon_test|exploregap_test|dexcard_test|sheetpill_test|dialogstyle_test|menustyle_test|navalt_test|btlmenu_test|btlswitch_test|v13d_test|devpower_test|v13e_test|v13f_test|dexstate_test|v13h_test|v13g_test|v13j_test|boxadd_test|importboot_test|v13k_test|life_test|v13m_test|v13n_test|v13o_test|v13p_test|v13p2_test|v13p3_test|v13q_test|v13s_test|food_test) return 0;; *) return 1;; esac; }

# and these are standalone: gbsynth.cpp has no Arduino dependency at all, which
# is the point of it -- linking the game core in would only demand stubs for
# symbols the test never calls.
standalone() { case "$1" in synth_test|palette_test|audio_test) return 0;; *) return 1;; esac; }

# sprite_test drives PmdMon straight off the sprite directory, so it needs the
# host's SD stubs but none of the sketch
needs_host() { case "$1" in sprite_test) return 0;; *) return 1;; esac; }

# sdcard_test compiles the FIRMWARE's sdmon.cpp, not host_impl's copy of its
# loaders, against the SD_MMC stand-in in tests/fwsd/. That twin once hid a
# `> 999` limit the board had while every emulator test passed.
needs_fw_sd() { case "$1" in sdcard_test) return 0;; *) return 1;; esac; }

# sound_test drives the BUILT emulator (--tapaudit), forking a copy per gesture,
# so it links nothing of its own: it only needs to know where the binary is.
needs_emu() { case "$1" in sound_test|kit_test|shots_test) return 0;; *) return 1;; esac; }

pass=0; fail=0; skip=0
for src in "$HERE"/*_test.cpp; do
  name="$(basename "$src" .cpp)"
  [ -n "$FILTER" ] && [[ "$name" != *"$FILTER"* ]] && continue
  if { [ "$name" = sprite_test ] || [ "$name" = sdcard_test ]; } && [ ! -d "$SPRITE_DIR" ]; then
    echo "=== $name: SKIPPED (generate tools/sdcard/mons with tools/pack_pmd.py)"
    skip=$((skip+1))
    continue
  fi
  extra=()
  needs_sketch "$name" && extra=("$EMU/sketch.cpp" "$EMU/host_impl.cpp" "$EMU/font.cpp" "$EMU/clock.cpp")
  needs_host "$name" && extra=("$EMU/host_impl.cpp" "$EMU/font.cpp")
  srcs=("${CORE[@]}")
  standalone "$name" && srcs=("$ROOT/gbsynth.cpp" "$ROOT/soundseq.cpp")
  flags=("${FLAGS[@]}")
  needs_fw_sd "$name" && { flags=(-I"$HERE/fwsd" "${FLAGS[@]}"); extra=("$ROOT/sdmon.cpp"); }
  needs_emu "$name" && { srcs=(); extra=(); flags=(-std=c++17 -O1 -w -DEMU_BIN="\"$EMU/tamapoke-emu\""); }
  # every test starts from a clean NVS so one cannot leak state into the next
  rm -f "$OUT/tamapoke.nvs"
  if ! g++ "${flags[@]}" -o "$OUT/$name" "$src" "${srcs[@]}" "${extra[@]}" 2>"$OUT/$name.log"; then
    echo "=== $name: DID NOT COMPILE"; tail -5 "$OUT/$name.log"; fail=$((fail+1)); continue
  fi
  echo "=== $name"
  # pipefail matters: piping the test through grep would otherwise report
  # grep's exit status and every failure would be counted as a pass
  if (cd "$OUT" && set -o pipefail && "./$name" 2>&1 | grep -vE '^(TamaPoke fw|emu:|RTC )'); then
    pass=$((pass+1))
  else
    echo "    ^ $name FAILED"
    fail=$((fail+1))
  fi
done

echo
echo "suites passed: $pass, failed: $fail, skipped: $skip"
[ "$fail" -eq 0 ]
