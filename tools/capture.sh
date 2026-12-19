#!/bin/bash
# capture.sh <emu-binary> <outdir>   -- every --shot name, plus the battle hour variants
# v13f: now tracked in the repo (it lived in scratch). "progress" is gone: that card page
# merged into the profile in v13e, and the name fell through to the home screen. v13f_test
# checks every name below is one main_sdl.cpp really handles, so an unknown name cannot
# quietly capture "main" again.
set -u
EMU="$1"; OUT="$2"; mkdir -p "$OUT"
NAMES="avatars avpick battle battle2 battleanim battleanim_lunge battleanim_hit box btlbag btlhp40 btlhp15 btlmenu btlrunq btlmoves btlmsg btlswitch clock dexello dexellodetail dexline dexpick egg explore farewellq firstboot gallery gallery2 gymfight gympick gyms gymsh gymshard gymsj keyboard lan lanbattle landone lanlost lanpick lanready lanwait learn mart martconfirm medals medals2 menu movepick moves party partyfull pick player player2 playerme pmon profile region retireq speed starter starterj train wild win x_bag x_bath x_bath2 x_caress x_feeding x_feedmenu x_firstboot15 x_game x_main_later x_poops x_release x_release2 x_sack x_settime x_settle x_sleep x_speed sleep_beat sleep_bedtime morning greet_name greet_hungry greet_noname greet_best greet_best_still home_morning home_day home_sunset home_night home_charging"
TMP=$(mktemp -d)
run() { # name shotname extra-args...
  local n="$1" s="$2"; shift 2
  SDL_VIDEODRIVER=dummy "$EMU" --shot "$s" --out "$TMP/$n.ppm" --save "$TMP/$n.nvs" "$@" >"$TMP/$n.log" 2>&1 < /dev/null
  if [ -f "$TMP/$n.ppm" ]; then sips -s format png "$TMP/$n.ppm" --out "$OUT/$n.png" >/dev/null 2>&1; else echo "FAILED $n"; fi
}
for s in $NAMES; do run "$s" "$s" & 
  while [ "$(jobs -r | wc -l)" -ge 6 ]; do sleep 0.2; done
done
for s in btlmenu btlmoves btlbag btlswitch btlmsg wild battleanim battle2; do for h in 8 13 18 22; do
  run "${s}_h$h" "$s" --console "TIME $((1764979200 + h*3600))" &
  while [ "$(jobs -r | wc -l)" -ge 6 ]; do sleep 0.2; done
done; done
# v13d: the two photo frames, with their arguments written down beside them
# (ARGS.txt) so a later gate can re-run exactly what it read
run longname main --dex 12 --console 'TIME 1765040400;BATTLE 931 83' &
run photo_case main --dex 6 --console 'BATTLE 84 83' &
# v13m: the evolve flow needs a creature that CAN evolve: with no --dex the
# default one has no EVOLVE button, the shot refuses (exit 3, no PPM) and these
# three printed FAILED in every run since v13d. CHARMANDER at 20 is ready.
for s in evochoice evolving evolved; do
  run "$s" "$s" --dex 4 --lvl 20 --console "LVL 20" &
done
# v13d: the nav B mock's ring screens (nav_alt_* are not strcmp() names)
for s in nav_alt_home nav_alt_party nav_alt_wild nav_alt_dex nav_alt_shop nav_alt_gyms nav_alt_me nav_alt_sub nav_alt_hintbar; do
  run "$s" "$s" --dex 6 --lvl 30 &
done
wait
{
  echo "# name: --shot args (every other name: --shot <name>, no args; *_hN: + --console 'TIME 1764979200+N*3600')"
  echo "longname: --shot main --dex 12 --console 'TIME 1765040400;BATTLE 931 83'"
  echo "photo_case: --shot main --dex 6 --console 'BATTLE 84 83'"
  for s in evochoice evolving evolved; do echo "$s: --shot $s --dex 4 --lvl 20 --console 'LVL 20'"; done
  for s in nav_alt_home nav_alt_party nav_alt_wild nav_alt_dex nav_alt_shop nav_alt_gyms nav_alt_me nav_alt_sub nav_alt_hintbar; do echo "$s: --shot $s --dex 6 --lvl 30"; done
} > "$OUT/ARGS.txt"
rm -rf "$TMP"
