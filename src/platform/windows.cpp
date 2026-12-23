//* Windows: the shortcuts through a keyboard hook, the icon in the tray, the recycle bin
#include "platform.hpp"
#include "shortcuts.hpp"
#include <atomic>
#include <core/global/globals.hpp>
#include <fancy.hpp>
#include <filesystem>
#include <gio/gio.h>
#include <mutex>
#include <thread>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <shellapi.h>

namespace Soundux::Platform
{
    namespace
    {
        constexpr UINT trayMessage = WM_APP + 1;
        constexpr UINT textsMessage = WM_APP + 2;

        //* A shortcut and the key it is on. The number pad by its place: Shift and Num Lock change what its keys mean
        struct Target
        {
            Shortcut shortcut;
            DWORD scan = 0; //* with 0x100 for the second set of keys (the arrows beside the number pad)
            DWORD key = 0;
        };
        std::mutex mutex;
        std::vector<Target> targets;
        std::set<DWORD> held; //* taken and not let go of yet (the hook's own)

        std::atomic<HWND> window = nullptr;
        GMainLoop *mainLoop = nullptr;
        UINT taskbarCreated = 0;
        bool menuOpen = false;

        std::wstring wide(const std::string &text)
        {
            return std::filesystem::path(text).wstring();
        }

        bool find(Target &target)
        {
            static const std::map<std::string, DWORD> pad = {
                {"KP_Delete", 0x53},    {"KP_Decimal", 0x53}, {"KP_Separator", 0x53}, {"KP_Enter", 0x11C},
                {"KP_Divide", 0x135},   {"KP_Multiply", 0x37}, {"KP_Subtract", 0x4A}, {"KP_Add", 0x4E},
            };
            static const DWORD digits[] = {0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49};
            static const std::map<std::string, DWORD> keys = {
                {"Insert", VK_INSERT},     {"Delete", VK_DELETE},         {"Home", VK_HOME},
                {"End", VK_END},           {"Page_Up", VK_PRIOR},         {"Prior", VK_PRIOR},
                {"Page_Down", VK_NEXT},    {"Next", VK_NEXT},             {"Up", VK_UP},
                {"Down", VK_DOWN},         {"Left", VK_LEFT},             {"Right", VK_RIGHT},
                {"Print", VK_SNAPSHOT},    {"Pause", VK_PAUSE},           {"Break", VK_CANCEL},
                {"Scroll_Lock", VK_SCROLL}, {"Menu", VK_APPS},            {"Escape", VK_ESCAPE},
                {"Return", VK_RETURN},     {"Tab", VK_TAB},               {"ISO_Left_Tab", VK_TAB},
                {"BackSpace", VK_BACK},    {"space", VK_SPACE},           {"XF86AudioPlay", VK_MEDIA_PLAY_PAUSE},
                {"XF86AudioStop", VK_MEDIA_STOP}, {"XF86AudioNext", VK_MEDIA_NEXT_TRACK},
                {"XF86AudioPrev", VK_MEDIA_PREV_TRACK}, {"XF86AudioMute", VK_VOLUME_MUTE},
                {"XF86AudioRaiseVolume", VK_VOLUME_UP}, {"XF86AudioLowerVolume", VK_VOLUME_DOWN},
                {"XF86HomePage", VK_BROWSER_HOME}, {"XF86Mail", VK_LAUNCH_MAIL}, {"XF86Search", VK_BROWSER_SEARCH},
                {"XF86Back", VK_BROWSER_BACK}, {"XF86Forward", VK_BROWSER_FORWARD},
            };

            const auto &name = target.shortcut.key;
            if (auto digit = padDigit(name); digit >= 0)
            {
                target.scan = digits[digit];
            }
            else if (auto it = pad.find(name); it != pad.end())
            {
                target.scan = it->second;
            }
            else if (auto it = keys.find(name); it != keys.end())
            {
                target.key = it->second;
            }
            else if (name.size() > 1 && name.front() == 'F' && name.find_first_not_of("0123456789", 1) == std::string::npos)
            {
                auto number = std::stoul(name.substr(1));
                target.key = number >= 1 && number <= 24 ? VK_F1 + number - 1 : 0;
            }
            else if (auto character = characterOf(name); character != 0 && character < 0x10000)
            {
                //* Where the keyboard's language has it
                auto layout = GetKeyboardLayout(0);
                auto key = VkKeyScanExW(static_cast<WCHAR>(character), layout);
                target.key = key == -1 ? 0 : LOBYTE(key);
            }
            return target.scan != 0 || target.key != 0;
        }

        unsigned heldModifiers()
        {
            auto down = [](int key, unsigned modifier) { return GetAsyncKeyState(key) & 0x8000 ? modifier : 0U; };
            return down(VK_SHIFT, Shift) | down(VK_CONTROL, Control) | down(VK_MENU, Alt) | down(VK_LWIN, Super) |
                   down(VK_RWIN, Super);
        }

        //* Every key goes through here before any window or game gets it: as little as possible
        LRESULT CALLBACK onKey(int code, WPARAM message, LPARAM data)
        {
            if (code == HC_ACTION)
            {
                const auto &key = *reinterpret_cast<KBDLLHOOKSTRUCT *>(data);
                auto scan = (key.scanCode & 0xFF) | (key.flags & LLKHF_EXTENDED ? 0x100 : 0);
                auto id = scan ? scan : 0x1000 | key.vkCode;

                if (key.flags & LLKHF_UP)
                {
                    if (held.erase(id))
                    {
                        return 1;
                    }
                }
                else if (held.count(id))
                {
                    return 1; //* It repeats while it is held
                }
                else
                {
                    std::lock_guard lock(mutex);
                    std::vector<const Shortcut *> same;
                    for (const auto &target : targets)
                    {
                        if (target.scan ? target.scan == scan : target.key == key.vkCode)
                        {
                            same.emplace_back(&target.shortcut);
                        }
                    }
                    if (const auto *shortcut = same.empty() ? nullptr : match(same, heldModifiers()); shortcut)
                    {
                        held.insert(id);
                        pressed(shortcut->text);
                        return 1;
                    }
                }
            }
            return CallNextHookEx(nullptr, code, message, data);
        }

        void openWindow()
        {
            wchar_t self[MAX_PATH]{};
            GetModuleFileNameW(nullptr, self, MAX_PATH);
            auto program = std::filesystem::path(self).parent_path().parent_path() / L"Sound Board.exe";
            ShellExecuteW(nullptr, L"open", program.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }

        void showIcon(HWND owner, DWORD action)
        {
            NOTIFYICONDATAW icon{};
            icon.cbSize = sizeof(icon);
            icon.hWnd = owner;
            icon.uID = 1;
            icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            icon.uCallbackMessage = trayMessage;
            icon.hIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                       GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                                       LR_SHARED));
            auto name = wide(Globals::gData.text("name", "Sound Board"));
            name.copy(icon.szTip, ARRAYSIZE(icon.szTip) - 1);
            Shell_NotifyIconW(action, &icon);
        }

        void showMenu(HWND owner)
        {
            auto *menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, wide(Globals::gData.text("open", "Open Sound Board")).c_str());
            AppendMenuW(menu, MF_STRING, 2, wide(Globals::gData.text("stop", "Stop All Sounds")).c_str());
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, 3, wide(Globals::gData.text("quit", "Quit")).c_str());
            SetMenuDefaultItem(menu, 1, FALSE);

            POINT at{};
            GetCursorPos(&at);
            SetForegroundWindow(owner); //* else the menu stays open when somebody clicks elsewhere
            menuOpen = true;
            auto chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, at.x, at.y, 0, owner, nullptr);
            menuOpen = false;
            DestroyMenu(menu);
            if (chosen == 1)
            {
                openWindow();
            }
            else if (chosen == 2)
            {
                Helpers::runOnMainLoop(std::uint64_t(1) << 62, [] { Globals::gGui->stopSounds(); });
            }
            else if (chosen == 3)
            {
                g_main_loop_quit(mainLoop);
            }
        }

        LRESULT CALLBACK onMessage(HWND owner, UINT message, WPARAM wParam, LPARAM lParam)
        {
            if (message == trayMessage)
            {
                if (LOWORD(lParam) == WM_LBUTTONUP)
                {
                    openWindow();
                }
                else if (LOWORD(lParam) == WM_RBUTTONUP)
                {
                    showMenu(owner);
                }
                return 0;
            }
            if (message == textsMessage)
            {
                showIcon(owner, NIM_MODIFY);
                return 0;
            }
            if (message == taskbarCreated && taskbarCreated)
            {
                showIcon(owner, NIM_ADD); //* Explorer started again
                return 0;
            }
            if (message == WM_ENDSESSION && wParam)
            {
                g_main_loop_quit(mainLoop);
                return 0;
            }
            if (message == WM_CLOSE)
            {
                if (menuOpen) //* it needs its window: closed first, then this comes again
                {
                    EndMenu();
                    PostMessageW(owner, WM_CLOSE, 0, 0);
                    return 0;
                }
                showIcon(owner, NIM_DELETE);
                DestroyWindow(owner);
                return 0;
            }
            if (message == WM_DESTROY)
            {
                PostQuitMessage(0);
                return 0;
            }
            return DefWindowProcW(owner, message, wParam, lParam);
        }

        void messages(HANDLE ready)
        {
            WNDCLASSW kind{};
            kind.lpfnWndProc = onMessage;
            kind.hInstance = GetModuleHandleW(nullptr);
            kind.lpszClassName = L"HoeenSoundBoardService";
            RegisterClassW(&kind);
            taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
            //* (a normal window that is never shown: one for messages only isn't told of the end of the session)
            window = CreateWindowW(kind.lpszClassName, L"Hoeen Sound Board", 0, 0, 0, 0, 0, nullptr, nullptr, kind.hInstance,
                                   nullptr);
            showIcon(window, NIM_ADD);

            auto *hook = SetWindowsHookExW(WH_KEYBOARD_LL, onKey, kind.hInstance, 0);
            if (!hook)
            {
                Fancy::fancy.logTime().failure() << "No keyboard hook: " << GetLastError() << std::endl;
            }
            SetEvent(ready);

            MSG message;
            while (GetMessageW(&message, nullptr, 0, 0) > 0)
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (hook)
            {
                UnhookWindowsHookEx(hook);
            }
        }
    } // namespace

    void run(GMainLoop *loop)
    {
        mainLoop = loop;
        auto *ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        //* A thread of its own: a key waits for the hook, whatever the board does meanwhile
        std::thread thread(messages, ready);
        SetThreadPriority(reinterpret_cast<HANDLE>(thread.native_handle()), THREAD_PRIORITY_HIGHEST);
        WaitForSingleObject(ready, INFINITE);
        CloseHandle(ready);

        g_main_loop_run(loop);

        PostMessageW(window, WM_CLOSE, 0, 0);
        thread.join();
    }

    void setShortcuts(const std::set<std::string> &shortcuts)
    {
        std::vector<Target> found;
        for (const auto &text : shortcuts)
        {
            Target target{Shortcut::parse(text)};
            if (find(target))
            {
                found.emplace_back(target);
            }
            else
            {
                Fancy::fancy.logTime().warning() << "No key for the shortcut " << text << std::endl;
            }
        }
        std::lock_guard lock(mutex);
        targets = std::move(found);
    }

    void setTexts()
    {
        if (window)
        {
            PostMessageW(window, textsMessage, 0, 0);
        }
    }

    bool trash(const std::string &path, std::string &message)
    {
        auto from = wide(path);
        from.push_back(L'\0'); //* a list, which ends with two
        SHFILEOPSTRUCTW operation{};
        operation.wFunc = FO_DELETE;
        operation.pFrom = from.c_str();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
        auto result = SHFileOperationW(&operation);
        if (result != 0 || operation.fAnyOperationsAborted)
        {
            message = "error " + std::to_string(result);
            return false;
        }
        return true;
    }

    bool lock(const std::string &)
    {
        CreateMutexW(nullptr, TRUE, L"Local\\HoeenSoundBoardService");
        return GetLastError() != ERROR_ALREADY_EXISTS;
    }
} // namespace Soundux::Platform
