/* ihu-dump device-side helpers. See util.h. */
#include "util.h"

/* ------------------------------------------------------------------ strings */
size_t wlen(const wchar_t *s) { size_t n = 0; while (s[n]) n++; return n; }
wchar_t *wcpy(wchar_t *d, const wchar_t *s) { wchar_t *r = d; do *d++ = *s; while (*s++); return r; }
wchar_t *wcat(wchar_t *d, const wchar_t *s) { wcpy(d + wlen(d), s); return d; }
static wchar_t wlow(wchar_t c) { return (c >= L'A' && c <= L'Z') ? (wchar_t)(c + 32) : c; }
int wcmp_ci(const wchar_t *a, const wchar_t *b)
{
  for (;; a++, b++) {
    wchar_t x = wlow(*a), y = wlow(*b);
    if (x != y || !x) return (int)x - (int)y;
  }
}
BOOL wprefix_ci(const wchar_t *s, const wchar_t *p)
{
  for (; *p; s++, p++) if (wlow(*s) != wlow(*p)) return FALSE;
  return TRUE;
}
void path_join(wchar_t *out, const wchar_t *a, const wchar_t *b)
{
  size_t n;
  if (out != a) wcpy(out, a);
  n = wlen(out);
  if (n && out[n - 1] != L'\\' && *b != L'\\') { out[n++] = L'\\'; out[n] = 0; }
  if (n && out[n - 1] == L'\\' && *b == L'\\') b++;
  wcat(out, b);
}
void exe_dir(wchar_t *out, DWORD cap)
{
  DWORD n = GetModuleFileNameW(0, out, cap);
  if (n == 0 || n >= cap) { out[0] = 0; return; }
  while (n && out[n - 1] != L'\\') n--;
  if (n) n--;           /* drop the backslash */
  out[n] = 0;
}
BOOL mkdirs(const wchar_t *path)
{
  wchar_t tmp[MAX_PATH_OIHU];
  size_t i, n = wlen(path);
  if (n >= MAX_PATH_OIHU) return FALSE;
  wcpy(tmp, path);
  for (i = 1; i <= n; i++) {
    if (tmp[i] == L'\\' || tmp[i] == 0) {
      wchar_t c = tmp[i]; tmp[i] = 0;
      if (GetFileAttributesW(tmp) == INVALID_FILE_ATTRIBUTES && !CreateDirectoryW(tmp, 0)) {
        tmp[i] = c;
        return FALSE;
      }
      tmp[i] = c;
    }
  }
  return TRUE;
}
DWORD parse_u32(const wchar_t *s)
{
  DWORD v = 0;
  if (s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
    for (s += 2; *s; s++) {
      wchar_t c = wlow(*s);
      if (c >= L'0' && c <= L'9') v = v * 16 + (DWORD)(c - L'0');
      else if (c >= L'a' && c <= L'f') v = v * 16 + (DWORD)(c - L'a' + 10);
      else break;
    }
  } else {
    for (; *s >= L'0' && *s <= L'9'; s++) v = v * 10 + (DWORD)(*s - L'0');
  }
  return v;
}
int cmd_args(wchar_t **argv, int max)
{
  static wchar_t buf[1024];
  wchar_t *p = buf;
  int n = 0;
  if (!ihu_cmdline) return 0;
  if (wlen(ihu_cmdline) >= 1024) return 0;
  wcpy(buf, ihu_cmdline);
  while (*p && n < max) {
    while (*p == L' ' || *p == L'\t') p++;
    if (!*p) break;
    if (*p == L'"') {
      argv[n++] = ++p;
      while (*p && *p != L'"') p++;
    } else {
      argv[n++] = p;
      while (*p && *p != L' ' && *p != L'\t') p++;
    }
    if (*p) *p++ = 0;
  }
  return n;
}

/* --------------------------------------------------------------- formatting */
/* 64-bit /10 by shift-subtract: keeps the compiler from calling __rt_udiv64 */
static ULONGLONG udiv10(ULONGLONG n, unsigned *rem)
{
  ULONGLONG q = 0;
  unsigned r = 0;
  int i;
  for (i = 63; i >= 0; i--) {
    r = (r << 1) | (unsigned)((n >> i) & 1);
    if (r >= 10) { r -= 10; q |= (ULONGLONG)1 << i; }
  }
  *rem = r;
  return q;
}
void u64_dec(wchar_t *out, ULONGLONG v)
{
  wchar_t t[24]; int n = 0;
  do { unsigned r; v = udiv10(v, &r); t[n++] = (wchar_t)(L'0' + r); } while (v);
  while (n) *out++ = t[--n];
  *out = 0;
}

int fmt_v(wchar_t *out, int cap, const wchar_t *f, __builtin_va_list ap)
{
  int o = 0;
  if (cap <= 0) return 0;
  cap--;  /* room for NUL */
  for (; *f && o < cap; f++) {
    wchar_t num[24]; int nn = 0, width = 0, zero = 0, left = 0, ll = 0, i;
    const wchar_t *s = 0; const char *sa = 0;
    if (*f != L'%') { out[o++] = *f; continue; }
    f++;
    for (;; f++) { if (*f == L'0') zero = 1; else if (*f == L'-') left = 1; else break; }
    while (*f >= L'0' && *f <= L'9') width = width * 10 + (*f++ - L'0');
    while (*f == L'l') { ll++; f++; }
    switch (*f) {
    case L's': s = __builtin_va_arg(ap, const wchar_t *); if (!s) s = L"(null)"; break;
    case L'S': sa = __builtin_va_arg(ap, const char *); if (!sa) sa = "(null)"; break;
    case L'c': num[nn++] = (wchar_t)__builtin_va_arg(ap, int); break;
    case L'd': case L'u': case L'x': case L'X': {
      ULONGLONG v; int neg = 0;
      if (ll >= 2) v = __builtin_va_arg(ap, ULONGLONG);
      else v = __builtin_va_arg(ap, unsigned);
      if (*f == L'd' && ll < 2 && (int)v < 0) { neg = 1; v = (unsigned)(-(int)v); }
      if (*f == L'x' || *f == L'X') {
        const wchar_t *dig = (*f == L'x') ? L"0123456789abcdef" : L"0123456789ABCDEF";
        wchar_t t[20]; int k = 0;
        do { t[k++] = dig[v & 15]; v >>= 4; } while (v);
        while (k) num[nn++] = t[--k];
      } else {
        if (neg) num[nn++] = L'-';
        u64_dec(num + nn, v);
        nn = (int)wlen(num);
      }
      break;
    }
    case L'%': num[nn++] = L'%'; break;
    case 0: f--; continue;
    default: num[nn++] = L'?'; break;
    }
    if (s || sa) {
      int len = 0;
      if (s) while (s[len]) len++; else while (sa[len]) len++;
      if (!left) for (i = len; i < width && o < cap; i++) out[o++] = L' ';
      for (i = 0; i < len && o < cap; i++) out[o++] = s ? s[i] : (wchar_t)(unsigned char)sa[i];
      if (left) for (i = len; i < width && o < cap; i++) out[o++] = L' ';
    } else {
      if (!left) for (i = nn; i < width && o < cap; i++) out[o++] = zero ? L'0' : L' ';
      for (i = 0; i < nn && o < cap; i++) out[o++] = num[i];
      if (left) for (i = nn; i < width && o < cap; i++) out[o++] = L' ';
    }
  }
  out[o] = 0;
  return o;
}
int fmt(wchar_t *out, int cap, const wchar_t *f, ...)
{
  int n; __builtin_va_list ap;
  __builtin_va_start(ap, f); n = fmt_v(out, cap, f, ap); __builtin_va_end(ap);
  return n;
}

/* --------------------------------------------------------------- out guard */
static wchar_t g_out_root[MAX_PATH_OIHU];
BOOL out_root_set(const wchar_t *root)
{
#ifndef OIHU_ALLOW_ANY_OUT
  /* the car's internal storage is \SD, \SD2, \HDD*, \Windows...: never write there */
  if (!wprefix_ci(root, L"\\UH")) return FALSE;
#endif
  if (wlen(root) < 4 || wlen(root) >= MAX_PATH_OIHU - 1) return FALSE;
  wcpy(g_out_root, root);
  return TRUE;
}
BOOL out_path_ok(const wchar_t *path)
{
  size_t n = wlen(g_out_root);
  const wchar_t *p;
  if (!n || !wprefix_ci(path, g_out_root)) return FALSE;
  if (path[n] != 0 && path[n] != L'\\') return FALSE;       /* \UH10x is not under \UH10 */
  for (p = path; *p; p++) if (p[0] == L'.' && p[1] == L'.') return FALSE;
  return TRUE;
}
HANDLE file_create(const wchar_t *path, BOOL append)
{
  HANDLE h;
  if (!out_path_ok(path)) { OutputDebugStringW(L"[oihu] refused output path outside the output root\r\n"); return INVALID_HANDLE_VALUE; }
  h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, 0, append ? OPEN_ALWAYS : CREATE_ALWAYS,
                  FILE_ATTRIBUTE_NORMAL, 0);
  if (h != INVALID_HANDLE_VALUE && append) SetFilePointer(h, 0, 0, FILE_END);
  return h;
}

/* the only delete/rename in the tools: both refuse paths outside the output root */
BOOL out_delete(const wchar_t *path)
{
  if (!out_path_ok(path)) { OutputDebugStringW(L"[oihu] refused delete outside the output root\r\n"); return FALSE; }
  return DeleteFileW(path);
}
BOOL out_rename(const wchar_t *from, const wchar_t *to)
{
  if (!out_path_ok(from) || !out_path_ok(to)) { OutputDebugStringW(L"[oihu] refused rename outside the output root\r\n"); return FALSE; }
  return MoveFileW(from, to);
}

/* ---------------------------------------------------------------- text out */
/* UTF-16 -> UTF-8 (lone surrogates pass through as 3-byte sequences, NUL -> '?') */
static void write_utf8(HANDLE h, const wchar_t *w, int n)
{
  unsigned char a[640]; int i, k = 0; DWORD put;
  for (i = 0; i < n; i++) {
    unsigned c = w[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000) {
      c = 0x10000 + ((c - 0xD800) << 10) + (w[i + 1] - 0xDC00); i++;
    }
    if (c == 0) a[k++] = '?';
    else if (c < 0x80) a[k++] = (unsigned char)c;
    else if (c < 0x800) { a[k++] = 0xC0 | (c >> 6); a[k++] = 0x80 | (c & 0x3F); }
    else if (c < 0x10000) { a[k++] = 0xE0 | (c >> 12); a[k++] = 0x80 | ((c >> 6) & 0x3F); a[k++] = 0x80 | (c & 0x3F); }
    else { a[k++] = 0xF0 | (c >> 18); a[k++] = 0x80 | ((c >> 12) & 0x3F); a[k++] = 0x80 | ((c >> 6) & 0x3F); a[k++] = 0x80 | (c & 0x3F); }
    if (k > (int)sizeof a - 4) { WriteFile(h, a, (DWORD)k, &put, 0); k = 0; }
  }
  if (k) WriteFile(h, a, (DWORD)k, &put, 0);
}
BOOL txt_open(TXT *t, const wchar_t *path, BOOL append)
{
  t->h = file_create(path, append);
  return t->h != INVALID_HANDLE_VALUE;
}
void txt_printf(TXT *t, const wchar_t *f, ...)
{
  wchar_t b[1024]; int n; __builtin_va_list ap;
  if (t->h == INVALID_HANDLE_VALUE) return;
  __builtin_va_start(ap, f); n = fmt_v(b, 1024, f, ap); __builtin_va_end(ap);
  write_utf8(t->h, b, n);
}
void txt_write(TXT *t, const wchar_t *s, int n)
{
  if (t->h != INVALID_HANDLE_VALUE && n > 0) write_utf8(t->h, s, n);
}
void txt_close(TXT *t)
{
  if (t->h != INVALID_HANDLE_VALUE) { FlushFileBuffers(t->h); CloseHandle(t->h); }
  t->h = INVALID_HANDLE_VALUE;
}

/* --------------------------------------------------------------------- log */
static HANDLE g_log = INVALID_HANDLE_VALUE;
void log_open(const wchar_t *path) { g_log = file_create(path, TRUE); }
void log_close(void) { if (g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE; }
void olog(const wchar_t *f, ...)
{
  wchar_t b[600]; int n; __builtin_va_list ap;
  __builtin_va_start(ap, f); n = fmt_v(b, 596, f, ap); __builtin_va_end(ap);
  b[n++] = L'\r'; b[n++] = L'\n'; b[n] = 0;
  OutputDebugStringW(b);
  if (g_log != INVALID_HANDLE_VALUE) { write_utf8(g_log, b, n); FlushFileBuffers(g_log); }
}
void log_hex(const void *p, DWORD n, DWORD base)
{
  const BYTE *b = p; DWORD i, j;
  for (i = 0; i < n; i += 16) {
    wchar_t line[100]; int o = fmt(line, 100, L"%08x ", base + i);
    for (j = 0; j < 16; j++) o += (i + j < n) ? fmt(line + o, 100 - o, L" %02x", b[i + j]) : fmt(line + o, 100 - o, L"   ");
    o += fmt(line + o, 100 - o, L"  ");
    for (j = 0; j < 16 && i + j < n && o < 98; j++) line[o++] = (b[i + j] >= 32 && b[i + j] < 127) ? b[i + j] : L'.';
    line[o] = 0;
    olog(L"%s", line);
  }
}

/* ------------------------------------------------------------------- CRC32 */
static DWORD g_crc_tab[256];
DWORD crc32_update(DWORD crc, const void *p, DWORD n)
{
  const BYTE *b = p;
  if (!g_crc_tab[1]) {
    DWORD i, k, c;
    for (i = 0; i < 256; i++) { for (c = i, k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; g_crc_tab[i] = c; }
  }
  crc = ~crc;
  while (n--) crc = g_crc_tab[(crc ^ *b++) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

/* -------------------------------------------------------------------- disk */
HANDLE disk_open(const wchar_t *dev)
{
  return CreateFileW(dev, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
}
/* The ONLY codes the tools may send to a disk. Everything here only reads. */
BOOL disk_ioctl(HANDLE h, DWORD code, void *in, DWORD nin, void *out, DWORD nout, DWORD *got)
{
  switch (code) {
  case IOCTL_DISK_GETINFO: case DISK_IOCTL_GETINFO:
  case IOCTL_DISK_READ:
  case IOCTL_DISK_DEVICE_INFO:
  case IOCTL_DISK_GETNAME:
    return DeviceIoControl(h, code, in, nin, out, nout, got, 0);
  }
  olog(L"[oihu] BUG: disk IOCTL %x is not on the read-only list, not sent", code);
  SetLastError(5);
  return FALSE;
}
BOOL disk_getinfo(HANDLE h, DISK_INFO *di, DWORD *how)
{
  DWORD got = 0;
  memset(di, 0, sizeof *di);
  if (disk_ioctl(h, IOCTL_DISK_GETINFO, 0, 0, di, sizeof *di, &got) && di->di_total_sectors) { *how = 1; return TRUE; }
  memset(di, 0, sizeof *di);
  if (disk_ioctl(h, DISK_IOCTL_GETINFO, di, sizeof *di, 0, 0, &got) && di->di_total_sectors) { *how = 2; return TRUE; }
  *how = 0;
  return FALSE;
}
BOOL disk_read(HANDLE h, DWORD lba, DWORD nsec, void *buf, DWORD *err)
{
  SG_REQ sg; DWORD got = 0; BOOL ok;
  memset(&sg, 0, sizeof sg);
  sg.sr_start = lba; sg.sr_num_sec = nsec; sg.sr_num_sg = 1;
  sg.sr_sglist[0].sb_buf = buf; sg.sr_sglist[0].sb_len = nsec * 512;
  ok = disk_ioctl(h, IOCTL_DISK_READ, &sg, sizeof sg, 0, 0, &got);
  if (err) *err = ok ? sg.sr_status : GetLastError();
  return ok && sg.sr_status == 0;
}
BOOL disk_read_sg(HANDLE h, DWORD lba, DWORD nsec, void *buf, DWORD num_sg, DWORD *err)
{
  BYTE raw[sizeof(SG_REQ) + 63 * sizeof(SG_BUF)];       /* room for up to 64 SG entries */
  SG_REQ *sg = (SG_REQ *)raw;
  DWORD got = 0, i, per, nin;
  BOOL ok;
  if (num_sg < 1) num_sg = 1;
  if (num_sg > 64) num_sg = 64;
  if (nsec == 0 || nsec % num_sg) { if (err) *err = 87 /* ERROR_INVALID_PARAMETER: caller bug */; return FALSE; }
  per = (nsec / num_sg) * 512;                          /* bytes each entry covers */
  memset(raw, 0, sizeof raw);
  sg->sr_start = lba; sg->sr_num_sec = nsec; sg->sr_num_sg = num_sg; sg->sr_callback = 0;
  for (i = 0; i < num_sg; i++) { sg->sr_sglist[i].sb_buf = (BYTE *)buf + i * per; sg->sr_sglist[i].sb_len = per; }
  nin = sizeof(SG_REQ) + (num_sg - 1) * sizeof(SG_BUF);
  ok = disk_ioctl(h, IOCTL_DISK_READ, sg, nin, 0, 0, &got);
  if (err) *err = ok ? sg->sr_status : GetLastError();
  return ok && sg->sr_status == 0;
}
BOOL disk_profile(HANDLE h, wchar_t *profile, DWORD cap)
{
  STORAGEDEVICEINFO sdi; DWORD got = 0, i;
  memset(&sdi, 0, sizeof sdi);
  sdi.cbSize = sizeof sdi;
  profile[0] = 0;
  if (!disk_ioctl(h, IOCTL_DISK_DEVICE_INFO, &sdi, sizeof sdi, 0, 0, &got)) return FALSE;
  for (i = 0; i + 1 < cap && i < PROFILENAMESIZE && sdi.szProfile[i]; i++) profile[i] = sdi.szProfile[i];
  profile[i] = 0;
  return TRUE;
}
BOOL disk_mmc_query(HANDLE h, DWORD code, void *out, DWORD nout, DWORD *got)
{
  wchar_t prof[PROFILENAMESIZE + 1];
  if (code != MMC_IOCTL_CARD_REGS && code != MMC_IOCTL_ENH_AREA) { SetLastError(5); return FALSE; }
  if (!disk_profile(h, prof, PROFILENAMESIZE + 1) || wcmp_ci(prof, L"MMCDisk") != 0) { SetLastError(50); return FALSE; }
  return DeviceIoControl(h, code, 0, 0, out, nout, got, 0);
}

/* -------------------------------------------------------------------- misc */
DWORD tick(void) { return GetTickCount(); }
void now_str(wchar_t *out, int cap)
{
  SYSTEMTIME st;
  GetSystemTime(&st);
  fmt(out, cap, L"%04u-%02u-%02u %02u:%02u:%02uZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}
