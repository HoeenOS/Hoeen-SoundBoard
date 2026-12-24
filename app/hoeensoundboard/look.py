"""The look of the Hoeen desktop (MacTahoe) for systems that don't have it: the packages for Windows and macOS bring it
along (data/theme). On Linux the window looks like everything else on the desktop."""

import os

from gi.repository import Adw, Gdk, Gtk

from . import system

FOLDER = os.environ.get('HOEEN_SOUNDBOARD_THEME') or os.path.join(system.SHARE, 'theme')


def apply():
    if not os.path.isdir(FOLDER):
        return
    settings = Gtk.Settings.get_default()
    settings.set_property('gtk-decoration-layout', 'close,minimize,maximize:')
    if system.MACOS:        # it has the font itself: San Francisco
        # else cairo cuts off the top row of small letters there
        settings.set_properties(gtk_font_rendering=Gtk.FontRendering.MANUAL, gtk_hint_font_metrics=True)
    else:
        _add_font()
        settings.set_property('gtk-font-name', 'Inter Display 11')

    css = Gtk.CssProvider()
    manager = Adw.StyleManager.get_default()

    def show(*_a):
        css.load_from_path(os.path.join(FOLDER, 'dark.css' if manager.get_dark() else 'light.css'))
    manager.connect('notify::dark', show)
    show()
    # where a user's own gtk.css has its place: below the window's own style
    Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_USER)


def _add_font():
    import gi
    gi.require_version('PangoCairo', '1.0')
    from gi.repository import PangoCairo
    fonts = os.path.join(FOLDER, 'fonts')
    for name in sorted(os.listdir(fonts)):
        if name.endswith('.ttf'):
            PangoCairo.FontMap.get_default().add_font_file(os.path.join(fonts, name))
