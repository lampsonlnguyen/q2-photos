# Gallery renderer reference

Grid: upstream DiamondBond/q2-pod at 3acc33ab646b7c548e9ac0e70a937ccc55f70756, patch/photos.c (to_grid, to_tiles, photos_paint), patch/offsets.inc (PH_COLS, PH_TILE_W/H, PH_THUMB_W/H). Four columns, 93x80 tiles, 85x72 previews, 1px starting x. Match row-based scroll-to-selection and return from viewer. Preserve existing RGB thumbnail cache and retain overlapping rows. Do not access the firmware's private AWTK widget functions from the card executable.

Cover Flow: independent integer perspective shelf inspired by patch/coverflow_render.c. Seven positions, bounded existing preview buffers, tap sides or swipe, centre to open. Hold Centre in gallery switches modes, persisted in settings with compatibility for prior favorites/history files. Not the firmware's animated 3D renderer.

Appearance: C port of Q2 Toolbox theme.go, ui.go, and text.go at bc9fa571a315cf42ff2a422abd2ed639e58ac1c1. Uses same pinned bitmap faces, compressed to 4-bit alpha; includes original font notices. Extended Latin/Vietnamese fallback uses existing DejaVu subset. No Go device code, no private AWTK API calls. Physical comparison still required. The Classic bar is 26px, others 30px.

Wheel input follows Toolbox's firmware-derived 28 raw units per tick at 50%, 10–200% sensitivity and 140ms idle/reversal reset. Regression tests cover all four look families, old state compatibility, mode switches, touch, and reuse of overlapping grid rows.

Cover Flow transitions use Q8 eased movement at a maximum of about 30 redraws per second while moving, a 60-degree column-wise perspective projection, theme-aware mirrored fade and shared projected hit testing. The animation snaps for long wheel jumps or wraparound to keep cache bounds and input responsive. Idle shelves do not animate. Full-size Toolbox raw wallpapers without dimension suffixes are recognized only by exact 375×320 byte length; explicit metadata wins.

The host CI render-check uses the production C renderer with a rotated framebuffer and deterministic synthetic thumbnail fixtures. It uploads 32 PNG screenshots of menus, grids and resting/moving Cover Flow in light/dark across all four themes; these are emulated framebuffer captures, not physical-device photographs.
