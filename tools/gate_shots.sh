#!/bin/bash
# The named frames the visual gate reads, one PNG each, from the built emulator.
#
#   bash tools/emu/build.sh && bash tools/gate_shots.sh <outdir>
#
# The battle and Mart surfaces are named here as plain btlmenu / mart / wild
# alongside any per-hour variants a gate run adds (btlmenu_h8, wild_h13, ...);
# a gate that only held the variants once lost the named frames from its
# baseline. "ceremony" is the farewell render path (pet.ceremony != 0).
set -e
cd "$(dirname "$0")/.."
OUT="${1:?usage: gate_shots.sh <outdir>}"
EMU=tools/emu/tamapoke-emu
GATE_SHOTS="main btlmenu btlmoves btlswitch btlbag btlmsg wild mart martconfirm ceremony"
mkdir -p "$OUT"
for s in $GATE_SHOTS; do
  save="$(mktemp -t gateshot)"
  SDL_VIDEODRIVER=dummy "$EMU" --save "$save" --wipe --shot "$s" --dex 6 --lvl 30 --bat 22 \
    --out "$OUT/$s.ppm" >/dev/null 2>&1 || { echo "$s: FAILED" >&2; rm -f "$save"; exit 1; }
  rm -f "$save"
  sips -s format png "$OUT/$s.ppm" --out "$OUT/$s.png" >/dev/null
  rm -f "$OUT/$s.ppm"
  printf '  %-12s %s\n' "$s" "$(shasum -a 256 "$OUT/$s.png" | cut -c1-16)"
done
