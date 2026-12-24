"""The dialogs: a shortcut, a sound's own volumes, a sound from a link, the settings."""

import os
import threading

from gi.repository import Adw, Gdk, Gio, GLib, Gtk, Pango

from . import system, text
from .text import _
from .tile import keys_label

REAL_MODIFIERS = (Gdk.ModifierType.CONTROL_MASK | Gdk.ModifierType.ALT_MASK | Gdk.ModifierType.SUPER_MASK
                  | Gdk.ModifierType.META_MASK)
# with Num Lock: the same key, the same name (as without it)
PLAIN_PAD = dict(zip(range(Gdk.KEY_KP_0, Gdk.KEY_KP_9 + 1), (
    Gdk.KEY_KP_Insert, Gdk.KEY_KP_End, Gdk.KEY_KP_Down, Gdk.KEY_KP_Next, Gdk.KEY_KP_Left, Gdk.KEY_KP_Begin,
    Gdk.KEY_KP_Right, Gdk.KEY_KP_Home, Gdk.KEY_KP_Up, Gdk.KEY_KP_Prior)))


def usable_alone(key):
    """Keys that nobody types text with: they need no Ctrl, Alt or Super"""
    name = Gdk.keyval_name(key) or ''
    return (name.startswith(('KP_', 'XF86')) or (name[:1] == 'F' and name[1:].isdigit())
            or name in ('Pause', 'Scroll_Lock', 'Insert', 'Print', 'Menu'))


class ShortcutDialog(Adw.AlertDialog):
    """Waits for the keys. Meanwhile the shell extension lets go of all the shortcuts, so that a taken one arrives."""

    def __init__(self, board, title, current, done, own_id=None):
        super().__init__(heading=title,
                         body=_('Press the keys: with Ctrl, Alt or Super, or a function or number pad key.'))
        self.board = board
        self.own_id = own_id
        self.shortcut = current
        # it has the focus while it waits, so that no key goes past the dialog
        self.keys = Gtk.Button(label=keys_label(current) if current else '…')
        self.keys.add_css_class('shortcut-keys')
        self.hint = Gtk.Label(wrap=True, max_width_chars=34, justify=Gtk.Justification.CENTER)
        self.hint.add_css_class('shortcut-hint')
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        box.append(self.keys)
        box.append(self.hint)
        self.set_extra_child(box)
        self.add_response('cancel', _('Cancel'))
        self.add_response('remove', _('Remove'))
        self.add_response('set', _('Set'))
        self.set_response_appearance('set', Adw.ResponseAppearance.SUGGESTED)
        self.set_response_enabled('remove', bool(current))
        self.set_response_enabled('set', False)
        self.set_default_response('set')
        self.set_close_response('cancel')
        self.set_focus(self.keys)
        # before the buttons get the keys, so none is lost (in Soundux the first one was)
        keyboard = Gtk.EventControllerKey(propagation_phase=Gtk.PropagationPhase.CAPTURE)
        keyboard.connect('key-pressed', self._pressed)
        self.add_controller(keyboard)
        board.call('setRecording', True)

        def answered(_dialog, response):
            board.call('setRecording', False)
            if response == 'set':
                done(self.shortcut)
            elif response == 'remove':
                done('')
        self.connect('response', answered)

    def _pressed(self, controller, key, code, state):
        mods = state & Gtk.accelerator_get_default_mod_mask()
        if key == Gdk.KEY_Escape and not mods:
            return False        # closes the dialog
        if not mods & REAL_MODIFIERS and key in (Gdk.KEY_Return, Gdk.KEY_Tab, Gdk.KEY_ISO_Left_Tab, Gdk.KEY_space):
            return False        # the buttons’: the next one, press it
        event = controller.get_current_event()
        # the key itself, not what Shift or AltGr make of it ("1", not "!")
        found, plain, *_ = self.get_display().translate_key(code, 0, event.get_layout())
        if not found or event.is_modifier():
            return True
        plain = PLAIN_PAD.get(plain, Gdk.keyval_to_lower(plain))
        shortcut = Gtk.accelerator_name(plain, mods)
        self.keys.set_label(keys_label(shortcut))
        good = bool(mods & REAL_MODIFIERS) or usable_alone(plain)
        if not good:
            self.keys.grab_focus()
        self.set_response_enabled('set', good)
        if not good:
            self.hint.set_label(_('This key alone would no longer type anything: add Ctrl, Alt or Super.'))
            return True
        self.shortcut = shortcut
        if button := self.get_default_widget():
            button.grab_focus()     # Enter sets it
        # (when only the open folder's count, every folder has its own)
        around = self.board.sounds()
        if self.board.settings.get('tabHotkeysOnly'):
            around = next((tab['sounds'] for tab in self.board.tabs
                           if any(s['id'] == self.own_id for s in tab['sounds'])), around)
        other = next((s for s in around if s['shortcut'] == shortcut and s['id'] != self.own_id), None)
        if other:
            self.hint.set_label(_('Now plays “{sound}”: it loses this shortcut.').format(sound=other['name']))
        elif self.board.settings.get('stopShortcut') == shortcut and self.own_id is not None:
            self.hint.set_label(_('Now stops all sounds: that loses this shortcut.'))
        else:
            self.hint.set_label('')
        return True


class VolumeDialog(Adw.AlertDialog):
    """Where a sound plays, and how loud there: on the own speakers and in the app (Discord)"""

    def __init__(self, board, sound):
        super().__init__(heading=sound['name'], body=_('Where it plays, and how loud.'))
        self.board = board
        self.sound = sound
        apps = board.settings.get('outputs', [])
        rows = Gtk.ListBox(selection_mode=Gtk.SelectionMode.NONE, width_request=340)
        rows.add_css_class('boxed-list')
        rows.append(self._row(_('On My Speakers'), 'playLocal', 'setPlayLocal', 'localVolume', 'setCustomLocalVolume'))
        rows.append(self._row(_('In {app}').format(app=apps[0]) if len(apps) == 1 and not system.CABLE
                              else _('In the Apps') if len(apps) > 1 else _('In the App'),
                              'playRemote', 'setPlayRemote', 'remoteVolume', 'setCustomRemoteVolume'))
        self.set_extra_child(rows)
        self.add_response('close', _('Done'))
        self.connect('response', lambda *_a: board.reload())

    def _row(self, title, on_key, on_method, volume_key, volume_method):
        board, sound = self.board, self.sound
        name = Gtk.Label(label=title, xalign=0, hexpand=True, ellipsize=Pango.EllipsizeMode.END)
        switch = Gtk.Switch(active=sound.get(on_key, True), valign=Gtk.Align.CENTER)
        scale = Gtk.Scale(hexpand=True, digits=0, value_pos=Gtk.PositionType.RIGHT, draw_value=True)
        scale.set_range(0, 200)
        scale.set_format_value_func(lambda _s, value: f'{int(value)} %')
        scale.set_value(sound[volume_key] if sound[volume_key] is not None else board.settings[volume_key])
        back = Gtk.Button(icon_name='edit-undo-symbolic', tooltip_text=_('The Board’s Volume Again'),
                          valign=Gtk.Align.CENTER, visible=sound[volume_key] is not None)
        back.add_css_class('flat')
        back.add_css_class('circular')
        for widget, what in ((switch, title), (scale, f'{_("Volume")} {title}')):
            widget.update_property([Gtk.AccessibleProperty.LABEL], [what])

        def show(on):
            scale.set_sensitive(on)
            back.set_sensitive(on)

        def switched(*_):
            show(switch.get_active())
            board.call(on_method, sound['id'], switch.get_active())

        def moved(*_):
            back.set_visible(True)
            board.call(volume_method, sound['id'], int(scale.get_value()))

        def undo(*_):
            scale.handler_block(handler)
            scale.set_value(board.settings[volume_key])
            scale.handler_unblock(handler)
            back.set_visible(False)
            board.call(volume_method, sound['id'], None)

        switch.connect('notify::active', switched)
        handler = scale.connect('value-changed', moved)
        back.connect('clicked', undo)
        show(sound.get(on_key, True))

        top = Gtk.Box(spacing=12, height_request=34)      # as high as with the button: nothing jumps
        top.append(name)
        top.append(back)
        top.append(switch)
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2, margin_top=10, margin_bottom=8,
                      margin_start=14, margin_end=14)
        box.append(top)
        box.append(scale)
        return Gtk.ListBoxRow(child=box, activatable=False, focusable=False)


class LinkDialog(Adw.AlertDialog):
    """A sound from a video or audio page, with yt-dlp"""

    def __init__(self, window, folder):
        super().__init__(heading=_('Sound from a Link'), body=_('The sound of a video, saved as MP3 in this folder.'))
        self.window = window
        self.folder = folder
        self.entry = Gtk.Entry(placeholder_text='https://', input_purpose=Gtk.InputPurpose.URL,
                               activates_default=True)
        self.entry.connect('changed', lambda e: self.set_response_enabled('load', self._good(e.get_text())))
        self.set_extra_child(self.entry)
        self.add_response('cancel', _('Cancel'))
        self.add_response('load', _('Download'))
        self.set_response_appearance('load', Adw.ResponseAppearance.SUGGESTED)
        self.set_response_enabled('load', False)
        self.set_default_response('load')
        self.set_close_response('cancel')
        self.connect('response', lambda _d, response: response == 'load' and self._load())

    @staticmethod
    def _good(text):
        return text.strip().startswith(('https://', 'http://')) and ' ' not in text.strip()

    @staticmethod
    def available():
        return bool(GLib.find_program_in_path('yt-dlp') and GLib.find_program_in_path('ffmpeg'))

    def _load(self):
        # without a shell, the link after "--": it is only ever a link (Soundux put it into a shell command)
        process = Gio.Subprocess.new(
            ['yt-dlp', '--extract-audio', '--audio-format', 'mp3', '--no-mtime', '--no-playlist', '--quiet',
             '--paths', self.folder, '--output', '%(title)s.%(ext)s', '--', self.entry.get_text().strip()],
            Gio.SubprocessFlags.STDOUT_SILENCE | Gio.SubprocessFlags.STDERR_PIPE)
        self.window.toast(_('Downloading…'))

        def done(process, result):
            try:
                _ok, _out, errors = process.communicate_utf8_finish(result)
            except GLib.Error as error:
                errors = error.message
            if process.get_successful():
                self.window.refresh_folder(self.folder)
                self.window.toast(_('Downloaded'))
            else:
                lines = [line for line in (errors or '').splitlines() if line.startswith('ERROR')]
                self.window.toast(lines[-1].removeprefix('ERROR: ')[:120] if lines else _('The download failed'))
        process.communicate_utf8_async(None, None, done)


class MicrophoneHelp(Adw.Dialog):
    """Windows and macOS: which microphone a call has to choose to hear the sounds, and how to get it"""

    def __init__(self, window):
        super().__init__(title=_('Microphone for Calls'), follows_content_size=True)
        self.window = window
        self.board = window.board
        self.microphone = None      # not known yet
        self.box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12, margin_start=24, margin_end=24, margin_bottom=20,
                           width_request=390)
        scrolled = Gtk.ScrolledWindow(child=self.box, hscrollbar_policy=Gtk.PolicyType.NEVER, propagate_natural_height=True)
        view = Adw.ToolbarView(content=scrolled)
        view.add_top_bar(Adw.HeaderBar(show_title=False))
        self.set_child(view)
        self._look()

        # it may have been installed meanwhile, by hand
        news = window.connect('notify::is-active', lambda *_a: self.get_can_close() and self._look())
        self.connect('closed', lambda *_a: window.disconnect(news))

    def _look(self):
        def got(microphone):
            if microphone != self.microphone:
                self.microphone = microphone
                self._show(microphone)
                self.window.player.output.look_for_microphone()
        self.board.call('getCallMicrophone', then=got)

    def _label(self, text, style=None, **properties):
        label = Gtk.Label(label=text, wrap=True, justify=Gtk.Justification.CENTER, max_width_chars=44, **properties)
        if style:
            label.add_css_class(style)
        self.box.append(label)
        return label

    def _button(self, text, function):
        button = Gtk.Button(label=text, halign=Gtk.Align.CENTER, margin_top=6)
        button.add_css_class('pill')
        button.add_css_class('suggested-action')
        button.connect('clicked', lambda *_a: function())
        self.box.append(button)
        self.set_focus(button)

    def _show(self, microphone):
        while child := self.box.get_first_child():
            self.box.remove(child)
        symbol = Gtk.Image(icon_name='audio-input-microphone-symbolic', halign=Gtk.Align.CENTER)
        symbol.add_css_class('help-symbol')
        self.box.append(symbol)
        if microphone:
            self._choose(microphone)
        else:
            self._missing()

        credit = Gtk.LinkButton(label=_('{cable} by {maker}, donations welcome').format(
            cable=system.CABLE_NAME, maker=system.CABLE_MAKER), uri=system.CABLE_PAGE, halign=Gtk.Align.CENTER)
        credit.add_css_class('help-credit')
        self.box.append(credit)

    def _choose(self, microphone):
        self._label(_('Choose This Microphone'), 'title-2')
        self._label(_('For others to hear your sounds, the app you talk in (Discord, a game…) has to use this microphone:'))
        name = self._label(microphone, 'help-name', selectable=True)
        name.set_halign(Gtk.Align.CENTER)

        places = Gtk.ListBox(selection_mode=Gtk.SelectionMode.NONE)
        places.add_css_class('boxed-list')
        for title, place in (('Discord', _('Settings → Voice & Video → Input Device')),
                             (_('Other apps and games'), _('Settings → Audio or Voice → Microphone'))):
            row = Adw.ActionRow(use_markup=False)
            row.set_title(title)
            row.set_subtitle(place)
            places.append(row)
        self.box.append(places)
        self._label(_('Your own voice goes with it. Turn off the noise suppression in that app (Krisp in Discord): it takes '
                      'the sounds out. The one in the settings here leaves them.'), 'dim-label')
        self._button(_('Got It'), self.close)

    def _missing(self):
        if system.waits_for_restart():
            self._label(_('Restart the Computer'), 'title-2')
            self._label(_('The virtual microphone is installed. It is there after the next start of the computer.'))
            self._button(_('Got It'), self.close)
            return
        self._label(_('So That Others Hear Your Sounds'), 'title-2')
        self._label(_('Apps like Discord only listen to a microphone. A virtual one takes your sounds and your voice there. '
                      'Without it the sounds play on your speakers only.'))
        if system.brings_cable():
            self._label(_('Windows asks for permission, because it is a driver.'), 'dim-label')
            self._button(_('Install Virtual Microphone'), self._install)
        else:
            self._button(_('Get {cable}').format(cable=system.CABLE_NAME),
                         lambda: Gio.AppInfo.launch_default_for_uri(system.CABLE_PAGE, None))

    def _install(self):
        while child := self.box.get_last_child():
            if child.has_css_class('help-symbol'):
                break
            self.box.remove(child)
        self._label(_('Installing the Virtual Microphone…'), 'title-2')
        self.box.append(Adw.Spinner(height_request=32))
        self.set_can_close(False)
        self.microphone = None

        def ended():
            self.set_can_close(True)
            self._look()
            return GLib.SOURCE_REMOVE
        threading.Thread(target=lambda: (system.install_cable(), GLib.idle_add(ended)), daemon=True).start()


class Settings(Adw.PreferencesDialog):
    def __init__(self, window):
        super().__init__(title=_('Settings'), content_width=460, search_enabled=False)
        self.window = window
        self.board = board = window.board
        page = Adw.PreferencesPage()

        self.folders = Adw.PreferencesGroup(title=_('Folders'), description=_('Those that are on show up on the board.'))
        self.folder_rows, self.folder_switches, self.shown_folders = [], {}, None
        page.add(self.folders)
        self._show_folders()
        news = board.connect('state', lambda *_a: self._show_folders())
        self.connect('closed', lambda *_a: board.disconnect(news))

        playing = Adw.PreferencesGroup(title=_('Playing'))
        playing.add(self._switch(_('Several Sounds at Once'), _('Off: a new sound ends the one before'),
                                 'allowOverlapping'))
        playing.add(self._switch(_('One Volume for Both'), _('The speakers and the app'), 'syncVolumes'))
        if not system.CABLE:
            playing.add(self._switch(_('Several Apps'), _('The sounds can go into more than one app'),
                                     'allowMultipleOutputs'))
        page.add(playing)
        page.add(self._microphone())

        shortcuts = Adw.PreferencesGroup(title=_('Shortcuts'),
                                         description=_('They work in every window, also while this one is closed.'))
        shortcuts.add(self._switch(_('Shortcuts'), None, 'shortcutsEnabled'))
        shortcuts.add(self._switch(_('Only the Open Folder’s'),
                                   _('The same keys can then play another sound in every folder'), 'tabHotkeysOnly'))
        stop = Adw.ActionRow(title=_('Stop All Sounds'))
        self.stop_keys = Gtk.Button(valign=Gtk.Align.CENTER)
        self.stop_keys.connect('clicked', lambda *_a: ShortcutDialog(
            board, _('Stop All Sounds'), board.settings.get('stopShortcut', ''), self._set_stop).present(self))
        stop.add_suffix(self.stop_keys)
        stop.set_activatable_widget(self.stop_keys)
        shortcuts.add(stop)
        if system.CABLE:
            start = Adw.SwitchRow(title=_('Start with the Computer'), active=system.starts_with_computer(),
                                  subtitle=_('The shortcuts then work without opening this window first'))
            start.connect('notify::active', lambda row, _p: system.start_with_computer(row.get_active()))
            shortcuts.add(start)
        page.add(shortcuts)
        self._show_stop()

        general = Adw.PreferencesGroup(title=_('General'))
        general.add(self._language())
        general.add(self._switch(_('Deleted Sounds Go to the Trash'), None, 'deleteToTrash'))
        page.add(general)
        page.add(self._updates())
        self.add(page)

    def _microphone(self):
        group = Adw.PreferencesGroup(title=_('Microphone'))
        apps = self.board.settings.get('outputs', [])
        app = apps[0] if len(apps) == 1 and not system.CABLE else _('the app')
        about = _('Takes keyboard and fan out of your voice, the sounds stay whole. Turn it off in {app} then: its own '
                  'removes sounds too.').format(app=app)
        if system.CABLE:
            group.add(self._switch(_('Send My Voice Too'), _('The app hears your microphone together with the sounds'),
                                   'sendMicrophone'))
            group.add(self._switch(_('Noise Suppression'), about, 'cleanMicrophone'))
        elif system.has_clean_microphone():
            self.clean = Adw.SwitchRow(title=_('Noise Suppression'), active=system.clean_microphone(), subtitle=about)
            self.clean_handler = self.clean.connect('notify::active', self._clean)
            group.add(self.clean)
        group.add(self._switch(_('Mute the Microphone'), _('While a sound plays'), 'muteDuringPlayback'))
        return group

    def _language(self):
        codes = ['', *sorted(text.LANGUAGES, key=lambda code: text.LANGUAGES[code].casefold())]
        names = [_('System ({language})').format(language=text.LANGUAGES[text.of_system()]),
                 *(text.LANGUAGES[code] for code in codes[1:])]
        row = Adw.ComboRow(title=_('Language'), model=Gtk.StringList.new(names))
        chosen = text.saved().get('language', '')
        row.set_selected(codes.index(chosen) if chosen in codes else 0)
        row.connect('notify::selected', lambda *_a: self._speak(codes[row.get_selected()]))
        return row

    def _speak(self, code):
        # when the list has closed: the window is built anew, and this dialog with it
        app = self.window.get_application()
        GLib.timeout_add(150, lambda: app.speak(code) or GLib.SOURCE_REMOVE)

    def _updates(self):
        updates = self.window.updates
        group = Adw.PreferencesGroup(title=_('Updates'))
        row = Adw.ActionRow(title=_('Version {version}').format(version=system.VERSION))
        group.add(row)
        if not updates.possible():
            row.set_subtitle(_('Updates come with the system'))
            return group
        button = Gtk.Button(valign=Gtk.Align.CENTER)
        button.connect('clicked', lambda *_a: updates.install() if updates.version else updates.look())
        row.add_suffix(button)

        def show(*_a):
            button.set_label(_('Update') if updates.version else _('Check Now'))
            button.set_sensitive(not updates.busy)
            row.set_subtitle(_('Checking…') if updates.busy == 'check' else
                             _('Version {version} is available').format(version=updates.version) if updates.version else
                             _('Up to date') if updates.checked else '')
        handlers = [updates.connect('changed', show),
                    updates.connect('failed', lambda _u, error: self.add_toast(Adw.Toast(title=error, use_markup=False)))]
        self.connect('closed', lambda *_a: [updates.disconnect(handler) for handler in handlers])
        show()
        automatic = Adw.SwitchRow(title=_('Check for Updates Automatically'), active=updates.automatic(),
                                  subtitle=_('Once a day, on GitHub'))
        automatic.connect('notify::active', lambda s, _p: text.save(updates=s.get_active()))
        group.add(automatic)
        return group

    def _show_folders(self):
        folders = [(tab['id'], tab['name'], tab['path']) for tab in self.board.folders]
        if folders == self.shown_folders:
            for tab in self.board.folders:
                switch, changed = self.folder_switches[tab['id']]
                with switch.handler_block(changed):
                    switch.set_active(tab.get('active', True))
            return
        self.shown_folders = folders
        for row in self.folder_rows:
            self.folders.remove(row)
        self.folder_rows = [self._folder(tab) for tab in self.board.folders]
        add = Adw.ButtonRow(title=_('Add Folders…'), start_icon_name='list-add-symbolic')
        add.connect('activated', lambda *_a: self.window.add_folder())
        self.folder_rows.append(add)
        for row in self.folder_rows:
            self.folders.add(row)

    def _folder(self, tab):
        where = tab['path']
        home = os.path.join(os.path.expanduser('~'), '')
        if where.startswith(home):
            where = os.path.join('~', where.removeprefix(home))
        if not os.path.isdir(tab['path']):
            where += f' ({_("not there now")})'
        row = Adw.ActionRow(title=tab['name'], subtitle=where, use_markup=False, subtitle_lines=1)
        if not self.window.is_own(tab):
            remove = Gtk.Button(icon_name='list-remove-symbolic', tooltip_text=_('Remove from This List'),
                                valign=Gtk.Align.CENTER)
            remove.add_css_class('flat')
            remove.add_css_class('circular')
            remove.connect('clicked', lambda *_a: self.window.remove_folder(tab))
            row.add_suffix(remove)
        switch = Gtk.Switch(active=tab.get('active', True), valign=Gtk.Align.CENTER)
        switch.update_property([Gtk.AccessibleProperty.LABEL], [tab['name']])
        changed = switch.connect('notify::active',
                                 lambda s, _p: self.board.change('setTabActive', tab['id'], s.get_active()))
        self.folder_switches[tab['id']] = switch, changed
        row.add_suffix(switch)
        row.set_activatable_widget(switch)
        return row

    def _switch(self, title, subtitle, key):
        row = Adw.SwitchRow(title=title, subtitle=subtitle or '', active=bool(self.board.settings.get(key)))
        row.connect('notify::active', lambda r, _p: self.board.set(**{key: r.get_active()}))
        return row

    def _clean(self, row, _param):
        def done(changed):
            if changed:
                return
            row.handler_block(self.clean_handler)
            row.set_active(system.clean_microphone())
            row.handler_unblock(self.clean_handler)
            self.add_toast(Adw.Toast(title=_('The noise suppression could not be changed')))
        system.set_clean_microphone(row.get_active(), done)

    def _show_stop(self):
        shortcut = self.board.settings.get('stopShortcut')
        self.stop_keys.set_label(keys_label(shortcut) if shortcut else _('Set…'))

    def _set_stop(self, shortcut):
        # a sound that had these keys loses them
        for sound in self.board.sounds():
            if shortcut and sound['shortcut'] == shortcut:
                self.board.change('setShortcut', sound['id'], '')
        self.board.set(stopShortcut=shortcut)
        self._show_stop()
