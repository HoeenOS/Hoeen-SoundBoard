"""The bar below the board: what plays (position, repeat, pause, stop), the two volumes and the app that hears it."""

from gi.repository import GLib, Gtk, Pango

from . import system
from .text import _


def clock(milliseconds):
    seconds = int(milliseconds / 1000)
    return f'{seconds // 60}:{seconds % 60:02d}'


class PlayingRow(Gtk.Box):
    def __init__(self, board, playing):
        super().__init__(spacing=8)
        self.board = board
        self.id = playing['id']
        self.sound_id = playing['sound']['id']
        self.length = max(playing['lengthInMs'], 1)
        self.add_css_class('playing-row')

        self.pause = Gtk.Button(tooltip_text=_('Pause'), valign=Gtk.Align.CENTER)
        self.pause.connect('clicked', lambda *_a: board.call('resumeSound' if self.paused else 'pauseSound', self.id,
                                                            then=self.update))
        name = Gtk.Label(label=playing['sound']['name'], xalign=0, ellipsize=Pango.EllipsizeMode.END,
                         width_chars=10, max_width_chars=22)
        self.scale = Gtk.Scale(hexpand=True, draw_value=False)
        self.scale.set_range(0, self.length)
        self.scale.update_property([Gtk.AccessibleProperty.LABEL], [_('Position')])
        self.scale.connect('change-value', self._seek)
        self.time = Gtk.Label(width_chars=9, xalign=1)
        self.time.add_css_class('playing-time')
        self.repeat = Gtk.ToggleButton(icon_name='media-playlist-repeat-symbolic', tooltip_text=_('Repeat'),
                                       active=playing['repeat'], valign=Gtk.Align.CENTER)
        self.repeat.connect('toggled', lambda b: board.call('repeatSound', self.id, b.get_active()))
        stop = Gtk.Button(icon_name='media-playback-stop-symbolic', tooltip_text=_('Stop'), valign=Gtk.Align.CENTER)
        stop.connect('clicked', lambda *_a: board.call('stopSound', self.id,
                                                      then=lambda _a: board.emit('playing')))
        for button in (self.pause, self.repeat, stop):
            button.add_css_class('flat')
            button.add_css_class('circular')
        for child in (self.pause, name, self.scale, self.time, self.repeat, stop):
            self.append(child)
        self.update(playing)

    def _seek(self, _scale, _scroll, value):
        value = min(max(value, 0), self.length)
        self.scale.set_value(value)
        self.board.call('seekSound', self.id, int(value))
        return True

    def update(self, playing):
        if not playing:
            return
        self.paused = playing['paused']
        self.pause.set_icon_name('media-playback-start-symbolic' if self.paused else 'media-playback-pause-symbolic')
        self.pause.set_tooltip_text(_('Play') if self.paused else _('Pause'))
        read = min(playing['readInMs'], self.length)
        self.fraction = read / self.length
        self.scale.set_value(read)
        self.time.set_label(f'{clock(read)} / {clock(self.length)}')


class OutputButton(Gtk.MenuButton):
    """The app that hears the sounds (Discord, a browser in a call…) and apps whose sound goes there too."""

    def __init__(self, board, changed):
        super().__init__(tooltip_text=_('The app that hears the sounds'), direction=Gtk.ArrowType.UP)
        self.board = board
        self.changed = changed
        self.add_css_class('flat')
        self.name = Gtk.Label(ellipsize=Pango.EllipsizeMode.END, max_width_chars=16)
        box = Gtk.Box(spacing=6)
        box.append(Gtk.Image(icon_name='audio-input-microphone-symbolic'))
        box.append(self.name)
        self.set_child(box)
        self.box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4, width_request=250)
        self.box.add_css_class('outputs')
        self.set_popover(Gtk.Popover(child=self.box))
        self.connect('notify::active', lambda *_a: self.get_active() and self.fill())
        self.microphone = ''        # Windows, macOS: what a call has to choose to hear the sounds
        self.look_for_microphone()

    def look_for_microphone(self):
        def got(name):
            self.microphone = name
            # the service has chosen it by itself, the first one there is
            if name and not self.board.settings.get('outputs'):
                self.board.reload()
            self.show_outputs()
        if system.CABLE:
            self.board.call('getCallMicrophone', then=got)

    def show_outputs(self):
        outputs = self.board.settings.get('outputs', [])
        name = ', '.join(outputs)
        if system.CABLE:
            name = outputs and self.microphone.split(' (')[0]
        self.name.set_label(name or _('Speakers Only'))
        self.changed(outputs)

    def fill(self):
        self._clear()
        self.box.append(Gtk.Spinner(spinning=True, margin_top=12, margin_bottom=12))
        found = {}

        def got(key):
            def then(answer):
                found[key] = answer
                if len(found) == 3:
                    self._show(found)
            return then
        self.board.call('getOutputs', then=got('outputs'))
        self.board.call('getPlayback', then=got('playback'))
        self.board.call('getPassthrough', then=got('passed'))

    def _clear(self):
        while child := self.box.get_first_child():
            self.box.remove(child)

    def _title(self, text):
        label = Gtk.Label(label=text, xalign=0)
        label.add_css_class('outputs-title')
        self.box.append(label)

    def _hint(self, text):
        label = Gtk.Label(label=text, xalign=0, wrap=True, max_width_chars=34)
        label.add_css_class('outputs-hint')
        self.box.append(label)

    def _show(self, found):
        self._clear()
        chosen = self.board.settings.get('outputs', [])
        if system.CABLE:
            self._show_cables(found['outputs'], chosen)
            return
        recording = {app['application']: app['name'] for app in found['outputs']}

        self._title(_('Play the Sounds Into'))
        for app in [*recording, *(app for app in chosen if app not in recording)]:
            name = recording.get(app, app)
            text = name if app in recording else _('{app} (not recording now)').format(app=name)
            if app in recording and name.lower() != app.lower():
                text = f'{name} ({app})'
            check = Gtk.CheckButton(label=text, active=app in chosen)
            check.connect('toggled', self._choose, app)
            self.box.append(check)
        if not recording:
            self._hint(_('Apps show up here while they use the microphone: join a call first.'))

        playing = {app['application']: app['name'] for app in found['playback']}
        if chosen and playing:
            self._title(_('Also Send the Sound Of'))
            for app, name in playing.items():
                check = Gtk.CheckButton(label=name, active=app in found['passed'])
                check.connect('toggled', lambda c, a: self.board.call(
                    'startPassthrough' if c.get_active() else 'stopPassthrough', a), app)
                self.box.append(check)

    def _show_cables(self, cables, chosen):
        """Windows, macOS: the sounds go into a virtual cable, which the app records like a microphone"""
        self._title(_('Play the Sounds Into'))
        for cable in cables:
            check = Gtk.CheckButton(label=cable['name'], active=cable['application'] in chosen)
            check.connect('toggled', self._choose, cable['application'])
            self.box.append(check)
        if cables:
            self._hint(_('In the app (Discord…) choose “{microphone}” as the microphone. Your voice goes with it.').format(
                microphone=self.microphone))
        else:
            self._hint(_('For the sounds to reach a call, this computer needs a virtual microphone.'))
        button = Gtk.Button(label=_('How It Works') if cables else _('Set Up…'), margin_top=4)
        button.connect('clicked', lambda *_a: (self.popdown(), self.activate_action('win.microphone')))
        self.box.append(button)

    def _choose(self, check, app):
        chosen = [other for other in self.board.settings.get('outputs', []) if other != app]
        if check.get_active():
            several = self.board.settings.get('allowMultipleOutputs')
            chosen = [*chosen, app] if several else [app]
        self.board.set(outputs=chosen)
        self.show_outputs()
        # the other ones lose their check mark
        GLib.idle_add(lambda: self.fill() or GLib.SOURCE_REMOVE)


class Player(Gtk.Box):
    def __init__(self, board, on_progress):
        super().__init__(orientation=Gtk.Orientation.VERTICAL)
        self.board = board
        self.on_progress = on_progress      # called with {sound id: how far (0-1)}
        self.rows = {}
        self.timer = 0
        self.saving = 0
        self.setting = False
        self.add_css_class('player')

        self.list = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        scrolled = Gtk.ScrolledWindow(child=self.list, hscrollbar_policy=Gtk.PolicyType.NEVER,
                                      propagate_natural_height=True, max_content_height=132)
        self.revealer = Gtk.Revealer(child=scrolled, transition_type=Gtk.RevealerTransitionType.SLIDE_UP)
        self.append(self.revealer)

        volumes = Gtk.Box(spacing=8, homogeneous=False)
        volumes.add_css_class('volumes')
        self.local = self._volume('localVolume', _('Volume on the speakers'))
        self.remote = self._volume('remoteVolume', _('Volume in the app'))
        speakers = Gtk.Image(icon_name='audio-volume-high-symbolic', tooltip_text=_('On the speakers'))
        self.output = OutputButton(board, lambda outputs: self.remote.set_sensitive(bool(outputs)))
        for child in (speakers, self.local, self.output, self.remote):
            volumes.append(child)
        self.append(volumes)

        board.listen('playing', lambda *_a: self.refresh())
        board.listen('state', lambda *_a: self._state())
        self.connect('map', lambda *_a: self.refresh())
        self.connect('unmap', lambda *_a: self._stop_timer())

    def _volume(self, key, tooltip):
        scale = Gtk.Scale(hexpand=True, draw_value=False, tooltip_text=tooltip)
        scale.set_range(0, 100)
        scale.set_increments(5, 10)
        scale.update_property([Gtk.AccessibleProperty.LABEL], [tooltip])
        scale.connect('value-changed', self._volume_changed, key)
        return scale

    def _volume_changed(self, scale, key):
        if self.setting:
            return
        value = int(scale.get_value())
        self.pending = {key: value}
        if self.board.settings.get('syncVolumes'):
            self.pending = {'localVolume': value, 'remoteVolume': value}
            self.setting = True
            (self.remote if scale is self.local else self.local).set_value(value)
            self.setting = False
        # while the slider moves: ten times a second at most
        if not self.saving:
            self.saving = GLib.timeout_add(100, self._send_volume)

    def _send_volume(self):
        self.saving = 0
        self.board.set(**self.pending)
        return GLib.SOURCE_REMOVE

    def _state(self):
        settings = self.board.settings
        if not self.saving:
            self.setting = True
            self.local.set_value(settings['localVolume'])
            self.remote.set_value(settings['remoteVolume'])
            self.setting = False
        self.output.show_outputs()

    def _stop_timer(self):
        if self.timer:
            GLib.source_remove(self.timer)
            self.timer = 0

    def refresh(self):
        if self.get_mapped():
            self.board.call('getPlayingSounds', then=self._playing)

    def _tick(self):
        self.refresh()
        return GLib.SOURCE_CONTINUE

    def _playing(self, playing):
        ids = {one['id'] for one in playing}
        for gone in [i for i in self.rows if i not in ids]:
            self.list.remove(self.rows.pop(gone))
        for one in playing:
            if one['id'] in self.rows:
                self.rows[one['id']].update(one)
            else:
                row = self.rows[one['id']] = PlayingRow(self.board, one)
                self.list.append(row)
        self.revealer.set_reveal_child(bool(playing))
        self.on_progress({row.sound_id: row.fraction for row in self.rows.values()})

        # asked again only while something plays and the window is open
        if playing and self.get_mapped() and not self.timer:
            self.timer = GLib.timeout_add(200, self._tick)
        elif not playing:
            self._stop_timer()
