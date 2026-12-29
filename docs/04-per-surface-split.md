# 04 — The per-surface split (the headline finding)

One injected `TbTArea` message (`funcID 0x000E0004`) reaches **both** the HUD and the DIM.
The project's central result is that the message is **split across the two surfaces by
field**, so each surface can be controlled independently from a single frame. This is what
makes a clean distance-gated HUD possible.

## The map

| Element | Fed by | Blank it with |
|---|---|---|
| **HUD** turn arrow (pictograph) | the keyed glyph items + `ambRoadNum` | `ambRoadNum = 2` |
| **HUD** text banner | **`itemID 8`** — the combined `"<dist> <road>"` string (`name[7]`) | leave id8's name empty (`value[7]=0`) |
| **DIM** "Next:" banner text | **`itemID 1/2/3`** — Next: / distance / road, separately | — keep these |
| **DIM** turn arrow | the guide's `ManeuverIcon` direction | — independent of `ambRoadNum` |

The two independent levers are the arrow trailer word **`ambRoadNum`** (word 141) and the
presence of the combined text item **`itemID 8`**. Everything else (the DIM arrow, the DIM
"Next:" text) is driven by other fields and stays put.

## How `ambRoadNum` was proven (v0.12 photos)

`ambRoadNum` selects which turn sub-image the HUD pictograph resolves to. On an AA-surface turn
only sub-image 0 exists; `ambRoadNum = 2` points at the (empty) exit sub-image, so the HUD
pictograph goes blank — while the DIM banner arrow, drawn from the guide's `ManeuverIcon`
direction, is unaffected.

From `images/` (same baked guide, two variants):

| variant | `ambRoadNum` | HUD | DIM |
|---|---|---|---|
| `var0` | `0` | arrow + text | arrow + text |
| `var8` | `2` | **text, no arrow** | arrow + text |

The HUD of each (same guide, same scene, parked):

| `ambRoadNum = 0` (arrow drawn) | `ambRoadNum = 2` (arrow blank) |
|---|---|
| ![HUD arrow shown](images/hud-arrow-shown.jpg) | ![HUD arrow blanked](images/hud-arrow-blanked.jpg) |

The banner, speed and speed-limit tag are identical; only the center pictograph drops out.

`var0`'s HUD even showed a **straight** arrow while the DIM showed the real **right** turn —
different glyphs per surface from one frame, confirming the HUD pictograph is the keyed glyph
and the DIM arrow is the `ManeuverIcon`. This lever shipped in AA+ as `HUD_AMB_HIDE = 2`.

## How the text split was proven (v0.14 tile, user-confirmed)

The far frame from the `ambRoadNum` work still showed the distance **text** on the HUD. The
user's requirement was a **fully clear** HUD when far (DIM keeps the turn). That is only
possible if HUD text and DIM text come from **different** itemIDs. v0.14 held the guide constant
and rebuilt the arrow with different text-item subsets, photographing both screens
(`images/`).

The user's direct read of the HUD:

- **`var1`** (`ambRoadNum=2`, **all** text incl. id8): HUD = nav layout, **text at top**, no
  center glyph, lane bar.
- **`var2`** (`ambRoadNum=2`, id8 **dropped**): HUD = nav layout, **no text**, no center glyph,
  lane bar.
- **`var2` DIM**: full `"Next: 100 ft NW 31st St"` + right-turn arrow — unchanged.

The **only** change `var1`→`var2` is dropping the combined item, and the **only** HUD change is
the text vanishing. Therefore:

- **HUD text banner = `itemID 8`** (the combined string).
- **DIM "Next:" banner = `itemID 1/2/3`** (confirmed: `var2`, which drops id8 but keeps
  id1/2/3, still shows the full DIM banner).

The user picked `var2` as exactly the desired far behavior: *"Var 2 is the one that's like how
I want it."* (The lane bar in these shots is a tile artifact — the probe replays the captured
guide with `laneCnt=3`; the real AA+ guide zeroes it. See
[`03-message-formats.md`](03-message-formats.md).)

## The recipe

Both frames are a single `TbTArea` injection; the guide is held constant (same `ManeuverIcon`
direction → the DIM arrow never flickers).

**Far frame** — clear windshield, DIM keeps the turn:

```
ambRoadNum = 2               (HUD arrow blank)
itemID 1 "Next:"   present   (DIM)
itemID 2 "<dist>"  present   (DIM)
itemID 3 "<road>"  present   (DIM)
itemID 8 combined  EMPTY     (HUD text blank)
glyph items 4/5/6/9/10 present (blanked by ambRoadNum)
```

**Near frame** — turn on both:

```
ambRoadNum = 0               (HUD arrow drawn)
itemID 1/2/3 present         (DIM)
itemID 8 "<dist> <road>" present   (HUD text)
glyph items present
```

## Integration in AA+ (`src/hud.c`)

Mapped directly onto the app's existing builder:

- `hud_tbt()` builds the item list; `NAME_NEXT/DIST/ROAD` = itemIDs 1/2/3, `NAME_BOTH` =
  itemID 8. It originally **always** filled `NAME_BOTH`, so the first far attempt
  (`hud_arrow(..., HUD_AMB_HIDE)`) produced `var1` — HUD arrow gone but id8 text still showing.
- The fix was one flag: a far variant (`hud_far()`) that passes `HUD_AMB_HIDE` **and** leaves
  `NAME_BOTH` empty, keeping itemIDs 1/2/3 for the DIM. The neutral/transition frame drops id8
  when far too, so there's no HUD text flash during the render window.
- `hud_guide()` already zeroes the lane bar (`g[W_LANECNT]=0` + the 48 lane-array words), so no
  HUD lane bar appears in the app.

Shipped as `AndroidA_v3.1.2-hud7` (Version 106). This closes the "clear windshield when far,
turn on both when near" requirement from a **single** injection — no second message, no MITM, no
factory nav.

## Why it works (mechanism)

DIMManager rasterizes the per-surface pictograph via `GetReadTblPicData(picType, ambNo)`: the
HUD pulls the sub-image `ambRoadNum` selects, so `ambRoadNum=2` fetches an empty slot → HUD
arrow blank, while the DIM banner arrow comes from the guide's direction and ignores
`ambRoadNum`. Independently, the HUD text banner and the DIM "Next:" banner read **different
itemIDs** out of the same item list, so emptying `itemID 8` blanks the HUD text alone. The
surface routing happens **inside DIMManager**, upstream of the chart `0xA06` send, which is why
one message can diverge between the two screens.
