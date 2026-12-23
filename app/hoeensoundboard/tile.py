"""A sound as a pad of the board (grid) or as a line (list)."""

from gi.repository import Gdk, Gio, GLib, Gtk, Pango

from .text import _

COLORS = 9      # .pad-0 to .pad-8 in style.css


# the number pad's keys are kept as they are without Num Lock: shown with their numbers
PAD = {Gdk.KEY_KP_Insert: '0', Gdk.KEY_KP_End: '1', Gdk.KEY_KP_Down: '2', Gdk.KEY_KP_Next: '3', Gdk.KEY_KP_Left: '4',
       Gdk.KEY_KP_Begin: '5', Gdk.KEY_KP_Right: '6', Gdk.KEY_KP_Home: '7', Gdk.KEY_KP_Up: '8', Gdk.KEY_KP_Prior: '9',
       Gdk.KEY_KP_Delete: ','}


def keys_label(shortcut):
    """'<Control><Alt>1' as 'Ctrl+Alt+1'"""
    ok, key, mods = Gtk.accelerator_parse(shortcut)
    if not ok or not key:
        return shortcut
    if key in PAD:
        return Gtk.accelerator_get_label(0, mods) + _('Num {digit}').format(digit=PAD[key])
    return Gtk.accelerator_get_label(key, mods)


class SoundTile(Gtk.Button):
    def __init__(self, window, sound, as_list):
        super().__init__(tooltip_text=sound['name'])
        self.window = window
        self.sound = sound
        self.add_css_class('pad')
        self.add_css_class('pad-line' if as_list else 'pad-tile')
        self.add_css_class(f'pad-{sound["id"] % COLORS}')

        self.symbol = Gtk.Image(icon_name='media-playback-start-symbolic', valign=Gtk.Align.CENTER)
        self.symbol.add_css_class('pad-symbol')
        name = Gtk.Label(label=sound['name'], xalign=0, ellipsize=Pango.EllipsizeMode.END, hexpand=True)
        name.add_css_class('pad-name')
        keys = Gtk.Label(label=keys_label(sound['shortcut']), visible=bool(sound['shortcut']),
                         valign=Gtk.Align.CENTER)
        keys.add_css_class('pad-keys')
        star = Gtk.Image(icon_name='starred-symbolic', visible=sound['isFavorite'], valign=Gtk.Align.CENTER)
        star.add_css_class('pad-star')
        # where it is turned off
        quiet = [Gtk.Image(icon_name=icon, tooltip_text=text, valign=Gtk.Align.CENTER)
                 for key, icon, text in (('playLocal', 'audio-volume-muted-symbolic', _('Not on My Speakers')),
                                         ('playRemote', 'microphone-disabled-symbolic', _('Not in the App')))
                 if not sound.get(key, True)]
        for image in quiet:
            image.add_css_class('pad-quiet')
        self.progress = Gtk.ProgressBar(valign=Gtk.Align.END, opacity=0, margin_bottom=2 if as_list else 5)
        self.progress.add_css_class('pad-progress')

        if as_list:
            box = Gtk.Box(spacing=10)
            for child in (self.symbol, name, *quiet, star, keys):
                box.append(child)
        else:
            name.set_wrap(True)
            name.set_wrap_mode(Pango.WrapMode.WORD_CHAR)
            name.set_lines(2)
            # what a pad needs, not its whole name in one line: that made two columns of the board
            name.set_width_chars(10)
            name.set_max_width_chars(14)
            name.set_valign(Gtk.Align.END)
            name.set_vexpand(True)
            top = Gtk.Box(spacing=6)
            self.symbol.set_halign(Gtk.Align.START)
            self.symbol.set_hexpand(True)
            for child in (self.symbol, *quiet, star, keys):
                top.append(child)
            box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
            box.append(top)
            box.append(name)
        box.set_margin_bottom(5 if as_list else 12)     # the pad's own padding below: the progress is in it
        overlay = Gtk.Overlay(child=box)
        overlay.add_overlay(self.progress)
        self.set_child(overlay)

        self.connect('clicked', lambda *_a: window.play(self.sound))
        click = Gtk.GestureClick(button=Gdk.BUTTON_SECONDARY)
        click.connect('pressed', lambda _g, _n, x, y: self.menu(x, y))
        self.add_controller(click)
        press = Gtk.GestureLongPress(touch_only=True)
        press.connect('pressed', lambda _g, x, y: self.menu(x, y))
        self.add_controller(press)
        keyboard = Gtk.EventControllerKey()
        keyboard.connect('key-pressed', self._key)
        self.add_controller(keyboard)

    def set_playing(self, fraction):
        """How far it has played (0 to 1), None when it doesn't play"""
        playing = fraction is not None
        if playing:
            self.add_css_class('playing')
            self.progress.set_fraction(min(max(fraction, 0), 1))
        else:
            self.remove_css_class('playing')
        self.progress.set_opacity(1 if playing else 0)

    def _key(self, _controller, key, _code, state):
        if key == Gdk.KEY_Menu or (key == Gdk.KEY_F10 and state & Gdk.ModifierType.SHIFT_MASK):
            self.menu(self.get_width() / 2, self.get_height() / 2)
            return True
        if key == Gdk.KEY_Delete:
            self.window.delete(self.sound)
            return True
        return False

    def menu(self, x, y):
        window, sound = self.window, self.sound
        sections = [
            [(_('Play'), lambda: window.play(sound)),
             (_('Remove from Favorites') if sound['isFavorite'] else _('Add to Favorites'), lambda: window.favorite(sound))],
            [(_('Shortcut…'), lambda: window.edit_shortcut(sound)),
             (_('Volume and Output…'), lambda: window.edit_volume(sound))],
            [(_('Show in Files'), lambda: window.show_in_files(sound)), (_('Delete…'), lambda: window.delete(sound))],
        ]
        popup_menu(self, sections, x, y)


def popup_menu(widget, sections, x, y):
    """A right-click menu at x, y in `widget`: lists of (text, function)"""
    menu, group = Gio.Menu(), Gio.SimpleActionGroup()
    number = 0
    for items in sections:
        section = Gio.Menu()
        for text, function in items:
            action = Gio.SimpleAction.new(f'a{number}', None)
            action.connect('activate', lambda _a, _p, call=function: call())
            group.add_action(action)
            section.append(text, f'popup.a{number}')
            number += 1
        menu.append_section(None, section)
    widget.insert_action_group('popup', group)
    popover = Gtk.PopoverMenu(menu_model=menu, has_arrow=False, halign=Gtk.Align.START)
    popover.set_parent(widget)
    at = Gdk.Rectangle()
    at.x, at.y, at.width, at.height = int(x), int(y), 1, 1
    popover.set_pointing_to(at)
    popover.connect('closed', lambda p: GLib.idle_add(p.unparent))
    popover.popup()
