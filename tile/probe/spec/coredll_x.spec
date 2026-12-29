@dll COREDLL.dll
# Extra coredll imports the shared device harness needs, on top of the OpenIHU SDK's
# coredll.spec. Every name here is exported by name by the car's 3.2 SWDL coredll, the
# 3.0 OS coredll and the generic CE7 QEMU coredll.
BOOL DeviceIoControl(HANDLE h, DWORD code, void *in, DWORD nin, void *out, DWORD nout, DWORD *got, void *ovl);
HANDLE OpenStore(LPCWSTR dev);
HANDLE FindFirstStore(STOREINFO *si);
BOOL FindNextStore(HANDLE h, STOREINFO *si);
BOOL FindCloseStore(HANDLE h);
BOOL GetStoreInfo(HANDLE store, STOREINFO *si);
HANDLE FindFirstPartition(HANDLE store, PARTINFO *pi);
BOOL FindNextPartition(HANDLE h, PARTINFO *pi);
BOOL FindClosePartition(HANDLE h);
BOOL CeGetVolumeInfoW(LPCWSTR root, DWORD level, CE_VOLUME_INFO *vi);
BOOL GetDiskFreeSpaceExW(LPCWSTR dir, ULONGLONG *availCaller, ULONGLONG *total, ULONGLONG *free);
BOOL GetVersionExW(OSVERSIONINFOW *vi);
void GlobalMemoryStatus(MEMORYSTATUS *ms);
void GetSystemTime(SYSTEMTIME *st);
LONG RegEnumKeyExW(HANDLE key, DWORD i, LPWSTR name, DWORD *nname, DWORD *res, LPWSTR cls, DWORD *ncls, FILETIME *ft);
LONG RegEnumValueW(HANDLE key, DWORD i, LPWSTR name, DWORD *nname, DWORD *res, DWORD *type, BYTE *data, DWORD *ndata);
BOOL GetFileTime(HANDLE h, FILETIME *c, FILETIME *a, FILETIME *w);
BOOL SetFileTime(HANDLE h, const FILETIME *c, const FILETIME *a, const FILETIME *w);
void *VirtualAlloc(void *addr, DWORD n, DWORD type, DWORD prot);
BOOL VirtualFree(void *addr, DWORD n, DWORD type);
BOOL MoveFileW(LPCWSTR from, LPCWSTR to);
BOOL SetFileAttributesW(LPCWSTR name, DWORD attrs);
# registry: RegSaveKey copies a live hive to a NEW file (fails if the file exists).
# hive-based registry only; roots HKLM/HKCU. Exported by name on car, 3.0 OS and QEMU.
LONG RegSaveKey(HANDLE key, LPCWSTR file, void *sa);
