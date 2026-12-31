# Credits and licenses

Ochre Wake (code name Gridhollow) is free software under the GNU General Public License, version 2
(see `LICENSE`).

## Engine
- `engine/` is a copy of the portable core of **doomgeneric** by ozkl
  (https://github.com/ozkl/doomgeneric), upstream commit recorded in
  `engine/UPSTREAM_COMMIT`. doomgeneric is based on Chocolate Doom and the
  original Doom source code released by id Software under the GPL.
  Individual file headers keep their original copyright notices.
- `platform/web/gh_web.c` is new code derived from doomgeneric's Emscripten port.

- The twin sticks in `web/shell.html` follow the layout and response curves of
  **wasmdoom** by theMagicalKarp (https://github.com/theMagicalKarp/wasmdoom, commit
  `dd321b5`), GPL-2.0. The code is our own.

## Game data
- `gridhollow.wad` holds graphics and sounds from **Freedoom: Phase 1** 0.13.0
  (https://freedoom.github.io/), BSD-3-Clause. Freedoom is downloaded at build
  time by `tools/fetch-freedoom.sh`, checked against a pinned SHA-256, and
  `tools/build_wad.py` copies out the parts the game uses together with
  Freedoom's license text (lump `COPYING`). Neither is stored in this repository.
- `art/spacekit/` holds sprites made from the **Ultimate Space Kit** by **Quaternius**
  (https://quaternius.com/packs/ultimatespacekit.html), public domain (CC0). The model
  files were taken from https://github.com/trebeljahr/quaternius-showcase (commit
  `e47a86c`), which lists the kit as CC0-1.0, and checked against the author's own
  pictures. `tools/spacekit/` turns them into sprites, using Freedoom textures for
  their grain. The models are not stored in this repository.
- `art/blasphemer/` holds weapons, creatures, shots and sounds from **Blasphemer**
  (https://github.com/Blasphemer/blasphemer, commit `5d858ad`), BSD-3-Clause, copyright
  the contributors to the Blasphemer project. Its license and list of contributors are in
  `art/blasphemer/COPYING` and in the game data (lump `COPYBLAS`). `tools/spriteset/`
  brought them to the game's colours; the staff and wand lying on the floor were made from
  the pictures of them in the hand. By author, from Blasphemer's `wadinfo.txt`:
  - BigProjectAlone: bladed staff, antlered fiend, burning skull, serpent's ember
  - BethOfDeath aka bpeterson: fire wand and its fire. Neoworm: crossbow and its bolts,
    with bursts by Leilei. Eriance: crystal scepter. 40oz: its crystal.
    Stilgar: crossbow, bolts and crystal on the floor
  - Leileilol: horned demon, and Nightfang: serpent (both first made for Freedoom).
    Rei: winged imp, and the first moon's keeper (recoloured to stone). Protox: its spark
  - Oplexitie: the hanging idol. Scuba Steve: the hulk (some pictures first made for Freedoom)
  - Stilgar: the relics furnace mask, winter star, red chalice, grave bag, coal shield, hoar
    plate and book of grudges (the last partly recoloured by BethOfDeath)
  - Warfare and Stilgar: brazier in the cave. SuperSomariDX: cinder lamp
  - Sounds: Jute Gyte (crossbow, horned demon, serpent's ember, the idol), Artisticdude (fiend),
    SuperSomariDX (staff, scepter, imp, serpent)
- `art/landing/` holds the ship of the landing scene. It is our own: the lander from
  the level, drawn by `tools/landing/` with the Freedoom textures the level gives it.
  Its sound is made from noise by `tools/build_wad.py`.
- `art/title/` and `web/icon.png` hold the title picture, the lettering and the icon. They are
  our own, drawn by `tools/title/`; the grain of rock and ground is Freedoom's.
- `art/lastermaul/` holds weapons, creatures, shots and sounds from **Lästermaul**
  (https://github.com/GeorgePieVG/lastermaul, commit `1012165`), BSD-3-Clause, copyright
  the contributors to the Lästermaul project. Its license is in `art/lastermaul/COPYING` and
  in the game data (lump `COPYLAST`). `tools/spriteset/` brought them to the game's colours,
  gave the witch her rags, and made the skull staff and the burning blade lying on the floor
  from the other pictures of them. By author, from Lästermaul's `buildcfg.txt`:
  - Amuscaria: jagged blade, burning blade, black skull staff, bone and eye staff and its
    shot, wraith, the comets of fire (all first made for Demon Eclipse)
  - Burgish: orc, its spear and spark; ratman and the cleaver
  - HorrorMovieRei: witch (first made for Blasphemer), the skull staff's orb (Freedoom)
  - raymoohawk: the great serpent (Freedoom). Craneo and KatherineCode: the stalker
  - NMN: black candle; raymoohawk and Desfar: glass skull (relics, the skull recoloured)
  - ETTiNGRiNDER: still eye and horned skull (relics, recoloured). Warfare: dripstone (Blasphemer)
  - Sounds: AntonR (ratman, orc's death, blade's hit, burning blade, the orb's burst), Burgish
    (orc), the LibreQuake project (wraith, witch, blade's swing), Freedoom (the orb),
    Blasphemer (eye staff); the cave's slab, the relics' sounds and the shattering ice: AntonR, and PUZSLV (Blasphemer).
    The keeper's club: AntonR; its voice: Freedoom; the hunter: the LibreQuake project. The hulk
    and the great serpent: Elon Satoshi and Freedoom; the stalker: AntonR, and Blasphemer
- `art/camp/` holds what lies about at the camps, our own, drawn by `tools/camp/`.
- `art/prints/` holds the boot prints, our own, drawn by `tools/prints/`.
- Levels, rules, screens and the 5x7 font are Ochre Wake's own.
- Ochre Wake does not use or distribute any of id Software's commercial game
  data, and is not affiliated with or endorsed by id Software or ZeniMax.
