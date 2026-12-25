# The title picture, the lettering and the icon

Draws what the title screen and the menus are made of. The game's build never runs this:
it only reads the results.

```
bash tools/fetch-freedoom.sh                          # for build/freedoom1.wad
python3 tools/title/title.py build/freedoom1.wad      # numpy and Pillow; two seconds
make
```

- **The picture** (`art/title/GHTITLE`): you on the first moon, the next one ahead with its
  vaults in rows and one of them lit, five more behind it, and tracks that go on from where
  you stand. All drawn here; only the grain of rock and ground is Freedoom's. It is 200 rows
  tall; a 170-row screen leaves out the top 14 and the bottom 16.
- **The letters** (`GHBIGA` to `Z`, `GHCAPA` to `Z`): capitals drawn with a broad pen and
  finished with small wedges, like an old inscription. Our own; no font is used. The big O is
  a ring lit from behind, like a moon.
- **The icon** (`web/icon.png`, 64x64): `tools/finish_web.py` makes the sizes phones ask for.

`game/gh_title.c` draws the picture and the letters, so a new name needs no new art: change
`game/gh_name.h`. The story keeps a secret (it is never spelled out in the game), so nothing
here, and no line in a menu, may give away who lights the beacons.
