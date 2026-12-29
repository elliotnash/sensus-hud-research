/* Windows CE 6/7 storage declarations used by the ihu-dump tools.
 * Hand-written from the public CE documentation (diskio.h / storemgr.h layouts).
 *
 * READ-ONLY BY DESIGN: write/format IOCTLs are deliberately not defined here,
 * and tools/check-readonly.sh fails the build if any source mentions them. */
#pragma once
#include <ihu/ihu.h>

typedef unsigned long long ULONGLONG;
typedef ULONGLONG SECTORNUM;

#define CE_CTL_CODE(t, f, m, a) (((DWORD)(t) << 16) | ((DWORD)(a) << 14) | ((DWORD)(f) << 2) | (DWORD)(m))
#define CE_FILE_DEVICE_DISK 7
#define CE_METHOD_BUFFERED 0
#define CE_FILE_ANY_ACCESS 0
#define CE_FILE_READ_ACCESS 1

/* CE 5+ disk IOCTLs (DISK_INFO in lpOutBuffer, SG_REQ in lpInBuffer) */
#define IOCTL_DISK_GETINFO  CE_CTL_CODE(CE_FILE_DEVICE_DISK, 0x700, CE_METHOD_BUFFERED, CE_FILE_ANY_ACCESS)  /* 0x71C00 */
#define IOCTL_DISK_READ     CE_CTL_CODE(CE_FILE_DEVICE_DISK, 0x702, CE_METHOD_BUFFERED, CE_FILE_READ_ACCESS) /* 0x75C08 */
#define IOCTL_DISK_GETNAME  CE_CTL_CODE(CE_FILE_DEVICE_DISK, 0x708, CE_METHOD_BUFFERED, CE_FILE_ANY_ACCESS)  /* 0x71C20: folder name, lpOutBuffer */
#define IOCTL_DISK_DEVICE_INFO CE_CTL_CODE(CE_FILE_DEVICE_DISK, 0x600, CE_METHOD_BUFFERED, CE_FILE_ANY_ACCESS) /* 0x71800: STORAGEDEVICEINFO in lpInBuffer (80 bytes) */
/* Volvo/Mitsubishi mmc.dll custom queries, read-only (checked in Ghidra, car SWDL 09.54):
 *   0x24000: lpOutBuffer 120 bytes = cached CID (40) + CSD (80) from mmcbus
 *   0x3C000: lpOutBuffer >= 12 bytes = {enh area enabled, ENH_START_ADDR, size} from cached EXT_CSD
 * Only ever sent to a DSK whose DEVICE_INFO profile is "MMCDisk": twcache.dll passes unknown
 * codes to the wrapped driver, and k.ata_hdd.dll has its own (dangerous) private codes.
 * NEVER mmc.dll's enhanced-area IOCTL (device type 4, function 0): it programs EXT_CSD
 * partitioning, which is one-time. Code and details: dump-research/device-notes.md. */
#define MMC_IOCTL_CARD_REGS 0x24000
#define MMC_IOCTL_ENH_AREA  0x3C000
/* pre-CE5 codes many block drivers still accept (DISK_INFO in lpInBuffer) */
#define DISK_IOCTL_GETINFO 1
#define DISK_IOCTL_READ    2

typedef struct {
  DWORD di_total_sectors;
  DWORD di_bytes_per_sect;
  DWORD di_cylinders;
  DWORD di_heads;
  DWORD di_sectors;
  DWORD di_flags;
} DISK_INFO;

typedef struct { BYTE *sb_buf; DWORD sb_len; } SG_BUF;
typedef struct {
  DWORD sr_start;      /* first sector */
  DWORD sr_num_sec;    /* sector count */
  DWORD sr_num_sg;     /* entries in sr_sglist */
  DWORD sr_status;     /* driver writes ERROR_SUCCESS / error here */
  void *sr_callback;
  SG_BUF sr_sglist[1];
} SG_REQ;

#define PROFILENAMESIZE 32
typedef struct {
  DWORD cbSize;
  wchar_t szProfile[PROFILENAMESIZE];
  DWORD dwDeviceClass;
  DWORD dwDeviceType;
  DWORD dwDeviceFlags;
} STORAGEDEVICEINFO;

#define DEVICENAMESIZE 8
#define STORENAMESIZE 32
#define PARTITIONNAMESIZE 32
#define FILESYSNAMESIZE 32
#define VOLUMENAMESIZE 64

typedef struct {
  DWORD cbSize;
  wchar_t szDeviceName[DEVICENAMESIZE];
  wchar_t szStoreName[STORENAMESIZE];
  DWORD dwDeviceClass;
  DWORD dwDeviceType;
  STORAGEDEVICEINFO sdi;
  DWORD dwDeviceFlags;
  SECTORNUM snNumSectors;
  DWORD dwBytesPerSector;
  SECTORNUM snFreeSectors;
  SECTORNUM snBiggestPartCreatable;
  FILETIME ftCreated;
  FILETIME ftLastModified;
  DWORD dwAttributes;
  DWORD dwPartitionCount;
  DWORD dwMountCount;
} STOREINFO;

typedef struct {
  DWORD cbSize;
  wchar_t szPartitionName[PARTITIONNAMESIZE];
  wchar_t szFileSys[FILESYSNAMESIZE];
  wchar_t szVolumeName[VOLUMENAMESIZE];
  SECTORNUM snNumSectors;
  FILETIME ftCreated;
  FILETIME ftLastModified;
  DWORD dwAttributes;
  BYTE bPartType;
} PARTINFO;

typedef struct {
  DWORD cbSize;
  DWORD dwAttributes;
  DWORD dwFlags;
  DWORD dwBlockSize;
  wchar_t szStoreName[STORENAMESIZE];
  wchar_t szPartitionName[PARTITIONNAMESIZE];
} CE_VOLUME_INFO;
#define CeVolumeInfoLevelStandard 0

typedef struct {
  DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
  wchar_t szCSDVersion[128];
} OSVERSIONINFOW;

typedef struct {
  DWORD dwLength, dwMemoryLoad, dwTotalPhys, dwAvailPhys, dwTotalPageFile, dwAvailPageFile,
        dwTotalVirtual, dwAvailVirtual;
} MEMORYSTATUS;

typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;

typedef struct { DWORD lo, hi; } ULARGE_INTEGER_PARTS;

#define FILE_ATTRIBUTE_TEMPORARY 0x100   /* CE: set on mount-point folders */
#define FILE_FLAG_NO_BUFFERING 0x20000000u
#define FILE_FLAG_WRITE_THROUGH 0x80000000u
#define ERROR_NO_MORE_ITEMS 259
#define ERROR_INSUFFICIENT_BUFFER 122
#define KEY_READ 0x20019
#define HKEY_CLASSES_ROOT_ ((HANDLE)0x80000000)

/* compile-time layout checks (MS ABI: 64-bit members 8-aligned) */
_Static_assert(sizeof(DISK_INFO) == 24, "DISK_INFO");
_Static_assert(sizeof(SG_REQ) == 28, "SG_REQ");
_Static_assert(sizeof(STORAGEDEVICEINFO) == 80, "STORAGEDEVICEINFO");
_Static_assert(sizeof(STOREINFO) == 240, "STOREINFO");
_Static_assert(sizeof(PARTINFO) == 296, "PARTINFO");

/* generated from device/spec/coredll_x.spec; needs the types above */
#include "imports_coredll_x.h"
