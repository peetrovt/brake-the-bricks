# Brake the Bricks: Ancient Temple theme

All art is made for a **1920×1080** screen. Every PNG has transparency except `background.png`.

## Layout used by the art

| Area | Pixels |
|---|---|
| HUD band (carved frieze) | y 0–104 |
| Side pillars (walls) | x 0–100 and x 1820–1920 |
| Play field | x 100–1820, y 108–1080 |
| Brick grid | 13 columns × 128 px, starting at x = 128, first row at y = 180, row height 48 |
| Paddle centre line | y ≈ 1010 |
| Torch sconces | (50, 560) and (1870, 560); also listed in `atlas.json → torch_flame.positions` |

## Folders

- **background/**: `background.png` (1920×1080), `torch_glow.png` (512, additive), plus two particles: `dust_mote.png` (floating dust) and `ember.png` (torch sparks).
- **bricks/**: 128×48. File names follow `{type}_{variant}[_crackN].png`.

  | Type | Hits | Files | Purpose |
  |---|---|---|---|
  | sandstone | 1 | a–d | basic brick |
  | limestone | 2 | a–d, plus `_crack1` | |
  | granite | 3 | a–d, plus `_crack1`, `_crack2` | |
  | jade | 1 | a–b | drops a power-up |
  | gold | 1 | a–b | bonus points |
  | obsidian | indestructible | a | bronze frame |
  | explosive | 1 | a | breaks its neighbours; added for this game, obsidian's frame around red-hot stone |
  | key | 1 | a | opens the obsidian; added for this game, turquoise in the gold brick's frame with a carved keyhole. Open obsidian is drawn as obsidian with `cracks/crack_overlay_2.png` |
  | healing | 3 | a–d | mends its cracks; added for this game, granite as rose quartz, cracked with both `cracks/` overlays |
  | moving | 2 | a–b | slides sideways; added for this game, limestone in lapis blue with carved arrows, cracked with `cracks/crack_overlay_1.png` |

- **cracks/**: generic crack overlays (stage 1 and 2), drawn over the brick types added for this game when they crack.
- **paddle/**: three paddle sizes: short 176, normal 256 and long 352 (all 48 px tall).
- **ball/**: `ball.png` (32 px), `ball_glow.png` (96, additive) and `trail_particle.png`.
- **powerups/**: 64×64 tablets: expand, shrink, multiball, slow, fireball, life, bonus (coin stack), laser (eye of beams) and sticky (ball held by goo on a paddle; added for this game, drawn on the pack's blank tablet).
- **ui/**: `panel.png` (400×80 score/lives plaque), `banner.png` (960×240 for level clear / game over) and `life_icon.png`.
- **anim/**: horizontal sprite strips. Frame size, frame count, fps, loop, anchor point and a usage note for each one are in **`atlas.json`**.

## Animations and when to play them

| Event | Animation |
|---|---|
| Brick hit but not destroyed | Draw `brick_hit_flash` over the brick (blend "lighter"/additive) and nudge the brick by `shake_offsets`. Swap the brick to its next `_crackN` sprite. Spawn `impact_dust` at the contact point. |
| Brick destroyed | Hide the brick and play `brick_shatter_{type}` with its anchor on the brick centre (the anchor is 160,112 inside the 320×256 frame). Add a 4–8 px screen shake. |
| Gold brick | Play its shatter, plus `sparkle_burst` (additive). |
| Indestructible brick hit | Play `brick_clang_obsidian` in place of the brick sprite, plus `impact_spark`. |
| Ball hits paddle | Play `paddle_glow_{size}` in place of the paddle sprite, plus `impact_spark`. |
| Ball hits wall | `impact_spark` |
| Fireball power-up | Play `ball_fire` (loop). The trail points up in the sprite, so rotate it by `atan2(vy, vx) - 90°` to make it trail behind the ball. |
| Ball lost | `ball_lost` at the bottom of the screen |
| Falling power-up | `powerup_{name}` (loop with shimmer) |
| Laser power-up active | Fire `laser_shot` (anchor 8,32) upward from the middle of the paddle. |
| Every frame | `ball_glow_pulse` under the ball (additive), trail particles, `torch_flame` on each sconce, and `torch_glow` with its alpha flickering between 0.8 and 1.0. |
| Level clear | `sparkle_burst` at random spots, with `banner.png` scaling in |

To get frame *i* from a strip: `source rect = (i * frame_w, 0, frame_w, frame_h)`. Draw it so the frame's `anchor` point lands on the world position.
