# Doom on AREOS

The slogan had to come true eventually.

- `engine/`: Doom itself, from [doomgeneric](https://github.com/ozkl/doomgeneric),
  with a few small changes marked `AREOS`.
- `music/`: the music player and sound chip emulator from
  [Chocolate Doom](https://github.com/chocolate-doom/chocolate-doom).
- `libc/`: the small part of the C library they need, on top of AREOS.
- `doom_areos.c`, `doom_sound.c`, `opl_areos.c`, `wad_areos.c`: the AREOS side.

The Doom engine and everything in this folder is under the GNU GPL version 2
(see LICENSE). It's a separate program, so the rest of AREOS keeps its own licence.

The levels, monsters and music are [Freedoom](https://freedoom.github.io/), made
by volunteers and free to share. `make` downloads it once.

Have the real Doom? Put `doom1.wad` (the free shareware one), `doom.wad` or
`doom2.wad` in `/Games/Doom` on your AREOS disk and it's used instead. Saved
games and settings go in the same folder.
