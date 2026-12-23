# driver: the installed program with an old version's number updates itself from GitHub
import os, sys, tempfile, time
log = open(os.path.join(tempfile.gettempdir(), 'update-test.txt'), 'w', buffering=1)
from hoeensoundboard import text; text.use('')
from hoeensoundboard import system, main as m
from gi.repository import GLib
system.VERSION = '1.0.0'; app = m.SoundBoardApp(); up = app.updates; state = {'last': None, 'asked': False}
up.connect('failed', lambda _u, e: log.write(f'failed: {e!r}\n')); up.connect('installed', lambda _u: (log.write('installed\n'), system.MACOS and app.restart()))
def look():
    now = (up.busy, up.version, up.progress // 25)
    if now != state['last']: log.write(f'{time.time():.0f} {now}\n'); state['last'] = now
    if not up.busy and not up.version: up.look()
    elif up.version and not up.busy and not state['asked']: state['asked'] = True; log.write('install\n'); up.install()
    return True
GLib.timeout_add(500, look)
status = app.run([sys.argv[0]]); log.write(f'ended {status} again={app.again}\n')
if app.again:
    import subprocess; text.give_back(); subprocess.Popen(system.run_program())
sys.exit(status)
