# Levels

Each `.json` file here is one level. The game plays them in file name order, so the number at the start of a name
sets its place. To add a level, copy a file, give it a new number and edit it.

```json
{
  "name": "Rhombus",
  "ballSpeed": 720,
  "bricks": [
    "L",
    "S$$S",
    "SSSLSSS",
    "JSSSSSSSSJ",
    "LS$SSLSLSS$SL"
  ]
}
```

- `name`: for you; the game does not show it yet.
- `ballSpeed`: pixels per second, from 200 to 2000. The first level is 600 and the last 950.
- `bricks`: 1 to 10 rows, top to bottom, with one character per brick:

  | Cell | Brick |
  |---|---|
  | `S` | sandstone, 1 hit |
  | `L` | limestone, 2 hits |
  | `G` | granite, 3 hits |
  | `J` | jade, 1 hit, always drops a power-up |
  | `$` | gold, 1 hit, 50 extra points |
  | `#` | obsidian, never breaks and is not needed to finish the level |
  | `X` | explosive, 1 hit, breaks the bricks around it (not obsidian); a blast sets off other explosive bricks |
  | `K` | key, 1 hit; when the last one is broken, the level's obsidian breaks in one hit (it is still not needed to finish) |
  | `H` | healing, 3 hits, mends a crack every 3 seconds it is not hit |
  | `<` `>` | moving, 2 hits, slides left or right to start with and turns back at a wall or another brick; leave `.` cells for it to move in |
  | `.` | no brick |

  A row holds up to 13 bricks, the width of the field. Each row is centred, so rows whose lengths differ by an odd
  number are offset by half a brick (that is how the rhombus gets its slanted sides). Write a full 13-cell row with
  `.` where there is no brick to place bricks exactly; `""` leaves the row empty. A level needs at least one brick
  that breaks.

If a level file has a mistake, the game does not start and says which file is wrong and where.
