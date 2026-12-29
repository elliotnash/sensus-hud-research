# Images

Tight crops of the real windshield HUD, photographed on-car (parked, engine on, factory nav
replaced by an injected guide). Each crop frames only the HUD projection and the hedge/curb/road
directly behind it — no houses, no plates, no people. **EXIF is stripped**, including the GPS tags
the phone wrote. The green glyph, the `0 mph` readout, the `100 ft NW 31st St` banner and the
speed-limit tag are all HUD content.

## The `routeDir` glyph table — [`../05-glyph-map.md`](../05-glyph-map.md)

One turn, parked, with `symbolType 1` under the baked `imageID 6`, stepping `routeDir` (guide
word 72, 22.5° CW per step):

| File | `routeDir` | Glyph |
|---|---|---|
| `glyph-straight.jpg` | 0 | straight |
| `glyph-slight-right.jpg` | 2 | slight right |
| `glyph-right.jpg` | 4 | right |
| `glyph-sharp-right.jpg` | 6 | sharp right |
| `glyph-sharp-left.jpg` | 10 | sharp left |
| `glyph-left.jpg` | 12 | left |
| `glyph-slight-left.jpg` | 14 | slight left |

These are the glyphs the showcase tile ([`../../tile/`](../../tile/)) cycles.

## The per-surface split — [`../04-per-surface-split.md`](../04-per-surface-split.md)

Same baked guide, same scene, the `ambRoadNum` lever (arrow trailer word 141):

| File | `ambRoadNum` | HUD |
|---|---|---|
| `hud-arrow-shown.jpg` | 0 | arrow drawn |
| `hud-arrow-blanked.jpg` | 2 | arrow blank, banner/speed unchanged |
