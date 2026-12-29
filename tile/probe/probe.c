/* probe.c - the HUD glyph-cycle showcase for the Volvo SPA Sensus IHU 3.2.
 *
 * WHAT IT DOES. Parked (engine on, factory nav OFF), it drives the windshield Head-Up Display
 * directly from our reverse engineering of the stock DIMManager picture/display subsystem, and
 * cycles the HUD turn arrow through the confirmed glyph table - straight, slight/normal/sharp
 * left and right, and the two roundabout-exit arrows - changing from one to the next with ONE
 * clean transition that never flashes the HUD out of the factory nav layout. It is a showcase of
 * two results at once: the glyph map (which maneuver fields select which arrow) and the clean
 * turn-to-turn transition. Full write-up: ../docs/.
 *
 * THE RE MODEL (see ../docs/source-notes/dim-tbt-picture-slots.md):
 *  - HUD/DIM pictures live in a 20-slot read-table keyed by the (routeSeqNo, crossNo) PAIR. A guide
 *    (DimTbTCreatePicture 0x000E000D) enqueues a render; the render thread rasterises the glyph into
 *    the slot on a <=500 ms poll, where it persists until overwritten or deleted.
 *  - A repeated key is NOT re-rasterised; delete (DimTbTDeleteRoutePicture 0x000E000F) clears EVERY
 *    slot with routeSeqNo <= arg. So a rising routeSeqNo double-buffers cleanly.
 *  - The DISPLAY GATE (DimMgr_TbTPic_Check_DisplayGate) decides SEND vs DROP for a TbTArea
 *    (0x000E0004): trailer crossNo 0xFFFFFFFF -> SEND unconditionally (an arrow-less "neutral" that
 *    still holds the nav layout); a real keyed (seq,cross) -> SEND only once that slot is rasterised,
 *    else DROP -> the HUD falls out of the nav layout (the per-turn flash). A SENT frame is sticky.
 *  - The HUD arrow pictograph is selected by the replayed guide's maneuver fields: symbolType @70
 *    (class), routeDir @72 (angle, 22.5 deg/step CW), under a baked ThreeImagesArea.imageID = 6 (a
 *    family that rasterises via injection). ambRoadNum @trailer only picks the HUD sub-image (0 = draw).
 *
 * THE TRANSITION (strategy "H3", the one we shipped). To change arrow A -> arrow B without a flash,
 * never tear the shown frame down before its replacement is confirmed on screen:
 *    1. render B on a FRESH, higher key, while A is still shown;
 *    2. hold (re-assert) A until B has had time to rasterise;
 *    3. switch the shown trailer to B's now-rasterised slot - no neutral, no drop;
 *    4. only THEN delete the old slot (delete <= old spares the higher new one).
 * The cycle below is just that H3 step applied in a rolling double-buffer across the whole table.
 *
 * TRANSPORT is the proven-safe FunctionDB queue-14 path: take the queue mutex, write only when
 * syncWord==0, raise DimManager's wake event, run the flip handshake, and self-heal so a miss costs
 * at most one dropped frame. It takes the real mutex so its write never tears HMIManager's, and
 * restores the queue if the server doesn't consume a call. PARKED use only. Nothing persists; a
 * reboot clears anything unexpected. Entry points (probe.h): probe_find_usb, probe_make_outdir, probe_run. */
#include "probe.h"
#include "glyph_table.h"

#define SH_VERSION L"1.0"

/* ------------------------------------------------------------ live status (read by host.cpp) */
volatile long pr_ip;        /* the mode that ran (0 cycle, 1 end-nav)                           */
volatile long pr_ip2;       /* INJ_OUT_* outcome of the last inject in the run                 */
volatile long pr_nif;       /* syncWord observed at rest before the FIRST inject (0 = idle)    */
volatile long pr_hits;      /* injects that the server consumed (OK)                           */
volatile long pr_lastport;  /* injects attempted                                               */
volatile long pr_secs;      /* progress: injects done so far                                   */
volatile long pr_glyph;     /* the glyph index currently shown on the HUD (-1 = none)          */

static TXT R;
#define P(...) txt_printf(&R, __VA_ARGS__)

static DWORD g_t0;                                 /* run start tick, for ms offsets in the log */
static long  g_sent, g_tried;                      /* running tallies pushed to pr_hits/pr_lastport */

/* ------------------------------------------------------------ names + layout */
static const wchar_t QUEUE_NAME[]    = L"UI_FUNCDB_QUEUE_FUNCTION_14";
static const wchar_t SYNC_NAME[]     = L"UI_FUNCDB_QUEUE_SYNC_FUNCTION_14";
static const wchar_t FUNCWAIT_NAME[] = L"UI_FUNCDB_SERVER_FUNCWAIT_14";

static const wchar_t *const WAKE_CANDS[] = {
  L"EVHANDLER_EVNAME_DIMMANAGER.EXE",     /* the one that EXISTS on this build (confirmed on-car) */
  L"EVHANDLER_EVNAME_DIMManager.exe",
  L"EVHANDLER_EVNAME_DIMMANAGER",
  L"EVHANDLER_EVNAME_DIMManager",
  L"EVHANDLER_EVNAME_DimManager.exe",
  L"EVHANDLER_EVNAME_DimManager",
};
#define NWAKE (int)(sizeof WAKE_CANDS / sizeof WAKE_CANDS[0])

#define OFF_WRITE  0x08u
#define OFF_READ   0x0Cu
#define OFF_SYNC   0x10u
#define OFF_DATA   0x14u
#define SIZE_MARK  0x10410u
#define CAP_BYTES  0x10400u
#define MAP_BYTES  SIZE_MARK
#define ERR_ALREADY_EXISTS 183u

/* ------------------------------------------------------------ the keys we drive.
 * The cycle uses a rising routeSeqNo so each glyph renders into a FRESH slot (a reused key is not
 * re-rasterised), and delete(old) reaps the previous slot while sparing the higher new one. */
#define SEQ_BASE   0x0000B3BBu
#define KEY_CROSS  0x00000001u
#define CROSS_NEUTRAL 0xFFFFFFFFu

/* ambRoadNum: 0 draws the keyed glyph on the HUD (we want to SEE it), 2 blanks the HUD pictograph */
#define AMB_SHOW 0u

/* ------------------------------------------------------------ RE-derived WIRE FORMATS.
 * These byte layouts are what DimManager's FunctionDB server accepts (reverse-engineered and
 * byte-verified on-car); only the format is reused here - the sequencing/timing is our own.
 * All text is synthetic (the glyph labels); the capture carried no personal data. */

/* A captured guide (funcID 0x000E000D): ManeuverIcon + ThreeImagesArea + RoadNumberIcon +
 * ExitNumberIcon + LaneInfo, kept by value. We override only the key + maneuver scalars (and zero the
 * lane count). The 0x1E37.... presence-markers are a foreign heap address the receiver treats as
 * present/absent and never dereferences, so replaying them is safe. ThreeImagesArea.imageID (word 86)
 * is baked = 6, the family that rasterises via injection. */
static const DWORD GUIDE[] = {
  0x000E000D,0x1E37DD30,0x00000003,0x00000001,0x00000007,0x0000000A,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,0x00000001,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000001,0x0000B3BB,0xFFFFFFFF,0x00000001,0x00001011,
  0x00000004,0x00000001,0x00000000,0x00000000,0x00000002,0x00000013,0x00000001,0xFFFFFFFF,
  0x00000000,0x00000000,0x0000000F,0x00000013,0x1E37DF70,0x00000002,0x00000006,0x0000000C,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x1E37E030,0x00000005,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x7FFFFFFF,
  0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x000000FF,
  0x000000FF,0x00000000,0x00007FFF,0x00007FFF,0xFFFFFFFF,0x7FFFFFFF,0x000000FF,0x000000FF,
  0x000000FF,0x000000FF,0x000000FF,0x000000FF,0x7FFFFFFF,0x000000FF,0x000000FF,0x000000FF,
  0x000000FF,0x000000FF,0x000000FF,0x00000000,0x00000000,0x1E37E1A0,0x00000005,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x1E37E2A0,0x00000120,0x00000055,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000003,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000040,0x00000004,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000004,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,
};
#define GUIDE_WORDS (DWORD)(sizeof GUIDE / sizeof GUIDE[0])
/* ManeuverIcon word offsets into a guide (verified against the capture) */
#define W_CROSSNO   67u
#define W_ROUTESEQ  68u
#define W_SYMTYPE   70u
#define W_CONNDIR   71u
#define W_ROUTEDIR  72u
#define W_CROSSDSP  76u
#define W_LANECNT   292u
#define W_LANEARR   297u                               /* available[16], route[16], highlight[16] = 48 words */

/* A captured TbTArea (funcID 0x000E0004). With Header actId->0 and numberOfItems->0 DimManager reads it
 * as a DEACTIVATE of the TBT screen (its hide path), so the HUD/DIM leave the nav layout. Used only for
 * end-nav; the arrow/neutral frames are built below. */
static const DWORD DEACT_BASE[] = {
  0x000E0004,0x16A416F0,0x00000001,0x00000001,0x0000000A,0x16A45A00,0x00000001,0x00000002,
  0x00000003,0x00000004,0x00000005,0x00000006,0x00000007,0x00000008,0x00000009,0x0000000A,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000001,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000001,0x00000001,
  0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,0x00000001,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0000000C,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x0000000C,
  0x00610043,0x0063006C,0x006C0075,0x00740061,0x006E0069,0x20260067,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,0x00000000,
  0x00000000,0x00000000,0x00000000,0x00000000,0xFFFFFFFF,0xFFFFFFFF,0x00000000,0xFFFFFFFF,
  0x00000000,
};
#define DEACT_WORDS (DWORD)(sizeof DEACT_BASE / sizeof DEACT_BASE[0])

/* TbTArea item template (the factory layout): three text items (Next:, distance, road), five keyed glyph
 * items (type 0x2X), one filler, one combined text item. IT_TYPE has the glyph items; IT_TYPE_NEUTRAL
 * zeroes them (text, no glyph). */
#define ITEMS 10
static const DWORD IT_ID[16]          = { 1,2,3,4,5,6,7,8,9,10, 0,0,0,0,0,0 };
static const DWORD IT_TYPE[16]        = { 1,1,1,0x21,0x26,0x27,0,1,0x2A,0x2C, 0,0,0,0,0,0 };
static const DWORD IT_TYPE_NEUTRAL[16]= { 1,1,1,0,0,0,0,1,0,0, 0,0,0,0,0,0 };
static const DWORD IT_ALIGN[16]       = { 0,0,0,1,1,1,1,1,1,1, 0,0,0,0,0,0 };
static const DWORD IT_TRUN[16]        = { 1,1,1,1,1,1,1,1,1,1, 0,0,0,0,0,0 };
#define NAME_NEXT 0
#define NAME_DIST 1
#define NAME_ROAD 2
#define NAME_BOTH 7                                    /* the HUD's own combined text banner (itemID 8) */

/* ------------------------------------------------------------ text packing (ASCII -> UTF-16LE NString) */
static int ascii_u16(unsigned short *out, int cap, const char *s)
{
  int n = 0;
  while (s[n] && n < cap - 1) { out[n] = (unsigned short)(unsigned char)s[n]; n++; }
  out[n] = 0;
  return n;
}
static void put_name(DWORD *b, int *w, const unsigned short *s, int n)
{
  int i; DWORD cur = 0;
  b[(*w)++] = (DWORD)n;
  for (i = 0; i < n; i++) { if (i & 1) b[(*w)++] = cur | ((DWORD)s[i] << 16); else cur = s[i]; }
  if (n & 1) b[(*w)++] = cur;
}

/* ------------------------------------------------------------ frame builders */
static DWORD build_guide(DWORD *g, DWORD routeSeq, DWORD crossNo, DWORD sym, DWORD rdir, DWORD cdir, DWORD cdsp)
{
  DWORD i; int k;
  for (i = 0; i < GUIDE_WORDS; i++) g[i] = GUIDE[i];
  g[W_CROSSNO]  = crossNo;
  g[W_ROUTESEQ] = routeSeq;
  g[W_SYMTYPE]  = sym;
  g[W_CONNDIR]  = cdir;
  g[W_ROUTEDIR] = rdir;
  g[W_CROSSDSP] = cdsp;
  g[W_LANECNT]  = 0;
  for (k = 0; k < 48; k++) g[W_LANEARR + k] = 0;
  return GUIDE_WORDS;
}

/* build one TbTArea. it_type = IT_TYPE (keyed glyph) or IT_TYPE_NEUTRAL (no glyph). crossNo = the keyed
 * (routeSeq,crossNo) or CROSS_NEUTRAL for the unconditional show. combined adds the HUD text banner (id8). */
static DWORD build_tbt(DWORD *a, DWORD routeSeq, DWORD crossNo, const char *dist, const char *road,
                       const DWORD *it_type, DWORD ambNo, int combined)
{
  static unsigned short names16[16][180];
  static char both[240];
  int len[16], i, w = 0;

  for (i = 0; i < 16; i++) { len[i] = 0; names16[i][0] = 0; }
  len[NAME_NEXT] = ascii_u16(names16[NAME_NEXT], 180, "Next:");
  len[NAME_DIST] = ascii_u16(names16[NAME_DIST], 180, dist);
  len[NAME_ROAD] = ascii_u16(names16[NAME_ROAD], 180, road);
  if (combined) {
    int o = 0; const char *p;
    for (p = dist; *p && o < 239; p++) both[o++] = *p;
    if (dist[0] && road[0] && o < 239) both[o++] = ' ';
    for (p = road; *p && o < 239; p++) both[o++] = *p;
    both[o] = 0;
    len[NAME_BOTH] = ascii_u16(names16[NAME_BOTH], 180, both);
  }

  a[w++] = 0x000E0004;                                 /* funcID = TbTArea */
  a[w++] = 1;                                           /* Header presence marker */
  a[w++] = 1;                                           /* tbtTypeActivationIdentifier: show */
  a[w++] = 1;                                           /* tbtTypeDeActivationIdentifier */
  a[w++] = ITEMS;                                       /* numberOfItems */
  a[w++] = 1;                                           /* Item presence marker */
  for (i = 0; i < 16; i++) a[w++] = IT_ID[i];
  for (i = 0; i < 16; i++) a[w++] = it_type[i];
  for (i = 0; i < 16; i++) a[w++] = IT_ALIGN[i];
  for (i = 0; i < 16; i++) a[w++] = IT_TRUN[i];
  for (i = 0; i < 16; i++) a[w++] = 0;                  /* select */
  for (i = 0; i < 16; i++) a[w++] = (DWORD)len[i];      /* value = each name's char count */
  for (i = 0; i < 16; i++) put_name(a, &w, names16[i], len[i]);
  a[w++] = routeSeq;                                   /* trailer: routeSeqNo */
  a[w++] = crossNo;                                    /* tbtInfoCrossNo */
  a[w++] = 0xFFFFFFFF;                                 /* notGuideTbtInfoNo */
  a[w++] = ambNo;                                       /* ambRoadNum */
  a[w++] = 1;                                           /* isApproachingTbT */
  return (DWORD)w;
}

static DWORD build_deact(DWORD *d)
{
  DWORD i;
  for (i = 0; i < DEACT_WORDS; i++) d[i] = DEACT_BASE[i];
  d[2] = 0;                                              /* Header actId 1 -> 0  */
  d[4] = 0;                                              /* numberOfItems 10 -> 0 */
  return DEACT_WORDS;
}

/* ------------------------------------------------------------ attach (read/write) */
static volatile BYTE *g_base;
static HANDLE g_mtx, g_funcwait, g_wake[NWAKE];
static int g_exists[NWAKE];

static volatile BYTE *map_queue_rw(HANDLE *ph)
{
  HANDLE h; DWORD err; volatile BYTE *base;
  *ph = 0;
  h = CreateFileMappingW(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, MAP_BYTES, QUEUE_NAME);
  err = GetLastError();
  if (!h) { P(L"  -> CreateFileMapping('%s') failed err %u. Is the HMI up (engine on)?\r\n", QUEUE_NAME, err); return 0; }
  if (err != ERR_ALREADY_EXISTS) {
    P(L"  -> '%s' did NOT already exist (err %u): HMIManager/DIMManager not running, or the name differs.\r\n", QUEUE_NAME, err);
    CloseHandle(h); return 0;
  }
  base = (volatile BYTE *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, MAP_BYTES);
  if (!base) { P(L"  -> opened the object but MapViewOfFile(rw) failed err %u\r\n", GetLastError()); CloseHandle(h); return 0; }
  *ph = h; return base;
}
static DWORD ld(volatile BYTE *b, DWORD off) { return *(volatile DWORD *)(b + off); }
static void  st(volatile BYTE *b, DWORD off, DWORD v) { *(volatile DWORD *)(b + off) = v; }

/* ------------------------------------------------------------ wake-event discovery */
static int discover_wake(HANDLE *h, int *exists)
{
  int i, n = 0;
  for (i = 0; i < NWAKE; i++) {
    h[i] = CreateEventW(0, 0, 0, WAKE_CANDS[i]);
    exists[i] = (h[i] && GetLastError() == ERR_ALREADY_EXISTS) ? 1 : 0;
    if (exists[i]) n++;
  }
  return n;
}
static void close_wake(HANDLE *h) { int i; for (i = 0; i < NWAKE; i++) if (h[i]) { CloseHandle(h[i]); h[i] = 0; } }

/* ------------------------------------------------------------ one inject (wake + flip handshake) */
static int do_inject_raw(const DWORD *words, DWORD nwords)
{
  DWORD i, bytes = nwords * 4, sw;
  int released = 0, first2 = -1, fired = 0;

  if (nwords == 0 || bytes > CAP_BYTES) { P(L"     (refusing: bad length %u)\r\n", nwords); return INJ_OUT_NOCAP; }
  if (WaitForSingleObject(g_mtx, 2000) != 0) { P(L"     (could not take the queue mutex in 2 s; nothing written)\r\n"); return INJ_OUT_LOCKFAIL; }
  sw = ld(g_base, OFF_SYNC);
  if (g_tried == 0) pr_nif = (long)sw;
  if (sw != 0) { P(L"     (syncWord=%u at lock: a call is pending; aborting without writing)\r\n", sw); ReleaseMutex(g_mtx); return INJ_OUT_BUSY; }

  for (i = 0; i < nwords; i++) st(g_base, OFF_DATA + i * 4, words[i]);
  st(g_base, OFF_WRITE, bytes);
  st(g_base, OFF_READ, 0);
  st(g_base, OFF_SYNC, 1);
  for (i = 0; i < (DWORD)NWAKE; i++) if (g_exists[i] && g_wake[i]) { SetEvent(g_wake[i]); fired++; }
  ReleaseMutex(g_mtx);
  (void)fired;

  for (i = 0; i < 1000; i++) {                 /* up to ~5 s */
    sw = ld(g_base, OFF_SYNC);
    if (sw == 0) return INJ_OUT_OK;
    if (sw == 4 && !released) {
      if (WaitForSingleObject(g_mtx, 2000) == 0) { if (ld(g_base, OFF_SYNC) == 4) st(g_base, OFF_SYNC, 0); ReleaseMutex(g_mtx); }
      if (g_funcwait) SetEvent(g_funcwait);
      released = 1;
    } else if (sw == 2) {
      if (first2 < 0) first2 = (int)i;
      else if ((int)i - first2 > 200 && !released) {
        if (WaitForSingleObject(g_mtx, 2000) == 0) { if (ld(g_base, OFF_SYNC) != 0) st(g_base, OFF_SYNC, 0); ReleaseMutex(g_mtx); }
        if (g_funcwait) SetEvent(g_funcwait);
        released = 1;
      }
    } else if (sw == 1 && i >= 200) {
      if (WaitForSingleObject(g_mtx, 2000) == 0) { if (ld(g_base, OFF_SYNC) == 1) st(g_base, OFF_SYNC, 0); ReleaseMutex(g_mtx); }
      return INJ_OUT_NOCONSUME;
    }
    Sleep(5);
  }
  if (WaitForSingleObject(g_mtx, 2000) == 0) { if (ld(g_base, OFF_SYNC) != 0) st(g_base, OFF_SYNC, 0); ReleaseMutex(g_mtx); }
  return released ? INJ_OUT_OK : INJ_OUT_NOCONSUME;
}

static const wchar_t *outcome_w(int o)
{
  return o == INJ_OUT_OK ? L"OK" : o == INJ_OUT_BUSY ? L"BUSY" : o == INJ_OUT_NOCONSUME ? L"NOCONSUME" :
         o == INJ_OUT_LOCKFAIL ? L"LOCKFAIL" : o == INJ_OUT_NOCAP ? L"BADLEN" : L"?";
}

/* log one step with a ms offset, then inject */
static int step(const wchar_t *what, const DWORD *words, DWORD nwords)
{
  int out; DWORD off = tick() - g_t0;
  P(L"  [+%5u ms] %-28s funcID 0x%08X  %3u words ... ", off, what, words[0], nwords);
  g_tried++;
  out = do_inject_raw(words, nwords);
  if (out == INJ_OUT_OK) g_sent++;
  pr_ip2 = out; pr_hits = g_sent; pr_lastport = g_tried; pr_secs = g_tried;
  P(L"%s\r\n", outcome_w(out));
  return out;
}

/* step wrappers for each frame kind (each logs its own key/text context first) */
static int sh_guide(DWORD routeSeq, DWORD sym, DWORD rdir, DWORD cdsp, const wchar_t *tag)
{
  static DWORD g[GUIDE_WORDS];
  build_guide(g, routeSeq, KEY_CROSS, sym, rdir, 0, cdsp);
  P(L"    guide  key(seq=0x%X,cross=%u) sym=0x%X routeDir=%u  %s\r\n", routeSeq, KEY_CROSS, sym, rdir, tag);
  return step(L"guide DimTbTCreatePicture", g, GUIDE_WORDS);
}
static int sh_arrow(DWORD routeSeq, const char *dist, const char *road, const wchar_t *tag)
{
  static DWORD a[6 + 6 * 16 + 16 * 128 + 5];
  DWORD n = build_tbt(a, routeSeq, KEY_CROSS, dist, road, IT_TYPE, AMB_SHOW, 1);
  P(L"    arrow  key(seq=0x%X,cross=%u) amb=%u text='%S'  %s\r\n", routeSeq, KEY_CROSS, AMB_SHOW, road, tag);
  return step(L"arrow TbTArea (keyed)", a, n);
}
static int sh_neutral(const char *dist, const char *road, int combined, const wchar_t *tag)
{
  static DWORD a[6 + 6 * 16 + 16 * 128 + 5];
  DWORD n = build_tbt(a, SEQ_BASE, CROSS_NEUTRAL, dist, road, IT_TYPE_NEUTRAL, AMB_SHOW, combined);
  P(L"    neutral crossNo=0xFFFFFFFF (gate always sends) text='%S' combined=%d  %s\r\n", road, combined, tag);
  return step(L"neutral TbTArea", a, n);
}
static int sh_delete(DWORD routeSeq, const wchar_t *tag)
{
  DWORD d[2];
  d[0] = 0x000E000F;                                   /* DimTbTDeleteRoutePicture */
  d[1] = routeSeq;
  P(L"    delete clears read-table slots with routeSeqNo <= 0x%X  %s\r\n", routeSeq, tag);
  return step(L"delete DeleteRoutePicture", d, 2);
}
static int sh_deact(const wchar_t *tag)
{
  static DWORD d[DEACT_WORDS];
  build_deact(d);
  P(L"    deact  TbTArea actId=0 numItems=0 -> DimManager leaves the nav layout  %s\r\n", tag);
  return step(L"deact (end nav)", d, DEACT_WORDS);
}

static void wait_ms(DWORD ms, const wchar_t *why)
{
  P(L"  [+%5u ms] ... wait %u ms (%s)\r\n", tick() - g_t0, ms, why);
  Sleep(ms);
}
static void banner(const wchar_t *s) { P(L"\r\n========== [+%5u ms] %s ==========\r\n", tick() - g_t0, s); }

/* ------------------------------------------------------------ the two modes */
enum { MODE_CYCLE = 0, MODE_ENDNAV = 1, MODE_COUNT };

#define RENDER_MS  2800u   /* comfortably past the <=500 ms render poll + margin                     */
#define HOLD_MS     900u   /* re-assert the old glyph this often while the new one rasterises         */
#define WATCH_MS   2200u   /* dwell on each glyph so it can be seen on the windshield                 */

/* Show glyph 0 cold: clear every slot, guide it into a fresh key, let it rasterise, then show it. */
static DWORD establish_first(void)
{
  DWORD seq = SEQ_BASE;
  banner(L"CYCLE: establish the first glyph (straight) in the nav layout.");
  sh_delete(SEQ_BASE + GLYPH_COUNT + 8, L"clean slate: clear every read-table slot");
  sh_guide(seq, GLYPHS[0].symbolType, GLYPHS[0].routeDir, GLYPHS[0].crossDsp, L"glyph 0");
  wait_ms(RENDER_MS, L"let the first glyph rasterise on the <=500 ms poll");
  pr_glyph = 0;
  sh_arrow(seq, "", GLYPHS[0].label, L"show glyph 0");
  wait_ms(WATCH_MS, L"DWELL - watch the first arrow on the HUD");
  return seq;
}

/* H3 cross-fade from the glyph shown on <seq> to GLYPHS[i] on <seq+1>. Returns the new seq.
 * Hold the OLD rasterised arrow the whole time, switch only after the new one has rendered, delete last -
 * so the shown frame is never torn down before its replacement is confirmed. No neutral, no gate drop. */
static DWORD transition_to(DWORD seq, DWORD i)
{
  DWORD seq_new = seq + 1;
  wchar_t b[96];
  fmt(b, 96, L"glyph %u: %S  (H3 cross-fade, no flash)", i, GLYPHS[i].label);
  banner(b);

  sh_guide(seq_new, GLYPHS[i].symbolType, GLYPHS[i].routeDir, GLYPHS[i].crossDsp,
           L"render the new glyph on a FRESH higher key (old still shown)");
  wait_ms(HOLD_MS, L"render"); sh_arrow(seq, "", GLYPHS[i - 1].label, L"HOLD the old glyph (re-assert)");
  wait_ms(RENDER_MS - HOLD_MS, L"ensure the new glyph is rasterised before we switch");
  pr_glyph = (long)i;
  sh_arrow(seq_new, "", GLYPHS[i].label, L"SWITCH to the new glyph - no neutral, no drop (H3)");
  wait_ms(200, L"let the switch land");
  sh_delete(seq, L"reap the old slot last (<= old spares the higher new one)");
  wait_ms(WATCH_MS, L"DWELL - watch the new arrow; the change should have no flash and no old glyph");
  return seq_new;
}

static void run_cycle(void)
{
  DWORD seq, i;
  g_t0 = tick();
  pr_ip = MODE_CYCLE;
  pr_glyph = -1;
  P(L"\r\n################ HUD GLYPH CYCLE (%u glyphs, H3 transition) ################\r\n", GLYPH_COUNT);

  seq = establish_first();
  for (i = 1; i < GLYPH_COUNT; i++)
    seq = transition_to(seq, i);

  banner(L"CYCLE DONE. The last glyph is held in the nav layout. Tap 'Cycle glyphs' to repeat, or 'End nav' to clear.");
}

static void run_endnav(void)
{
  g_t0 = tick();
  pr_ip = MODE_ENDNAV;
  P(L"\r\n################ END NAV / CLEAR ################\r\n");
  banner(L"END NAV: leave the nav layout and clear every slot.");
  sh_deact(L"deactivate the TBT screen");
  sh_delete(SEQ_BASE + GLYPH_COUNT + 8, L"clear every read-table slot");
  pr_glyph = -1;
  banner(L"done.");
}

static const wchar_t *mode_name(int m)
{
  return m == MODE_ENDNAV ? L"END NAV / clear" : L"HUD glyph cycle (H3)";
}

/* ------------------------------------------------------------ USB + run folder */
int probe_find_usb(wchar_t *root, int cap)
{
  WIN32_FIND_DATAW fd; HANDLE h; int ok = 0;
  (void)cap;
  h = FindFirstFileW(L"\\UH*", &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    const wchar_t *nm = fd.cFileName; int digits = 1;
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
    if (nm[0] != L'U' || nm[1] != L'H' || !nm[2]) continue;
    for (const wchar_t *p = nm + 2; *p; p++) if (*p < L'0' || *p > L'9') { digits = 0; break; }
    if (!digits) continue;
    if (!ok || wcmp_ci(nm, root + 1) < 0) { root[0] = L'\\'; wcpy(root + 1, nm); ok = 1; }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return ok;
}

int probe_make_outdir(const wchar_t *usbroot, wchar_t *outdir, int cap)
{
  wchar_t base[MAX_PATH_OIHU], run_p[MAX_PATH_OIHU];
  int run;
  (void)cap;
  fmt(base, MAX_PATH_OIHU, L"%s\\hud-showcase", usbroot);
  mkdirs(base);
  for (run = 1; run < 10000; run++) {
    fmt(run_p, MAX_PATH_OIHU, L"%s\\run-%04d", base, run);
    if (GetFileAttributesW(run_p) == INVALID_FILE_ATTRIBUTES) break;
  }
  fmt(outdir, MAX_PATH_OIHU, L"%s\\run-%04d", base, run);
  if (!mkdirs(outdir)) return -1;
  return run;
}

/* ------------------------------------------------------------ the run */
int probe_run(const wchar_t *outdir, int mode, const wchar_t *replaypath)
{
  wchar_t path[MAX_PATH_OIHU], ts[40];
  HANDLE hmap = 0;
  int nexist, i;
  int out = INJ_OUT_IDLE;

  (void)replaypath;
  for (i = 0; i < NWAKE; i++) g_wake[i] = 0;
  g_base = 0; g_mtx = g_funcwait = 0;
  pr_ip = pr_ip2 = pr_nif = pr_hits = pr_lastport = pr_secs = 0;
  pr_glyph = -1;
  g_sent = g_tried = 0;

  if (mode < 0 || mode >= MODE_COUNT) mode = MODE_CYCLE;

  path_join(path, outdir, L"showcase.log");
  log_open(path);
  path_join(path, outdir, L"showcase.txt");
  if (!txt_open(&R, path, FALSE)) { olog(L"cannot create %s: %u", path, GetLastError()); log_close(); return -1; }

  now_str(ts, 40);
  P(L"ihu-hud-showcase %s  %s  tick %u\r\n", SH_VERSION, ts, tick());
  P(L"Mode: %s\r\n", mode_name(mode));
  P(L"Cycles the HUD turn arrow through %u confirmed glyphs with the H3 (hold-old-arrow cross-fade)\r\n", GLYPH_COUNT);
  P(L"transition. Keyed on a rising routeSeqNo from 0x%X, cross %u. ambRoadNum=%u (HUD glyph visible).\r\n",
    SEQ_BASE, KEY_CROSS, AMB_SHOW);
  P(L"Queue '%s', mutex '%s', flip '%s'.\r\n", QUEUE_NAME, SYNC_NAME, FUNCWAIT_NAME);

  g_base = map_queue_rw(&hmap);
  if (!g_base) { P(L"\r\n== could not attach - nothing done\r\n"); pr_ip2 = INJ_OUT_ATTACH;
                 txt_close(&R); olog(L"[hudshow] attach failed"); log_close(); return -1; }
  P(L"  -> attached read/write to '%s'\r\n", QUEUE_NAME);

  g_mtx = CreateMutexW(0, 0, SYNC_NAME);
  g_funcwait = CreateEventW(0, 0, 0, FUNCWAIT_NAME);
  nexist = discover_wake(g_wake, g_exists);
  P(L"  -> wake events present: %d of %d candidates\r\n", nexist, NWAKE);

  if (!g_mtx || !g_funcwait) {
    P(L"  -> could not open the mutex/flip event (err %u). Nothing written.\r\n", GetLastError());
    out = INJ_OUT_ATTACH;
  } else if (nexist == 0) {
    P(L"  -> no wake event exists to fire; would never be consumed. Not writing.\r\n");
    out = INJ_OUT_NOCONSUME;
  } else {
    if (mode == MODE_ENDNAV) run_endnav(); else run_cycle();
    out = (int)pr_ip2;
  }
  close_wake(g_wake);

  P(L"\r\n== run summary: mode %s; injects attempted %ld, consumed %ld; last outcome %d (%s)\r\n",
    mode_name(mode), g_tried, g_sent, out, outcome_w(out));
  P(L"Saved to the stick.\r\n");

  if (g_funcwait) CloseHandle(g_funcwait);
  if (g_mtx) CloseHandle(g_mtx);
  UnmapViewOfFile((void *)g_base);
  CloseHandle(hmap);

  txt_close(&R);
  olog(L"[hudshow] mode %d done, attempted %ld consumed %ld", mode, g_tried, g_sent);
  log_close();
  return out;
}
