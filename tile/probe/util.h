/* ihu-dump device-side helpers (logging, formatting, CRC32, paths, safe disk IOCTLs). */
#pragma once
#include "ce_storage.h"

#define OIHU_VERSION L"0.3"
#define MAX_PATH_OIHU 260

/* ---- formatting: %s (wide) %S (char*) %c %d %u %x %X %llx %llu, width, '0' and '-' flags.
 * No floats, no 64-bit division helpers (ihu-check rejects __rt_udiv64). */
int  fmt_v(wchar_t *out, int cap, const wchar_t *fmt, __builtin_va_list ap);
int  fmt(wchar_t *out, int cap, const wchar_t *fmt, ...);

/* ---- log: debug output + optional UTF-8-ish (ASCII) file, CRLF, flushed every line */
void log_open(const wchar_t *path);   /* append */
void log_close(void);
void olog(const wchar_t *fmt, ...);
void log_hex(const void *p, DWORD n, DWORD base);

/* ---- text files written by the tools (reports, manifests) */
typedef struct { HANDLE h; } TXT;
BOOL txt_open(TXT *t, const wchar_t *path, BOOL append);
void txt_printf(TXT *t, const wchar_t *fmt, ...);   /* written as UTF-8 */
void txt_write(TXT *t, const wchar_t *s, int n);   /* n chars, no formatting */
void txt_close(TXT *t);

/* ---- strings / paths */
size_t wlen(const wchar_t *s);
wchar_t *wcpy(wchar_t *d, const wchar_t *s);           /* returns d */
wchar_t *wcat(wchar_t *d, const wchar_t *s);
int  wcmp_ci(const wchar_t *a, const wchar_t *b);
BOOL wprefix_ci(const wchar_t *s, const wchar_t *prefix);
void exe_dir(wchar_t *out, DWORD cap);                 /* folder of this .exe, no trailing '\' */
BOOL mkdirs(const wchar_t *path);                      /* CreateDirectory for every level */
void path_join(wchar_t *out, const wchar_t *a, const wchar_t *b);
DWORD parse_u32(const wchar_t *s);                     /* decimal or 0x hex */
/* split the process command line into argv (in place in a copy). Returns argc. */
int  cmd_args(wchar_t **argv, int max);

/* ---- output guard: every file the tools create must be under this root */
BOOL out_root_set(const wchar_t *root);   /* refuses anything not on a USB volume (\\UH...) */
BOOL out_path_ok(const wchar_t *path);

/* ---- CRC32 (IEEE, same as zlib/binascii.crc32) */
DWORD crc32_update(DWORD crc, const void *p, DWORD n);   /* start with 0 */

/* ---- read-only disk access: every disk IOCTL goes through disk_ioctl() in util.c */
HANDLE disk_open(const wchar_t *dev);                    /* "DSK0:"; GENERIC_READ only */
BOOL disk_ioctl(HANDLE h, DWORD code, void *in, DWORD nin, void *out, DWORD nout, DWORD *got);
BOOL disk_getinfo(HANDLE h, DISK_INFO *di, DWORD *how);  /* how: 1 = IOCTL_DISK_GETINFO, 2 = legacy */
BOOL disk_read(HANDLE h, DWORD lba, DWORD nsec, void *buf, DWORD *err); /* nsec*512 bytes, single SG entry */
/* Same read, but split across num_sg scatter-gather entries (1..64); nsec must be a multiple of num_sg.
 * Some CE mmc/ata drivers reject a single multi-sector buffer and want one SG entry per sector. */
BOOL disk_read_sg(HANDLE h, DWORD lba, DWORD nsec, void *buf, DWORD num_sg, DWORD *err);
BOOL disk_profile(HANDLE h, wchar_t *profile, DWORD cap);
/* mmc.dll private read-only queries; refused unless the disk reports profile "MMCDisk" */
BOOL disk_mmc_query(HANDLE h, DWORD code, void *out, DWORD nout, DWORD *got);
BOOL out_delete(const wchar_t *path);                 /* only under the output root */
BOOL out_rename(const wchar_t *from, const wchar_t *to);
HANDLE file_create(const wchar_t *path, BOOL append);  /* guarded by out_path_ok */

/* ---- misc */
DWORD tick(void);
void now_str(wchar_t *out, int cap);   /* "2026-12-23 12:34:56Z" from GetSystemTime */
void u64_dec(wchar_t *out, ULONGLONG v);
