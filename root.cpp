#include <windows.h>
#include <setupapi.h>
#include <newdev.h>
#include <stdio.h>
int wmain(int, wchar_t **a) { GUID c; wchar_t n[64]; wchar_t id[256] = {}; wcscpy(id, a[1]); if (!SetupDiGetINFClassW(a[2], &c, n, 64, 0)) { printf("inf %lu\n", GetLastError()); return 1; }
  HDEVINFO s = SetupDiCreateDeviceInfoList(&c, 0); SP_DEVINFO_DATA d = {sizeof(d)}; BOOL r = SetupDiCreateDeviceInfoW(s, n, &c, 0, 0, DICD_GENERATE_ID, &d) && SetupDiSetDeviceRegistryPropertyW(s, &d, SPDRP_HARDWAREID, (BYTE *)id, (DWORD)(wcslen(id) + 2) * 2) && SetupDiCallClassInstaller(DIF_REGISTERDEVICE, s, &d); printf("register %d %lu\n", r, GetLastError()); BOOL b; r = UpdateDriverForPlugAndPlayDevicesW(0, id, a[2], INSTALLFLAG_FORCE, &b); printf("driver %d %lx\n", r, GetLastError()); }
