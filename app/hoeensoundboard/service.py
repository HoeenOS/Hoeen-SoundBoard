"""The sound board's service (io.github.hoeenos.SoundBoard.Service): it plays the sounds and keeps the folders,
shortcuts and settings; D-Bus starts it when it doesn't run."""

import json

from gi.repository import Gio, GLib, GObject

from .system import ALONE, NAME, connect
from .text import N_, _

PATH = '/io/github/hoeenos/SoundBoard/Service'

# Enums::ErrorCode
ERRORS = {
    0: N_('The sound could not be played'),
    1: N_('The position could not be changed'),
    2: N_('The sound could not be paused'),
    3: N_('The sound could not be repeated'),
    4: N_('The sound could not be resumed'),
    5: N_('The sound could not be sent to the app'),
    6: N_('The sound’s file is gone'),
    7: N_('The folder does not exist'),
    8: N_('The folder is gone'),
    9: N_('The shortcut could not be set'),
    10: N_('The app’s sound could not be passed through'),
    19: N_('The file could not be deleted'),
    20: N_('The microphone could not be muted'),
    21: N_('The volume could not be set'),
    22: N_('There is nothing to play the sound on'),
    25: N_('This sound is turned off everywhere'),
    26: N_('This sound only plays in the app, and that is not in a call'),
}
NOT_RECORDING = 23


class Board(GObject.Object):
    """Calls to the service and its events. `state` is what it last told of itself."""

    __gsignals__ = {
        'state': (GObject.SignalFlags.RUN_FIRST, None, ()),            # folders, sounds or settings are new
        'playing': (GObject.SignalFlags.RUN_FIRST, None, ()),          # a sound started or ended
        'gone': (GObject.SignalFlags.RUN_FIRST, None, ()),             # the service ended (not told on a session bus)
        'present': (GObject.SignalFlags.RUN_FIRST, None, ()),          # the program was started once more
        'error': (GObject.SignalFlags.RUN_FIRST, None, (int, str)),    # code (-1: the service itself), text
    }

    def __init__(self):
        super().__init__()
        self.state = {}
        self.listeners = []
        self._connect()

    def _connect(self):
        self.bus = connect()
        self.name = None if ALONE else NAME
        self.bus.signal_subscribe(self.name, NAME, 'Event', PATH, None, Gio.DBusSignalFlags.NONE, self._event)
        if ALONE:
            self.bus.set_exit_on_close(False)
            self.bus.connect('closed', lambda *_a: self.emit('gone'))

    def listen(self, signal, function):
        """For the window: until `forget`, when another one takes its place"""
        self.listeners.append(self.connect(signal, function))

    def forget(self):
        while self.listeners:
            self.disconnect(self.listeners.pop())

    # ---------- calls ----------

    def ask(self, method, *args):
        """As call, but waits for the answer"""
        return json.loads(self.bus.call_sync(self.name, PATH, NAME, 'Call', GLib.Variant('(ss)', (method, json.dumps(args))),
                                             GLib.VariantType('(s)'), Gio.DBusCallFlags.NONE, 5000, None).unpack()[0])

    def quit_service(self):
        try:
            self.bus.call_sync(self.name, PATH, NAME, 'Quit', None, None, Gio.DBusCallFlags.NO_AUTO_START, 5000, None)
        except GLib.Error:
            pass        # it didn't run

    def call(self, method, *args, then=None):
        """Calls one of the sound board's functions; `then` gets its result (not called after an error)."""
        def done(bus, result):
            try:
                answer = json.loads(bus.call_finish(result).unpack()[0])
            except (GLib.Error, ValueError) as error:
                self.emit('error', -1, getattr(error, 'message', str(error)))
                return
            if then:
                then(answer)
        self.bus.call(self.name, PATH, NAME, 'Call', GLib.Variant('(ss)', (method, json.dumps(args))),
                      GLib.VariantType('(s)'), Gio.DBusCallFlags.NONE, 15000, None, done)

    def change(self, method, *args):
        """A call that changes folders, sounds or settings: the state is read again afterwards."""
        self.call(method, *args, then=lambda _answer: self.reload())

    def reload(self):
        def got(state):
            self.state = state
            self.emit('state')
        self.call('getState', then=got)

    def set(self, **settings):
        """Changes settings; the window shows them at once, the service's answer confirms them."""
        self.state.setdefault('settings', {}).update(settings)

        def got(answer):
            self.state['settings'] = answer
        self.call('changeSettings', settings, then=got)

    # ---------- events ----------

    def _event(self, _bus, _sender, _path, _interface, _signal, parameters):
        name, data = parameters.unpack()
        if name in ('soundPlayed', 'soundFinished', 'allSoundsFinished'):
            self.emit('playing')
        elif name == 'present':
            self.emit('present')
        elif name == 'error':
            code = json.loads(data)
            if code == NOT_RECORDING:
                app = ', '.join(self.settings.get('outputs', [])) or _('The app')
                text = _('{app} is not recording: played on the speakers only').format(app=app)
            else:
                text = _(ERRORS.get(code, N_('Something went wrong')))
            self.emit('error', code, text)

    # ---------- the state ----------

    @property
    def settings(self):
        return self.state.get('settings', {})

    @property
    def folders(self):
        """Every folder, also those that are turned off (in the settings)"""
        return self.state.get('tabs', [])

    @property
    def tabs(self):
        """The folders on the board"""
        return [tab for tab in self.folders if tab.get('active', True)]

    def favorites(self):
        return [sound for tab in self.tabs for sound in tab['sounds'] if sound['isFavorite']]

    def sounds(self):
        return [sound for tab in self.tabs for sound in tab['sounds']]
