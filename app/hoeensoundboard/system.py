"""What every system does in its own way: how the window finds the service, the noise suppression, the shortcuts'
helper, starting with the computer."""

import os
import shutil
import subprocess
import sys
import time

from gi.repository import Gio, GLib

LINUX = sys.platform == 'linux'
WINDOWS = sys.platform == 'win32'
MACOS = sys.platform == 'darwin'

NAME = 'io.github.hoeenos.SoundBoard.Service'
SHARE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))     # …/share/hoeen-soundboard
APPIMAGE = os.environ.get('APPIMAGE') if os.environ.get('APPDIR') else None

# without a session bus the window talks to the service directly (the variable is for tests)
ALONE = not LINUX or bool(os.environ.get('HOEEN_SOUNDBOARD_ALONE'))
ADDRESS = os.path.join(GLib.get_user_state_dir(), 'hoeen-soundboard', 'bus')

# Windows and macOS: no program can play into another one's microphone, a virtual cable does it
CABLE = ALONE and not LINUX
CABLE_NAME, CABLE_MAKER, CABLE_PAGE = (
    ('BlackHole', 'Existential Audio', 'https://existential.audio/blackhole/') if MACOS else
    ('VB-CABLE', 'VB-Audio', 'https://www.vb-cable.com/'))


def _read(path):
    try:
        with open(path, encoding='utf-8') as file:
            return file.read().strip()
    except OSError:
        return ''


VERSION = _read(os.path.join(SHARE, 'VERSION')) or _read(os.path.join(SHARE, '..', 'VERSION')) or '0'
# how it was installed (pacman, rpm, appimage, tar, windows, macos): its packages write this file. Without it the
# updates come from elsewhere, as with Hoeen OS
PACKAGE = _read(os.path.join(SHARE, 'package'))


# ---------- the service ----------

# macOS: the window's application, and in it the service's own (that one asks for the microphone)
MAC_APP = SHARE.split('.app/')[0] + '.app' if MACOS and '.app/' in SHARE else None
MAC_SERVICE = MAC_APP and os.path.join(MAC_APP, 'Contents', 'Helpers', 'Sound Board Service.app')


def service_program():
    name = 'hoeen-soundboard-service' + ('.exe' if WINDOWS else '')
    for folder in (os.environ.get('HOEEN_SOUNDBOARD_BIN'), MAC_SERVICE and os.path.join(MAC_SERVICE, 'Contents', 'MacOS'), os.path.join(SHARE, '..', '..', 'bin'),
                   os.path.join(SHARE, '..', '..', 'lib', 'hoeen-soundboard'), '/usr/lib/hoeen-soundboard'):
        if folder and os.path.isfile(os.path.join(folder, name)):
            return os.path.realpath(os.path.join(folder, name))
    return None


def start_service():
    bundled = APPIMAGE or (LINUX and os.environ.get('HOEEN_SOUNDBOARD_START'))
    command = [bundled, '--service'] if bundled else ['open', '-g', MAC_SERVICE] if MAC_SERVICE else [service_program()]
    if command[0]:
        flags = subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.DETACHED_PROCESS if WINDOWS else 0
        subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         start_new_session=not WINDOWS, creationflags=flags)


def connect():
    """The connection to the service, which starts when it doesn't run"""
    if ALONE:
        for attempt in range(200):
            address = _read(ADDRESS)
            try:
                if address:
                    return Gio.DBusConnection.new_for_address_sync(
                        address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT, None, None)
            except GLib.Error:
                pass
            if attempt == 0:
                start_service()
            time.sleep(0.05)
        raise RuntimeError('The sound board’s service does not start')

    bus = Gio.bus_get_sync(Gio.BusType.SESSION)

    def ask(method, *name):
        return bus.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', method,
                             GLib.Variant('(s)', name) if name else None, None, 0, -1, None).unpack()[0]
    # D-Bus starts it, but where it wasn't told of it (AppImage: maybe the file was moved since)
    if (APPIMAGE or NAME not in ask('ListActivatableNames')) and not ask('NameHasOwner', NAME):
        start_service()
        for _attempt in range(200):
            if ask('NameHasOwner', NAME):
                break
            time.sleep(0.05)
    return bus


def forget_bundle():
    """AppImage and tar.gz: the programs that the window starts from now on get the system's libraries, not these"""
    for name in os.environ.pop('HOEEN_SOUNDBOARD_ENV', '').split():
        os.environ.pop(name, None)
    data = os.environ.pop('HOEEN_SOUNDBOARD_DATA_DIRS', None)
    if data:
        os.environ['XDG_DATA_DIRS'] = data
    elif data is not None:
        os.environ.pop('XDG_DATA_DIRS', None)


def run_program():
    """How this program is started again (after an update)"""
    if APPIMAGE:
        return [APPIMAGE]
    if MAC_APP:
        return ['open', '-n', MAC_APP]
    if starter := os.environ.get('HOEEN_SOUNDBOARD_START'):
        return [starter]
    return [sys.executable, *sys.argv[:1]]


# ---------- the virtual microphone (Windows: VB-CABLE comes with the program) ----------

CABLE_SETUP = os.path.realpath(os.path.join(SHARE, '..', '..', 'bin', 'virtual-microphone.exe'))


def brings_cable():
    return WINDOWS and os.path.exists(CABLE_SETUP)


def waits_for_restart():
    """VB-CABLE is set up, but Windows only starts it with the computer"""
    if not WINDOWS:
        return False
    import winreg
    try:
        winreg.CloseKey(winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SYSTEM\CurrentControlSet\Services\VBAudioVACMME'))
        return True
    except OSError:
        return False


def install_cable():
    """Windows asks for an administrator's permission. Takes its time: returns whether it was allowed"""
    import ctypes
    from ctypes import wintypes

    class Execute(ctypes.Structure):
        _fields_ = [('size', wintypes.DWORD), ('mask', wintypes.ULONG), ('window', wintypes.HWND), ('verb', wintypes.LPCWSTR),
                    ('file', wintypes.LPCWSTR), ('parameters', wintypes.LPCWSTR), ('folder', wintypes.LPCWSTR),
                    ('show', ctypes.c_int), ('instance', wintypes.HINSTANCE), ('list', ctypes.c_void_p),
                    ('kind', wintypes.LPCWSTR), ('key', wintypes.HKEY), ('hotkey', wintypes.DWORD), ('icon', wintypes.HANDLE),
                    ('process', wintypes.HANDLE)]
    execute = Execute(mask=0x40, file=CABLE_SETUP, folder=os.path.dirname(CABLE_SETUP), show=1)    # SEE_MASK_NOCLOSEPROCESS
    execute.size = ctypes.sizeof(execute)
    if not ctypes.windll.shell32.ShellExecuteExW(ctypes.byref(execute)) or not execute.process:
        return False
    process = wintypes.HANDLE(execute.process)
    ctypes.windll.kernel32.WaitForSingleObject(process, 0xFFFFFFFF)
    ctypes.windll.kernel32.CloseHandle(process)
    return True


# ---------- the shortcuts ----------

EXTENSION = 'soundboard-hoeen@hoeenos'


def extension_state(then):
    """Asks GNOME Shell for the extension that takes the shortcuts: 'on', 'off', 'missing' (needs a new login) or
    'install'"""
    if ALONE:
        return      # the service takes the keys itself
    bus = Gio.bus_get_sync(Gio.BusType.SESSION)

    def done(bus, result):
        try:
            info = bus.call_finish(result).unpack()[0]
        except GLib.Error:
            return      # not GNOME Shell: nothing to say
        state = 'missing' if not info else 'on' if int(info.get('state', 0)) == 1 else 'off'
        if state == 'missing' and APPIMAGE and not os.path.isdir(_extension_folder()):
            state = 'install'
        then(state)
    bus.call('org.gnome.Shell', '/org/gnome/Shell', 'org.gnome.Shell.Extensions', 'GetExtensionInfo',
             GLib.Variant('(s)', (EXTENSION,)), None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None, done)


def _extension_folder():
    return os.path.join(GLib.get_user_data_dir(), 'gnome-shell', 'extensions', EXTENSION)


def enable_extension():
    Gio.bus_get_sync(Gio.BusType.SESSION).call(
        'org.gnome.Shell', '/org/gnome/Shell', 'org.gnome.Shell.Extensions', 'EnableExtension',
        GLib.Variant('(s)', (EXTENSION,)), None, Gio.DBusCallFlags.NO_AUTO_START, 3000, None, None)


def install_extension():
    """For the AppImage, which installs nothing by itself: the extension, and D-Bus learns how to start the service"""
    follow_appimage(True)
    shell = Gio.Settings.new('org.gnome.shell')
    on = shell.get_strv('enabled-extensions')
    if EXTENSION not in on:
        shell.set_strv('enabled-extensions', [*on, EXTENSION])
        Gio.Settings.sync()


def follow_appimage(install=False):
    """Also after an update or when the file was moved"""
    if not APPIMAGE or not (install or os.path.isdir(_extension_folder())):
        return
    shutil.copytree(os.path.join(SHARE, '..', 'gnome-shell', 'extensions', EXTENSION), _extension_folder(),
                    dirs_exist_ok=True)
    services = os.path.join(GLib.get_user_data_dir(), 'dbus-1', 'services')
    os.makedirs(services, exist_ok=True)
    with open(os.path.join(services, f'{NAME}.service'), 'w', encoding='utf-8') as file:
        file.write(f'[D-BUS Service]\nName={NAME}\nExec="{APPIMAGE}" --service\n')


# ---------- the noise suppression (Linux; elsewhere the service does it itself: a setting) ----------

CLEAN_MICROPHONE = 'hoeen-clean-microphone.service'


def has_clean_microphone():
    return CABLE or (LINUX and any(
        os.path.exists(os.path.join(folder, 'systemd', 'user', CLEAN_MICROPHONE))
        for folder in ('/usr/lib', '/etc', GLib.get_user_data_dir(), GLib.get_user_config_dir())))


def clean_microphone():
    """Whether the noise suppression runs (WirePlumber puts it between the microphone and the apps)"""
    return subprocess.run(['systemctl', '--user', '--quiet', 'is-active', CLEAN_MICROPHONE], check=False).returncode == 0


def set_clean_microphone(wanted, then):
    def done(process, result):
        process.wait_finish(result)
        then(process.get_successful() and clean_microphone() == wanted)
    Gio.Subprocess.new(['systemctl', '--user', 'enable' if wanted else 'disable', '--now', CLEAN_MICROPHONE],
                       Gio.SubprocessFlags.STDOUT_SILENCE | Gio.SubprocessFlags.STDERR_SILENCE).wait_async(None, done)


# ---------- starting with the computer (Windows, macOS: nobody else starts the service there) ----------

_RUN = r'Software\Microsoft\Windows\CurrentVersion\Run'
_AGENT = os.path.expanduser('~/Library/LaunchAgents/io.github.hoeenos.SoundBoard.plist')


def starts_with_computer():
    if WINDOWS:
        import winreg
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, _RUN) as key:
                return bool(winreg.QueryValueEx(key, 'HoeenSoundBoard')[0])
        except OSError:
            return False
    return os.path.exists(_AGENT)


def start_with_computer(wanted):
    program = service_program()
    if WINDOWS:
        import winreg
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, _RUN) as key:
            if wanted:
                winreg.SetValueEx(key, 'HoeenSoundBoard', 0, winreg.REG_SZ, f'"{program}"')
            else:
                try:
                    winreg.DeleteValue(key, 'HoeenSoundBoard')
                except OSError:
                    pass
        return
    if wanted:
        import plistlib
        os.makedirs(os.path.dirname(_AGENT), exist_ok=True)
        with open(_AGENT, 'wb') as file:
            plistlib.dump({'Label': 'io.github.hoeenos.SoundBoard', 'ProgramArguments': [program], 'RunAtLoad': True}, file)
    elif os.path.exists(_AGENT):
        os.remove(_AGENT)
