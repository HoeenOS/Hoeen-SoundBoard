/* "Sound Board.exe": the window's program is Python's, which lies beside this one and runs inside it */
#include <windows.h>

#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static wchar_t app[MAX_PATH];

static const wchar_t *in_app(const wchar_t *part)
{
    static wchar_t path[2 * MAX_PATH];
    swprintf(path, ARRAYSIZE(path), L"%ls\\%ls", app, part);
    return path;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE before, PWSTR line, int show)
{
    static wchar_t self[MAX_PATH], script[2 * MAX_PATH], path[32768];
    wchar_t **arguments;
    HMODULE python;
    int (*run)(int, wchar_t **);
    int i;

    GetModuleFileNameW(NULL, self, MAX_PATH);
    wcscpy(app, self);
    *wcsrchr(app, L'\\') = 0;
    SetCurrentProcessExplicitAppUserModelID(L"io.github.hoeenos.SoundBoard");

    /* only what lies beside it counts, whatever Python or GTK is installed besides */
    _wputenv_s(L"PYTHONHOME", app);
    _wputenv_s(L"PYTHONPATH", L"");
    _wputenv_s(L"PYTHONNOUSERSITE", L"1");
    _wputenv_s(L"PYTHONDONTWRITEBYTECODE", L"1");
    _wputenv_s(L"PYTHONUTF8", L"1");
    _wputenv_s(L"GI_TYPELIB_PATH", in_app(L"lib\\girepository-1.0"));
    _wputenv_s(L"XDG_DATA_DIRS", in_app(L"share"));
    _wputenv_s(L"HOEEN_SOUNDBOARD_START", self);
    if (!GetEnvironmentVariableW(L"PATH", path, ARRAYSIZE(path)))
        path[0] = 0;
    {
        static wchar_t with[32768];
        swprintf(with, ARRAYSIZE(with), L"%ls;%ls", in_app(L"bin"), path);
        _wputenv_s(L"PATH", with);
    }
    SetDllDirectoryW(in_app(L"bin"));

    python = LoadLibraryExW(in_app(L"bin\\" PYTHON_DLL), NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    run = python ? (int (*)(int, wchar_t **))(void *)GetProcAddress(python, "Py_Main") : NULL;
    if (!run)
    {
        MessageBoxW(NULL, L"Some of its files are missing. Please install Sound Board again.", L"Sound Board", MB_ICONERROR);
        return 1;
    }

    wcscpy(script, in_app(L"share\\hoeen-soundboard\\start.py"));
    arguments = calloc(__argc + 2, sizeof(*arguments));
    arguments[0] = self;
    arguments[1] = script;
    for (i = 1; i < __argc; i++)
        arguments[i + 1] = __wargv[i];
    return run(__argc + 1, arguments);
}
