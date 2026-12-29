/* probe.h - the HUD glyph-cycle showcase, called by the Qt host (host/host.cpp).
 *
 * Two modes, one per button in main.qml:
 *   0 CYCLE    cycle the HUD turn arrow through the confirmed glyph table (straight, the slight/
 *              normal/sharp turns each way, and the two roundabout exits), changing from one glyph
 *              to the next with the H3 "hold-old-arrow cross-fade" so the HUD never flashes out of
 *              the factory nav layout. ~2 s on each glyph. Everything is driven from our DIMManager
 *              RE (gate SEND/DROP, slot keying, async render), not from the shipping app.
 *   1 END NAV  leave the nav layout + clear every read-table slot (reset after a run).
 *
 * Every step is logged with a ms offset to the USB stick so the log lines up with what was seen on
 * the windshield. PARKED use only (engine on, factory nav OFF). Nothing persists. */
#pragma once
#include "util.h"
#ifdef __cplusplus
extern "C" {
#endif

#define TR_MODE_COUNT 2                         /* number of buttons/modes (keep in step with main.qml) */

/* Find a mounted USB stick (root folder \UH<digits>). 1 and root="\UH10" on success, else 0. */
int probe_find_usb(wchar_t *root, int cap);
/* Make <usbroot>\hud-showcase\run-NNNN and return NNNN (>=1), outdir set to it; -1 on failure. */
int probe_make_outdir(const wchar_t *usbroot, wchar_t *outdir, int cap);
/* Attach to FunctionDB queue 14 and run <mode> (0 cycle, 1 end-nav). replaypath is unused (kept so
 * host.cpp's call is unchanged). Writes a detailed report to outdir (on \UH..). Returns an outcome
 * code (>=0, see INJ_OUT_*), -1 on failure. */
int probe_run(const wchar_t *outdir, int mode, const wchar_t *replaypath);

/* outcome codes reported in pr_ip2 (and returned by probe_run): */
enum {
  INJ_OUT_IDLE      = 0,   /* nothing done yet                                                */
  INJ_OUT_OK        = 1,   /* injected and the server consumed it (syncWord cleared)          */
  INJ_OUT_READ_OK   = 2,   /* unused here                                                     */
  INJ_OUT_BUSY      = 3,   /* a call was already pending (syncWord!=0): did NOT write, aborted */
  INJ_OUT_NOCONSUME = 4,   /* wrote + signalled but server never cleared it: we restored state */
  INJ_OUT_LOCKFAIL  = 5,   /* could not take the queue mutex: did NOT write                   */
  INJ_OUT_ATTACH    = 6,   /* could not attach to the queue / event / mutex                   */
  INJ_OUT_NOCAP     = 7    /* a frame was a bad length: did NOT write                         */
};

/* live status the worker updates and the host pushes to the tile: */
extern volatile long pr_ip;        /* the mode that ran (0 cycle, 1 end-nav)                  */
extern volatile long pr_ip2;       /* INJ_OUT_* outcome of the last inject                    */
extern volatile long pr_nif;       /* syncWord observed before the first inject (0 = idle)    */
extern volatile long pr_hits;      /* injects the server consumed (OK)                        */
extern volatile long pr_lastport;  /* injects attempted                                       */
extern volatile long pr_secs;      /* progress: injects done so far                           */
extern volatile long pr_glyph;     /* the glyph index currently shown on the HUD (-1 = none)  */

#ifdef __cplusplus
}
#endif
