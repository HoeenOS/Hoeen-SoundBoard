import ctypes as C, math, os, struct, subprocess, sys, time, traceback, wave
from ctypes import wintypes as W
H = os.path.expanduser('~'); R = os.environ['REPO']; fails = []
def check(ok, what): print('PASS' if ok else 'FAIL', what, flush=True); ok or fails.append(what)
def level():
    try: return int(open(R + '\\level.txt').read().split()[0])
    except (OSError, ValueError, IndexError): return -2
def shot(name): subprocess.run(['powershell', '-Command', f"Add-Type -AssemblyName System.Windows.Forms, System.Drawing; $p = New-Object System.Drawing.Bitmap 1024, 768; [System.Drawing.Graphics]::FromImage($p).CopyFromScreen(0, 0, 0, 0, $p.Size); $p.Save('{R}\\pictures\\{name}.png')"], creationflags=0x08000000)
u = C.WinDLL('user32', use_last_error=True)
class KI(C.Structure): _fields_ = [('vk', W.WORD), ('scan', W.WORD), ('flags', W.DWORD), ('time', W.DWORD), ('extra', C.c_size_t)]
class IN(C.Structure): _fields_ = [('type', W.DWORD), ('ki', KI), ('pad', C.c_ubyte * 8)]
def key(vk, scan, down): i = IN(1, KI(vk, scan, 0 if down else 2, 0, 0)); u.SendInput(1, C.byref(i), C.sizeof(IN))
from hoeensoundboard import text; text.use('')
from hoeensoundboard import main as m, dialogs, system
from gi.repository import Adw, Gio, GLib, Gtk
def find(widget, kind):
    out = [widget] if isinstance(widget, kind) else []; c = widget.get_first_child()
    while c: out += find(c, kind); c = c.get_next_sibling()
    return out
OWN = H + '\\Music\\Soundboard'; os.makedirs(OWN, exist_ok=True)
for n in ('Airhorn', 'Vine Boom', 'Bruh', 'Drum Roll'):
    with wave.open(f'{OWN}\\{n}.wav', 'wb') as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(48000); w.writeframes(b''.join(struct.pack('<hh', *(int(3277 * math.sin(2 * math.pi * 440 * i / 48000)),) * 2) for i in range(48000)) * 12)
app = m.SoundBoardApp()
def steps():
    yield 4500
    w = app.window(); b = w.board; d = w.get_visible_dialog(); words = lambda: [l.get_label() for l in find(d, Gtk.Label)]
    check(Adw.StyleManager.get_default().get_dark(), 'dark as Windows is'); check(d and 'So That Others Hear Your Sounds' in words(), f'told that there is no microphone yet'); check(not b.settings['outputs'], 'speakers only'); shot('1-missing'); yield 100
    d._install(); t = time.time(); yield 1500; check(not d.get_can_close(), 'installing'); shot('2-installs')
    while not d.get_can_close() and time.time() - t < 60: yield 300; (time.time() - t > 25 and not os.path.exists(R + "\\pictures\\2b-waits.png")) and shot("2b-waits")
    yield 1500; print(f'installed after {time.time() - t:.0f} s'); check('Hoeen Virtual Mic (VB-Audio Virtual Cable)' in words(), f'which one to choose: {words()[1:4]}'); shot('3-choose')
    b.reload(); yield 700; check('CABLE Input' in str(b.settings['outputs']), f'the sounds go into it: {b.settings["outputs"]}'); d.close(); yield 500; check(w.player.output.name.get_label() == 'Hoeen Virtual Mic', 'its button')
    subprocess.Popen(['python', R + '\\rec.py', 'Hoeen Virtual Mic'], cwd=R, env={k: v for k, v in os.environ.items() if not k.startswith('PYTHON')}, creationflags=0x08000000, stderr=open(R + '\\rec.txt', 'w')); yield 4000; quiet = level(); s = {x['name']: x for x in b.sounds()}
    b.set(localVolume=100, remoteVolume=100, sendMicrophone=False); b.call('playSound', s['Airhorn']['id']); yield 1500; check(quiet in (0, 1) and 90 <= level() <= 110, f'the call hears the sound: {quiet} → {level()}'); shot('4-plays'); yield 100
    b.set(remoteVolume=50); yield 900; check(40 <= level() <= 60, f'at 50 %: {level()}'); b.set(remoteVolume=100); b.call('stopSounds'); yield 900; check(level() in (0, 1), f'stopped: {level()}')
    b.change('setShortcut', s['Bruh']['id'], 'KP_End'); b.change('setShortcut', s['Vine Boom']['id'], 'F9'); yield 900
    names = lambda: [p['sound']['name'] for p in b.ask('getPlayingSounds')]
    def pressed(what, want, vk, scan, *held):
        for k in held: key(*k, True)
        key(vk, scan, True); time.sleep(0.04); key(vk, scan, False); time.sleep(0.05)
        for k in held: key(*k, False)
        time.sleep(0.4); got = names(); b.ask('stopSounds'); check(got == want, f'{what}: {got}')
    pressed('number pad 1', ['Bruh'], 0x23, 0x4F); pressed('with Num Lock', ['Bruh'], 0x61, 0x4F); pressed('with Shift and W held', ['Bruh'], 0x23, 0x4F, (0xA0, 0x2A), (0x57, 0x11)); pressed('F9 with Ctrl held', ['Vine Boom'], 0x78, 0x43, (0xA2, 0x1D)); pressed('F8 is nobody’s', [], 0x77, 0x42)
    d = dialogs.Settings(w); d.present(w); yield 900; shot('5-settings'); d.force_close(); yield 300; w.player.output.popup(); yield 700; shot('6-output'); yield 100
run = steps()
def step():
    try: GLib.timeout_add(next(run), step)
    except StopIteration: app.quit()
    except Exception: traceback.print_exc(); fails.append('exception'); app.quit()
    return False
GLib.timeout_add(100, step); app.hold(); app.run([]); print('FAILS', len(fails), fails, flush=True)
