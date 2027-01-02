# From a free Doom-style art set to the game

`convert.py` takes weapons, creatures, shots and sounds out of a set that is already in
Doom's own shape (a DeuTex tree: `sprites/`, `sounds/`, `wadinfo.txt`) and writes them to
`art/SET/` in the game's own colours. The game's build never runs it: `tools/build_wad.py`
reads every `art/*/*.png` and `art/*/sounds/*.wav`.

```
git clone --depth 1 https://github.com/Blasphemer/blasphemer ../blasphemer
bash tools/fetch-freedoom.sh                                  # for build/freedoom1.wad
python3 tools/spriteset/convert.py blasphemer ../blasphemer build/freedoom1.wad
make
```
The same with `lastermaul` and a checkout of https://github.com/GeorgePieVG/lastermaul.
It needs Python with numpy and Pillow. Blasphemer was taken at commit
`5d858ad`, Lästermaul at `1012165`.

What a set gives, and how each piece is treated, is in a recipe, `SET.py`:
- `TAKE`: our sprite name, theirs, which of their frames in our order, and (brightness,
  colourfulness). Frames must run A, B, C... with none missing, or the engine stops at start.
- `LYING`: pictures of a weapon on the floor made from the one in the hand.
- `SOUNDS`, `OFFSETS` (where the set's own list is damaged), and `RAISE` (weapons in the
  hand that sit too low in our view, or too high).
- `SIZE` (finds too small to see from afar, drawn larger) and `TOPS` (only the upper rows of a
  picture, as its own sprite: a brazier's fire). A treatment can have a third part, a colour
  for the greys as (red, green, blue) shares: the relics are made that way.
- `FOOT` (in `blasphemer.py`) keeps only the lower rows of a picture: a bowl without its fire;
  `SUNK` (in `lastermaul.py`) only the upper ones: the serpent going under.
- `lastermaul.py` also uses `OTHER_SIDE` (show the orc's shield side from both sides), `FEET`
  (centre on what it stands on), `GROUND` (also in `blasphemer.py`: set down on the ground,
  whatever the set's list says), `RAGS` (cloth over bare skin), `GLOWING` (a floor picture
  with fire round it), and sounds given as (ours, theirs, longest, loudness), which come out
  at 8000 Hz.

## Adding from another set
1. Check the licence, and each piece's line in the set's `wadinfo.txt`: skip what is marked
   as a stand-in, and note the authors.
2. Copy `blasphemer.py` to `NEWSET.py`, list the pieces, run `convert.py NEWSET ...`. Views 1
   to 5 are enough; the engine mirrors the rest. See-through is read from the picture's own
   mark or from pure cyan.
3. `game/gh_things.def`: a `GH_SPRITE` for each name, `GH_STATE` lines for the animation, a
   `GH_MOBJ` for each creature, shot and find. Add at the end of each group. A new sound also
   needs a line at the end of `engine/sounds.h` and `engine/sounds.c`.
4. A creature: a row in `s_monsters` (`game/gh_rpg.c`). Give its attack frame `A_TroopAttack`:
   the row decides what the attack does, at both paces. Then its editor number in
   `game/gh_gen.h` and a weight in `s_who` (`game/gh_gen.c`).
5. A weapon: the end of `weapontype_t` (`engine/doomdef.h`), `weaponinfo` (`engine/d_items.c`),
   `s_weapons` and an attack function in `game/gh_rpg.c`, its pick-up in `GH_TouchItem`, the
   order in `GH_NextWeapon` (`game/gh_live.c`), what a shot costs in `GH_ShotCost`,
   what it does while idle in `GH_IdleFrame`, a key in `GH_FilterKey` (`game/gh_turn.c`), a
   fallback in `P_CheckAmmo` (`engine/p_pspr.c`), a line in `WEAPONS` (`web/shell.html`), and
   the test player's choice in `BWeapon` (`tests/bot.c.inc`). More weapons or ammo change the
   save: raise `SAVE_VERSION` and read the older one (`Before()` in `game/gh_save.c`).
6. Give the credits in `NOTICE.md`, put the licence in `art/SET/COPYING` and into the data
   file (`COPYBLAS` and `COPYLAST` in
   `tools/build_wad.py`).
7. Look at it in the game beside the old art (`build/native/drive`, `op=6,N` puts a creature
   straight ahead), run `make check` (group `arms`), and compare the test player's wins before
   and after (`build/native/play`).

Two traps: the engine takes a data file with a sprite named `IMPXA1` for Heretic's and
refuses it (`engine/w_main.c`), and saves store the numbers of types, states and sprites.
