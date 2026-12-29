# 03 — Message formats

Two FunctionDB messages matter, plus the downstream chart the renderer emits:

- **`funcID 0x000E0004` — `TbTArea`** (the "arrow"): the turn item list. **This is what AA+
  injects.**
- **`funcID 0x000E000D` — `DimTbTCreatePicture`** (the "guide"): the maneuver picture object
  (`ManeuverIcon` + siblings incl. `LaneInfo`) that sets the turn's direction/key for the DIM
  banner arrow.
- **chart `0xA06`**: what DIMManager encodes and sends to `198.18.24.1:50000`. We don't emit
  it directly, but its structure explains the item encoding.

All FunctionDB wire rules (little-endian, by value, no tags, no count words) are in
[`01-functiondb-transport.md`](01-functiondb-transport.md).

## The `TbTArea` arrow — 143-word model (`funcID 0x000E0004`)

Decoded byte-for-byte from the real factory frame, captured parked with nav active (the
`cap-0031` capture). The message is **143 u32 words**:

```
[0]   funcID              0x000E0004
[1]   header presence marker (non-zero)
[2]   tbtTypeActivationIdentifier    = 1   (the "show TbT / nav-layout" enum)
[3]   tbtTypeDeActivationIdentifier  = 1
[4]   numberOfItems       = 10  (N, < 0x10)
[5]   item presence marker (non-zero)
```

Then **six fixed-capacity-16 attribute arrays** (only `[0..N-1]` are read):

| Words | Array | Captured values (idx 0..9) |
|---|---|---|
| `[6..21]`   | `itemID` | `1,2,3,4,5,6,7,8,9,10` |
| `[22..37]`  | `type`   | `1,1,1,0x21,0x26,0x27,0,1,0x2A,0x2C` |
| `[38..53]`  | `Align`  | `0,0,0,1,1,1,1,1,1,1` |
| `[54..69]`  | `Trun`   | `1,1,1,1,1,1,1,1,1,1` |
| `[70..85]`  | `select` | all `0` |
| `[86..101]` | `value`  | = **character count of the matching name** (`5,6,10,0,0,0,0,17,0,0`) |

Then **16 name `NString`s** `[102..]` (`[u32 charCount][UTF-16LE][pad4]` each):

| Name index | itemID | content |
|---|---|---|
| `name[0]` | 1 | `"Next:"` |
| `name[1]` | 2 | `"100 ft"`  (distance) |
| `name[2]` | 3 | `"NW 31st St"`  (road) |
| `name[7]` | 8 | `"100 ft NW 31st St"`  (combined distance + road) |
| the rest | — | empty (`charCount 0`) |

Then the **trailer** (5 words):

| Word | Field | Captured |
|---|---|---|
| `[138]` | `routeSeqNo` | `0x0000B3A3` (session key) |
| `[139]` | `tbtInfoCrossNo` | `0x00000001` |
| `[140]` | `notGuideTbtInfoNo` | `0xFFFFFFFF` |
| `[141]` | **`ambRoadNum`** | `0` **← the per-surface arrow lever** |
| `[142]` | `isApproachingTbT` | `1`  (deserialized but never read in the arrow send path) |

Key structural facts:

- The **glyph items** are indices `{3,4,5,8,9}` (itemIDs 4,5,6,9,10), `type` in `0x21..0x2F`.
  They carry **no name**; the glyph is a keyed lookup (see below and
  [`05-glyph-map.md`](05-glyph-map.md)).
- The **text items** are indices `{0,1,2,7}` (itemIDs 1,2,3,8), `type == 1`. Their `value` is
  the name's character count.
- The trailer (routeSeqNo/crossNo/notGuide/ambRoadNum/isApproachingTbT) is **DIMManager-internal
  metadata — it is NOT packed into the downstream chart `0xA06`**; it steers DIMManager's own
  rasterization and per-surface routing.

`AA+`'s `hud.c` rebuilds this exact layout (`hud_tbt()`), filling `Next:`/distance/road and the
combined string, and sets the trailer. The rebuilder was validated offline to reproduce
`cap-0031`'s arrow byte-for-byte before any frame was ever sent to the car.

## `type` — the item-kind selector (NOT turn direction)

`type` selects the value encoder in DIMManager's `PackItemsNoEnc`:

| `type` | Encoder | Meaning / use |
|---|---|---|
| `1` | `SetStringText` | draw `name` as text (self-contained) — **what AA+ uses for the banner text** |
| `0xFF` | `SetStringIcon` | a built-in telltale (`name` = decimal `cat*10000+idx`); wire type-byte forced to 0 |
| `0x21..0x2F` | `SetStringTbTImage` | the **keyed factory arrow** — a pre-rendered glyph fetched by `(routeSeqNo, crossNo)` from the read-table; wire type-byte forced to 0; takes no name. **Unreachable with factory nav off** (see [`05-glyph-map.md`](05-glyph-map.md)). |
| `3` / `5` | `SetStringLink` | numeric link (cap 5) |
| anything else (incl. `2`) | `SetStringImage` | DIMManager `fopen`s `name` as a file path, auto-detects PNG/BMP/JPEG, embeds the bytes. The only way to inject a **custom** graphic — but on-car it did **not** render at a TbT item slot (see experiment log). |

**Turn direction and distance are not `type`.** Distance/road are separate text items; the
turn *direction* is baked into the keyed glyph and into the guide's `ManeuverIcon`.

## The guide — `DimTbTCreatePicture` (`funcID 0x000E000D`)

The maneuver **picture** object: a `TbTPic_ManeuverIcon` plus four siblings
(`ThreeImagesArea`, `RoadNumberIcon`, `ExitNumberIcon`, **`LaneInfo`**), ~356 words total. AA+
(`hud.c`) replays a captured guide and overrides only the direction/key scalars. Relevant
offsets (from `hud.c`, verified against the capture):

- `ManeuverIcon` word offsets set `symbolType`, `routeDir`, `connectDir`, `crossDsp`, plus the
  `routeSeqNo`/`crossNo` key — these drive the **DIM banner arrow direction**, independent of
  `ambRoadNum`.
- `LaneInfo` is the 5th packed object (wire words ~260..361). `laneCnt` sits at word **292**;
  three capacity-16 lane arrays at words **297..344**. **To draw no lane bar, zero `laneCnt`
  and those 48 words** — which `hud.c` does (`hud_guide()`). The HUD lane bar seen in the
  v0.14 tile photos is only because the *probe* replays the captured guide verbatim
  (`laneCnt=3`); the real AA+ guide suppresses it.

The guide sets the layout and the DIM arrow; the `TbTArea` carries the items and the
per-surface levers. A near-frame injection sends **guide then arrow**.

## chart `0xA06` (downstream, DIMManager → `:50000`)

For reference only — AA+ does not emit this. DIMManager packs the items into a big-endian
chart (`DimSvc_PutBufValBE`): a 16-byte header
`[00 BA][0A 06][len BE32][BA 06 01 5A][02 01 01 00]` + body `[actId][deactId][N]` then N
records `[itemID][type][Align][Trun][select]` + a type-dependent value/string. The per-item
arrow-glyph `type` bytes `0x21..0x2F` are written to the wire as **type 0** (the glyph is the
keyed lookup, not inline), and the trailer metadata is **omitted**. So the surface split that
matters to us is decided **inside DIMManager**, upstream of this chart — which is exactly why
one injected `TbTArea` can blank one surface and not the other.
