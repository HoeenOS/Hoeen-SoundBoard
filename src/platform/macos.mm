//* macOS: the shortcuts through Carbon's hot keys (they need no permission), the icon in the menu bar, the trash
#include "platform.hpp"
#include "shortcuts.hpp"
#include <core/global/globals.hpp>
#include <fancy.hpp>
#include <fcntl.h>
#include <sys/file.h>
#include <thread>
#include <vector>

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

using namespace Soundux;

namespace
{
    GMainLoop *mainLoop = nullptr;
    //* (all of these on the main thread only)
    std::vector<EventHotKeyRef> taken;
    std::vector<std::string> meaning; //* a hot key's number → its shortcut
    std::set<std::string> wanted;
    bool running = false;

    NSString *text(const char *key, const char *english)
    {
        return [NSString stringWithUTF8String:Globals::gData.text(key, english).c_str()];
    }
} // namespace

@interface BoardMenu : NSObject
@property(strong) NSStatusItem *item;
- (void)build;
@end

@implementation BoardMenu
- (void)build
{
    if (!self.item)
    {
        self.item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
        self.item.button.image = [NSImage imageWithSystemSymbolName:@"speaker.wave.2.fill" accessibilityDescription:nil];
    }
    auto *menu = [NSMenu new];
    [menu addItemWithTitle:text("open", "Open Sound Board") action:@selector(open) keyEquivalent:@""].target = self;
    [menu addItemWithTitle:text("stop", "Stop All Sounds") action:@selector(stop) keyEquivalent:@""].target = self;
    [menu addItem:NSMenuItem.separatorItem];
    [menu addItemWithTitle:text("quit", "Quit") action:@selector(quit) keyEquivalent:@""].target = self;
    self.item.menu = menu;
    self.item.button.toolTip = text("name", "Sound Board");
}
- (void)open
{
    //* The service's own small application is inside the window's: Sound Board.app/Contents/Helpers/….app
    NSString *program = nil;
    for (auto *path = NSBundle.mainBundle.bundlePath; path.length > 1; path = path.stringByDeletingLastPathComponent)
    {
        if ([path.pathExtension isEqualToString:@"app"])
        {
            program = path;
        }
    }
    if (program)
    {
        [NSWorkspace.sharedWorkspace openApplicationAtURL:[NSURL fileURLWithPath:program]
                                            configuration:NSWorkspaceOpenConfiguration.configuration
                                        completionHandler:nil];
    }
}
- (void)stop
{
    Helpers::runOnMainLoop(std::uint64_t(1) << 62, [] { Globals::gGui->stopSounds(); });
}
- (void)quit
{
    g_main_loop_quit(mainLoop);
}
@end

namespace
{
    BoardMenu *menu = nil;

    //* The keys by their place on the keyboard; what types a character is looked up in the keyboard's language
    int keyCode(const std::string &name)
    {
        static const int digits[] = {kVK_ANSI_Keypad0, kVK_ANSI_Keypad1, kVK_ANSI_Keypad2, kVK_ANSI_Keypad3,
                                     kVK_ANSI_Keypad4, kVK_ANSI_Keypad5, kVK_ANSI_Keypad6, kVK_ANSI_Keypad7,
                                     kVK_ANSI_Keypad8, kVK_ANSI_Keypad9};
        static const int functions[] = {kVK_F1,  kVK_F2,  kVK_F3,  kVK_F4,  kVK_F5,  kVK_F6,  kVK_F7,
                                        kVK_F8,  kVK_F9,  kVK_F10, kVK_F11, kVK_F12, kVK_F13, kVK_F14,
                                        kVK_F15, kVK_F16, kVK_F17, kVK_F18, kVK_F19, kVK_F20};
        static const std::map<std::string, int> keys = {
            {"KP_Decimal", kVK_ANSI_KeypadDecimal},   {"KP_Delete", kVK_ANSI_KeypadDecimal},
            {"KP_Separator", kVK_ANSI_KeypadDecimal}, {"KP_Enter", kVK_ANSI_KeypadEnter},
            {"KP_Divide", kVK_ANSI_KeypadDivide},     {"KP_Multiply", kVK_ANSI_KeypadMultiply},
            {"KP_Subtract", kVK_ANSI_KeypadMinus},    {"KP_Add", kVK_ANSI_KeypadPlus},
            {"KP_Equal", kVK_ANSI_KeypadEquals},      {"Clear", kVK_ANSI_KeypadClear},
            {"Home", kVK_Home},      {"End", kVK_End},             {"Page_Up", kVK_PageUp},   {"Prior", kVK_PageUp},
            {"Page_Down", kVK_PageDown}, {"Next", kVK_PageDown},   {"Up", kVK_UpArrow},       {"Down", kVK_DownArrow},
            {"Left", kVK_LeftArrow}, {"Right", kVK_RightArrow},    {"Return", kVK_Return},    {"Tab", kVK_Tab},
            {"BackSpace", kVK_Delete}, {"Delete", kVK_ForwardDelete}, {"Escape", kVK_Escape}, {"space", kVK_Space},
            {"Insert", kVK_Help},
        };

        if (auto digit = Platform::padDigit(name); digit >= 0)
        {
            return digits[digit];
        }
        if (auto it = keys.find(name); it != keys.end())
        {
            return it->second;
        }
        if (name.size() > 1 && name.front() == 'F' && name.find_first_not_of("0123456789", 1) == std::string::npos)
        {
            auto number = std::stoul(name.substr(1));
            return number >= 1 && number <= std::size(functions) ? functions[number - 1] : -1;
        }

        auto character = Platform::characterOf(name);
        if (character == 0 || character >= 0x10000)
        {
            return -1;
        }
        int found = -1;
        auto *source = TISCopyCurrentKeyboardLayoutInputSource();
        auto data = static_cast<CFDataRef>(TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData));
        for (int code = 0; data && code < 128 && found < 0; code++)
        {
            UInt32 dead = 0;
            UniCharCount length = 0;
            UniChar typed[4]{};
            UCKeyTranslate(reinterpret_cast<const UCKeyboardLayout *>(CFDataGetBytePtr(data)), static_cast<UInt16>(code),
                           kUCKeyActionDown, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysMask, &dead, 4, &length, typed);
            if (length == 1 && typed[0] == character)
            {
                found = code;
            }
        }
        CFRelease(source);
        return found;
    }

    void takeKeys()
    {
        for (auto *key : taken)
        {
            UnregisterEventHotKey(key);
        }
        taken.clear();
        meaning.clear();

        std::map<int, std::vector<Platform::Shortcut>> byKey;
        for (const auto &one : wanted)
        {
            auto shortcut = Platform::Shortcut::parse(one);
            if (auto code = keyCode(shortcut.key); code >= 0)
            {
                byKey[code].emplace_back(shortcut);
            }
            else
            {
                Fancy::fancy.logTime().warning() << "No key for the shortcut " << one << std::endl;
            }
        }
        //* A hot key wants exactly its modifiers held: taken with every mix of them, what each means says match()
        for (const auto &[code, shortcuts] : byKey)
        {
            std::vector<const Platform::Shortcut *> same;
            for (const auto &shortcut : shortcuts)
            {
                same.emplace_back(&shortcut);
            }
            for (unsigned held = 0; held < 16; held++)
            {
                const auto *shortcut = Platform::match(same, held);
                if (!shortcut)
                {
                    continue;
                }
                UInt32 modifiers = (held & Platform::Shift ? shiftKey : 0) | (held & Platform::Control ? controlKey : 0) |
                                   (held & Platform::Alt ? optionKey : 0) | (held & Platform::Super ? cmdKey : 0);
                EventHotKeyRef key = nullptr;
                EventHotKeyID id{'HoSB', static_cast<UInt32>(meaning.size())};
                if (RegisterEventHotKey(static_cast<UInt32>(code), modifiers, id, GetEventDispatcherTarget(), 0, &key) == noErr)
                {
                    taken.emplace_back(key);
                    meaning.emplace_back(shortcut->text);
                }
            }
        }
    }

    OSStatus onHotKey(EventHandlerCallRef, EventRef event, void *)
    {
        EventHotKeyID id{};
        GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(id), nullptr, &id);
        if (id.id < meaning.size())
        {
            Platform::pressed(meaning[id.id]);
        }
        return noErr;
    }
} // namespace

namespace Soundux::Platform
{
    void run(GMainLoop *loop)
    {
        mainLoop = loop;
        @autoreleasepool
        {
            [NSApplication sharedApplication];
            NSApp.activationPolicy = NSApplicationActivationPolicyAccessory; //* in the menu bar, not in the Dock
            menu = [BoardMenu new];
            [menu build];

            EventTypeSpec kind{kEventClassKeyboard, kEventHotKeyPressed};
            InstallEventHandler(GetEventDispatcherTarget(), onHotKey, 1, &kind, nullptr, nullptr);
            running = true;
            takeKeys();

            //* macOS wants its events on the first thread: the board's own loop runs beside it
            std::thread thread([loop] {
                g_main_loop_run(loop);
                dispatch_async(dispatch_get_main_queue(), ^{
                  [NSApp stop:nil];
                  //* it looks only after the next event
                  [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                                      location:NSZeroPoint
                                                 modifierFlags:0
                                                     timestamp:0
                                                  windowNumber:0
                                                       context:nil
                                                       subtype:0
                                                         data1:0
                                                         data2:0]
                           atStart:YES];
                });
            });
            [NSApp run];
            thread.join();
        }
    }

    void setShortcuts(const std::set<std::string> &shortcuts)
    {
        auto copy = shortcuts; //* (a block keeps a reference as one)
        dispatch_async(dispatch_get_main_queue(), ^{
          wanted = copy;
          if (running)
          {
              takeKeys();
          }
        });
    }

    void setTexts()
    {
        dispatch_async(dispatch_get_main_queue(), ^{
          [menu build];
        });
    }

    bool trash(const std::string &path, std::string &message)
    {
        @autoreleasepool
        {
            NSError *error = nil;
            auto *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];
            if ([NSFileManager.defaultManager trashItemAtURL:url resultingItemURL:nil error:&error])
            {
                return true;
            }
            message = error.localizedDescription.UTF8String;
            return false;
        }
    }

    bool lock(const std::string &folder)
    {
        auto file = ::open((folder + "/service.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        return file >= 0 && ::flock(file, LOCK_EX | LOCK_NB) == 0;
    }
} // namespace Soundux::Platform
