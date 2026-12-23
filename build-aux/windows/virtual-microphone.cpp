/* "virtual-microphone.exe": sets up VB-CABLE by VB-Audio (www.vb-cable.com, donationware), the virtual cable that a call
   hears as a microphone. The only part of the sound board that needs an administrator, and nothing else happens here:
   its own setup runs, its microphone gets a name one finds in Discord's list (what everybody can do in Windows' sound
   settings; "(VB-Audio Virtual Cable)" stays behind it), and the speakers and the microphone that were the standard ones
   are so again: Windows likes to take every new one.
     virtual-microphone.exe            0: it is there, 1: failed, 2: there after a restart
     virtual-microphone.exe /remove    takes VB-CABLE away again */
#include <windows.h>

#include <initguid.h>

#include <functiondiscoverykeys_devpkey.h>
#include <mmdeviceapi.h>
#include <sddl.h>
#include <shlobj.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

static const wchar_t *const CABLE = L"VB-Audio Virtual Cable";
static const wchar_t *const NAME = L"Hoeen Virtual Mic";

/* Not documented, but what every program that switches the speakers has used since Windows 7 */
DEFINE_GUID(CLSID_PolicyConfig, 0x870af99c, 0x171d, 0x4f9e, 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9);
DEFINE_GUID(IID_IPolicyConfig, 0xf8679f50, 0x850a, 0x41cf, 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8);
struct IPolicyConfig : IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode() = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue() = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(const wchar_t *id, ERole role) = 0;
};

static FILE *log_file;
static void note(const wchar_t *format, ...)
{
    if (!log_file)
        return;
    va_list arguments;
    va_start(arguments, format);
    vfwprintf(log_file, format, arguments);
    va_end(arguments);
    fputwc(L'\n', log_file);
    fflush(log_file);
}

static IMMDeviceEnumerator *devices;

static void property(IMMDevice *device, const PROPERTYKEY &key, wchar_t *text, size_t size)
{
    IPropertyStore *store;
    PROPVARIANT value;
    *text = 0;
    if (FAILED(device->OpenPropertyStore(STGM_READ, &store)))
        return;
    PropVariantInit(&value);
    if (SUCCEEDED(store->GetValue(key, &value)) && value.vt == VT_LPWSTR)
        lstrcpynW(text, value.pwszVal, static_cast<int>(size));
    PropVariantClear(&value);
    store->Release();
}

static bool is_cable(IMMDevice *device)
{
    wchar_t name[256];
    property(device, PKEY_DeviceInterface_FriendlyName, name, ARRAYSIZE(name));
    return wcsstr(name, CABLE) != nullptr;
}

/* The end of the cable that is heard as a microphone (eCapture) or played into (eRender) */
static IMMDevice *find_cable(EDataFlow flow)
{
    IMMDeviceCollection *all;
    IMMDevice *found = nullptr;
    UINT count = 0;
    if (FAILED(devices->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &all)))
        return nullptr;
    all->GetCount(&count);
    for (UINT i = 0; i < count && !found; i++)
    {
        IMMDevice *device;
        if (FAILED(all->Item(i, &device)))
            continue;
        if (is_cable(device))
            found = device;
        else
            device->Release();
    }
    all->Release();
    return found;
}

static bool give_name(IMMDevice *microphone)
{
    IPropertyStore *store;
    PROPVARIANT value;
    wchar_t name[256];
    HRESULT result = microphone->OpenPropertyStore(STGM_READWRITE, &store);
    if (SUCCEEDED(result))
    {
        value.vt = VT_LPWSTR;
        value.pwszVal = const_cast<wchar_t *>(NAME);
        result = store->SetValue(PKEY_Device_DeviceDesc, value);
        if (SUCCEEDED(result))
            result = store->Commit();
        store->Release();
    }
    property(microphone, PKEY_Device_FriendlyName, name, ARRAYSIZE(name));
    note(L"name: %08lx, now \"%ls\"", static_cast<unsigned long>(result), name);
    return SUCCEEDED(result);
}

static const EDataFlow FLOWS[] = {eRender, eCapture};
static const ERole ROLES[] = {eConsole, eMultimedia, eCommunications};
static wchar_t *standard[2][3];

static void remember_standard()
{
    for (int flow = 0; flow < 2; flow++)
        for (int role = 0; role < 3; role++)
        {
            IMMDevice *device;
            if (FAILED(devices->GetDefaultAudioEndpoint(FLOWS[flow], ROLES[role], &device)))
                continue; /* there is none: then the cable may be it */
            device->GetId(&standard[flow][role]);
            device->Release();
        }
}
static void restore_standard()
{
    IPolicyConfig *policy;
    if (FAILED(CoCreateInstance(CLSID_PolicyConfig, nullptr, CLSCTX_ALL, IID_IPolicyConfig, reinterpret_cast<void **>(&policy))))
        return;
    for (int flow = 0; flow < 2; flow++)
        for (int role = 0; role < 3; role++)
        {
            IMMDevice *device;
            wchar_t *id = nullptr;
            if (!standard[flow][role] || FAILED(devices->GetDefaultAudioEndpoint(FLOWS[flow], ROLES[role], &device)))
                continue;
            device->GetId(&id);
            if (id && wcscmp(id, standard[flow][role]) != 0)
            {
                HRESULT result = policy->SetDefaultEndpoint(standard[flow][role], ROLES[role]);
                note(L"standard %d/%d is the old one again: %08lx", flow, role, static_cast<unsigned long>(result));
            }
            CoTaskMemFree(id);
            device->Release();
        }
    policy->Release();
}

/* Its setup and driver, in a folder that only administrators can change: this program runs with their rights */
static wchar_t folder[MAX_PATH];
static bool copy_pack()
{
    wchar_t self[MAX_PATH], pack[MAX_PATH + 64], from[2 * MAX_PATH], to[2 * MAX_PATH], windows[MAX_PATH];
    WIN32_FIND_DATAW file;
    SECURITY_ATTRIBUTES rights = {sizeof(rights), nullptr, FALSE};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    *wcsrchr(self, L'\\') = 0;
    swprintf(pack, ARRAYSIZE(pack), L"%ls\\..\\share\\vb-cable", self);
    GetSystemWindowsDirectoryW(windows, MAX_PATH);
    swprintf(folder, ARRAYSIZE(folder), L"%ls\\Temp\\hoeen-vb-cable-%lu", windows, GetCurrentProcessId());
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;BA)(A;OICI;FA;;;SY)", SDDL_REVISION_1,
                                                              &rights.lpSecurityDescriptor, nullptr) ||
        !CreateDirectoryW(folder, &rights))
    {
        note(L"folder: error %lu", GetLastError());
        return false;
    }
    LocalFree(rights.lpSecurityDescriptor);
    swprintf(from, ARRAYSIZE(from), L"%ls\\*", pack);
    HANDLE search = FindFirstFileW(from, &file);
    if (search == INVALID_HANDLE_VALUE)
        return false;
    bool good = true;
    do
    {
        if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        swprintf(from, ARRAYSIZE(from), L"%ls\\%ls", pack, file.cFileName);
        swprintf(to, ARRAYSIZE(to), L"%ls\\%ls", folder, file.cFileName);
        good = CopyFileW(from, to, TRUE) && good;
    } while (FindNextFileW(search, &file));
    FindClose(search);
    return good;
}
static void delete_pack()
{
    wchar_t path[2 * MAX_PATH];
    WIN32_FIND_DATAW file;
    swprintf(path, ARRAYSIZE(path), L"%ls\\*", folder);
    HANDLE search = FindFirstFileW(path, &file);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        swprintf(path, ARRAYSIZE(path), L"%ls\\%ls", folder, file.cFileName);
        DeleteFileW(path);
    } while (FindNextFileW(search, &file));
    FindClose(search);
    RemoveDirectoryW(folder);
}
static bool run_setup(const wchar_t *what)
{
    wchar_t line[2 * MAX_PATH];
    STARTUPINFOW start = {};
    PROCESS_INFORMATION process;
    DWORD code = 1;
    if (!copy_pack())
    {
        delete_pack();
        return false;
    }
    start.cb = sizeof(start);
    swprintf(line, ARRAYSIZE(line), L"\"%ls\\VBCABLE_Setup_x64.exe\" %ls -h", folder, what);
    bool ran = CreateProcessW(nullptr, line, nullptr, nullptr, FALSE, 0, nullptr, folder, &start, &process);
    if (ran)
    {
        /* (Windows may ask whether it trusts VB-Audio: as long as somebody needs to answer) */
        WaitForSingleObject(process.hProcess, 10 * 60 * 1000);
        GetExitCodeProcess(process.hProcess, &code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    note(L"setup %ls: %ls, %lu", what, ran ? L"ran" : L"did not start", ran ? code : GetLastError());
    delete_pack();
    return ran;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR line, int)
{
    wchar_t path[MAX_PATH + 64];
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, path) == S_OK)
    {
        wcscat(path, L"\\hoeen-soundboard");
        CreateDirectoryW(path, nullptr);
        wcscat(path, L"\\virtual-microphone.log");
        log_file = _wfopen(path, L"w");
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) ||
        FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                reinterpret_cast<void **>(&devices))))
        return 1;
    if (wcsstr(line, L"/remove"))
        return run_setup(L"-u") ? 0 : 1;

    if (IMMDevice *microphone = find_cable(eCapture))
    {
        note(L"it is there already"); /* its name may be the user's own: left alone */
        microphone->Release();
        return 0;
    }
    remember_standard();
    if (!run_setup(L"-i"))
        return 1;
    IMMDevice *microphone = nullptr, *cable = nullptr;
    for (int i = 0; i < 80 && !(microphone && cable); i++)
    {
        Sleep(250);
        if (!microphone)
            microphone = find_cable(eCapture);
        if (!cable)
            cable = find_cable(eRender);
    }
    if (!microphone)
    {
        note(L"it is not there yet");
        return 2;
    }
    give_name(microphone);
    for (int i = 0; i < 6; i++) /* Windows takes a moment to make it the standard one */
    {
        restore_standard();
        Sleep(500);
    }
    note(L"done");
    return 0;
}
