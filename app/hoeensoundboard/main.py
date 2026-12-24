"""Hoeen Sound Board, its window: the folders with sounds, their pads, what plays. The sounds play in the service
(hoeen-soundboard-service), so they and the shortcuts go on when this window is closed."""

import os
import shutil
import subprocess
import sys
import threading

import gi

from . import text
from .text import N_, _

gi.require_version('Gtk', '4.0')
gi.require_version('Adw', '1')
from gi.repository import Adw, Gdk, Gio, GLib, GObject, Gtk, Pango  # noqa: E402

from . import look, system  # noqa: E402
from .dialogs import LinkDialog, MicrophoneHelp, Settings, ShortcutDialog, VolumeDialog  # noqa: E402
from .player import Player  # noqa: E402
from .service import NOT_RECORDING, Board  # noqa: E402
from .tile import SoundTile, popup_menu  # noqa: E402
from .update import Updates  # noqa: E402

APP_ID = 'io.github.hoeenos.SoundBoard'
HERE = os.path.dirname(os.path.abspath(__file__))
SOUNDS = ('.mp3', '.wav', '.flac')
SORTS = [(N_('Newest First'), 1), (N_('Oldest First'), 0), (N_('Name A–Z'), 2), (N_('Name Z–A'), 3)]    # Enums::SortMode
GRID, LIST = 1, 0       # Enums::ViewMode


class FolderRow(Gtk.ListBoxRow):
    def __init__(self, icon, name, count, tab=None):
        super().__init__()
        self.tab = tab
        box = Gtk.Box(spacing=10, margin_top=3, margin_bottom=3)
        symbol = Gtk.Image(icon_name=icon)
        symbol.add_css_class('folder-icon')
        box.append(symbol)
        box.append(Gtk.Label(label=name, xalign=0, hexpand=True, ellipsize=Pango.EllipsizeMode.END))
        number = Gtk.Label(label=str(count))
        number.add_css_class('dim-label')
        box.append(number)
        self.set_child(box)


class SoundBoardWindow(Adw.ApplicationWindow):
    def __init__(self, app, board):
        super().__init__(application=app, title=_('Sound Board'))
        self.updates = app.updates
        self.board = board
        self.tiles = {}             # sound id → its tile
        self.progress = {}
        self.shown = None           # what the board shows now, to build it again only when that changes
        self.favorites_open = False
        self.told_not_recording = False
        self.banner_state = None
        self.watches = {}           # folder → its monitor
        self.news = 0               # the timeout that looks for new sounds
        self.set_default_size(900, 620)
        self.set_size_request(360, 420)

        # the sidebar: favorites and folders
        self.search = Gtk.SearchEntry(placeholder_text=_('Search'), margin_start=10, margin_end=10, margin_bottom=8)
        self.search.connect('search-changed', lambda *_a: self._fill())
        self.folders = Gtk.ListBox(selection_mode=Gtk.SelectionMode.SINGLE, margin_start=4, margin_end=4)
        self.folders.add_css_class('navigation-sidebar')
        self.folders.connect('row-activated', lambda _box, row: self._choose(row))
        side = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        side.append(self.search)
        scrolled = Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER, vexpand=True, child=self.folders)
        side.append(scrolled)
        add = Gtk.Button(margin_start=10, margin_end=10, margin_bottom=8, halign=Gtk.Align.START,
                         child=Adw.ButtonContent(icon_name='list-add-symbolic', label=_('Add Folder')),
                         action_name='win.add-folder')
        add.add_css_class('flat')
        side.append(add)
        sidebar = Adw.ToolbarView(content=side)
        sidebar.add_top_bar(Adw.HeaderBar(show_title=False))

        # the board
        header = Adw.HeaderBar(show_title=False)
        self.sidebar_button = Gtk.ToggleButton(icon_name='sidebar-show-symbolic', tooltip_text=_('Folders'))
        header.pack_start(self.sidebar_button)
        self.heading = Gtk.Label(ellipsize=Pango.EllipsizeMode.END)
        self.heading.add_css_class('board-title')
        header.pack_start(self.heading)
        self.menu_button = Gtk.MenuButton(icon_name='view-more-symbolic', tooltip_text=_('More'))
        header.pack_end(self.menu_button)
        self.view_button = Gtk.Button(action_name='win.switch-view')
        header.pack_end(self.view_button)
        stop = Gtk.Button(icon_name='media-playback-stop-symbolic', tooltip_text=_('Stop All Sounds (Ctrl+.)'),
                          action_name='win.stop')
        header.pack_end(stop)

        self.banner = Adw.Banner()
        self.banner.connect('button-clicked', lambda *_a: self._turn_on_shortcuts())
        self.news_banner = Adw.Banner()
        self.news_banner.connect('button-clicked', lambda *_a: self.updates.install())
        self.grid = Gtk.FlowBox(selection_mode=Gtk.SelectionMode.NONE, homogeneous=True, valign=Gtk.Align.START,
                                min_children_per_line=2, max_children_per_line=12, row_spacing=10,
                                column_spacing=10, margin_start=16, margin_end=16, margin_top=8, margin_bottom=16)
        self.grid.add_css_class('board')
        self.scroller = Gtk.ScrolledWindow(hscrollbar_policy=Gtk.PolicyType.NEVER, vexpand=True, child=self.grid)
        self.empty = Adw.StatusPage(icon_name='folder-music-symbolic', vexpand=True)
        self.empty_button = Gtk.Button(halign=Gtk.Align.CENTER)
        self.empty_button.add_css_class('pill')
        self.empty_button.add_css_class('suggested-action')
        self.empty_folder = Gtk.Button(halign=Gtk.Align.CENTER, label=_('Open Folder'), action_name='win.open-folder')
        self.empty_folder.add_css_class('pill')
        buttons = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        buttons.append(self.empty_button)
        buttons.append(self.empty_folder)
        self.empty.set_child(buttons)
        self.stack = Gtk.Stack()
        self.stack.add_named(Gtk.Box(), 'wait')
        self.stack.add_named(self.scroller, 'board')
        self.stack.add_named(self.empty, 'empty')
        self.toasts = Adw.ToastOverlay(child=self.stack)
        self.player = Player(board, self._progressed)
        content = Adw.ToolbarView(content=self.toasts)
        content.add_top_bar(header)
        content.add_top_bar(self.banner)
        content.add_top_bar(self.news_banner)
        content.add_bottom_bar(self.player)

        self.split = Adw.OverlaySplitView(sidebar=sidebar, content=content, min_sidebar_width=210,
                                          max_sidebar_width=260, sidebar_width_fraction=0.25)
        self.split.bind_property('show-sidebar', self.sidebar_button, 'active',
                                 GObject.BindingFlags.SYNC_CREATE | GObject.BindingFlags.BIDIRECTIONAL)
        self.set_content(self.split)
        narrow = Adw.Breakpoint.new(Adw.BreakpointCondition.parse('max-width: 680sp'))
        narrow.add_setter(self.split, 'collapsed', True)
        self.add_breakpoint(narrow)

        # files dropped on the board are copied into its folder
        drop = Gtk.DropTarget.new(Gdk.FileList, Gdk.DragAction.COPY)
        drop.connect('drop', self._dropped)
        self.stack.add_controller(drop)

        for name, function, keys in (
                ('add-folder', self.add_folder, ['<Control>o']), ('add-sounds', self.add_sounds, ['<Control>n']),
                ('stop', self.stop_all, ['<Control>period']),
                ('switch-view', self.switch_view, None), ('refresh', self.refresh, ['F5', '<Control>r']),
                ('settings', lambda: Settings(self).present(self), ['<Control>comma']),
                ('link', self.from_link, None), ('open-folder', self.open_folder, None),
                ('microphone', self._microphone, None),
                ('search', self._search, ['<Control>f']), ('shortcuts-on', None, None)):
            if function:
                action = Gio.SimpleAction.new(name, None)
                action.connect('activate', lambda _a, _p, call=function: call())
                self.add_action(action)
            if keys:
                app.set_accels_for_action(f'win.{name}', keys)
        self.sort = Gio.SimpleAction.new_stateful('sort', GLib.VariantType('i'), GLib.Variant('i', 1))
        self.sort.connect('activate', self._sort)
        self.add_action(self.sort)
        self.menu_button.set_menu_model(self._menu())

        board.listen('state', lambda *_a: self._state())
        board.listen('error', self._error)
        self.update_handlers = [
            self.updates.connect('changed', lambda *_a: self._show_update()),
            self.updates.connect('failed', lambda _u, error: self.toast(error)),
            self.updates.connect('installed', lambda *_a: app.restart())]
        self._show_update()
        self.connect('close-request', self._closing)
        self.connect('notify::is-active', lambda *_a: self.is_active() and self._back())
        board.reload()

    def _menu(self):
        menu, sounds, sort, rest = Gio.Menu(), Gio.Menu(), Gio.Menu(), Gio.Menu()
        sounds.append(_('Add Sounds…'), 'win.add-sounds')
        if LinkDialog.available():
            sounds.append(_('Sound from a Link…'), 'win.link')
        sounds.append(_('Open Folder in Files'), 'win.open-folder')
        sounds.append(_('Look for New Sounds'), 'win.refresh')
        for name, mode in SORTS:
            sort.append(_(name), f'win.sort({mode})')
        if system.CABLE:
            rest.append(_('Microphone for Calls…'), 'win.microphone')
        rest.append(_('Settings'), 'win.settings')
        for section in (sounds, sort, rest):
            menu.append_section(None, section)
        return menu

    # ---------- the microphone that a call has to choose (Windows, macOS) ----------

    def _microphone(self):
        MicrophoneHelp(self).present(self)

    def _back(self):
        """The window has the focus again: what may have changed outside of it"""
        self._check_shortcuts()
        self.player.output.look_for_microphone()

    def _tell_of_microphone(self):
        """Once, by itself: that there is none yet, or which one to choose"""
        def got(microphone):
            news = 'there' if microphone else 'missing'
            if text.saved().get('microphoneTold') not in (news, 'there') and not self.get_visible_dialog():
                text.save(microphoneTold=news)
                self._microphone()
        if system.CABLE:
            self.board.call('getCallMicrophone', then=got)

    # ---------- the state ----------

    @property
    def tab(self):
        """The open folder (None: favorites, or no folder at all)"""
        tabs = self.board.tabs
        if self.favorites_open or not tabs:
            return None
        return next((tab for tab in tabs if tab['id'] == self.board.settings['selectedTab']), tabs[0])

    def _state(self):
        if self.shown is None:
            self.set_default_size(self.board.state['width'], self.board.state['height'])
            self.favorites_open = self.board.state['isOnFavorites']
            # what came into the folders while this window was closed
            GLib.idle_add(lambda: self.refresh() or GLib.SOURCE_REMOVE)
            GLib.timeout_add(600, lambda: self._tell_of_microphone() or GLib.SOURCE_REMOVE)
        self._watch()
        self._fill_folders()
        self._fill()
        self._check_shortcuts()

    def _fill_folders(self):
        while row := self.folders.get_first_child():
            self.folders.remove(row)
        star = FolderRow('starred-symbolic', _('Favorites'), len(self.board.favorites()))
        self.folders.append(star)
        chosen = star if self.favorites_open else None
        for tab in self.board.tabs:
            row = FolderRow('folder-music-symbolic', tab['name'], len(tab['sounds']), tab)
            row.set_tooltip_text(tab['path'])
            click = Gtk.GestureClick(button=Gdk.BUTTON_SECONDARY)
            click.connect('pressed', lambda _g, _n, x, y, r=row: self._folder_menu(r, x, y))
            row.add_controller(click)
            self.folders.append(row)
            if self.tab and tab['id'] == self.tab['id']:
                chosen = row
        self.folders.select_row(chosen)

    def _fill(self):
        if not self.board.state:
            return
        query = self.search.get_text().strip().lower()
        tab = self.tab
        # the search looks in every folder
        if query:
            sounds = [s for s in self.board.sounds() if query in s['name'].lower()]
            title = _('Search')
        elif tab:
            sounds, title = tab['sounds'], tab['name']
        else:
            sounds, title = self.board.favorites(), _('Favorites')
        self.heading.set_label(title)
        if tab:
            self.sort.set_state(GLib.Variant('i', tab['sortMode']))
        self.sort.set_enabled(bool(tab))
        self.lookup_action('open-folder').set_enabled(bool(tab))
        self.lookup_action('link').set_enabled(bool(tab))
        self.lookup_action('add-sounds').set_enabled(bool(tab))

        as_list = self.board.settings['viewMode'] == LIST
        self.view_button.set_icon_name('view-grid-symbolic' if as_list else 'view-list-symbolic')
        self.view_button.set_tooltip_text(_('As Pads') if as_list else _('As a List'))

        if not sounds:
            self._show_empty(query, tab)
            self.stack.set_visible_child_name('empty')
        else:
            self.stack.set_visible_child_name('board')

        showing = (as_list, sounds)
        if showing == self.shown:
            return
        self.shown = showing
        self.grid.remove_all()
        self.tiles = {}
        self.grid.set_max_children_per_line(1 if as_list else 12)
        self.grid.set_min_children_per_line(1 if as_list else 2)
        self.grid.set_row_spacing(2 if as_list else 10)
        for sound in sounds:
            tile = self.tiles[sound['id']] = SoundTile(self, sound, as_list)
            child = Gtk.FlowBoxChild(child=tile, focusable=False)
            self.grid.append(child)
        self._progressed(self.progress)

    def _show_empty(self, query, tab):
        self.empty_button.set_visible(not query and (not self.board.tabs or bool(tab)))
        self.empty_button.set_label(_('Add Sounds…') if tab else _('Add Folder…'))
        self.empty_button.set_action_name('win.add-sounds' if tab else 'win.add-folder')
        self.empty_folder.set_visible(not query and bool(tab))
        if query:
            texts = _('No Sounds Found'), _('No sound in your folders has this name.')
        elif not self.board.tabs:
            texts = _('No Folder'), (_('Add one with sounds (MP3, WAV or FLAC), or turn one on in the settings.')
                                     if self.board.folders else
                                     _('Add one with sounds (MP3, WAV or FLAC). Its subfolders are added too.'))
        elif tab:
            texts = _('No Sounds Yet'), _('Choose some (MP3, WAV or FLAC), or drop them here: they are copied into this folder.')
        else:
            texts = _('No Favorites'), _('Right-click a sound to add it to the favorites.')
        self.empty.set_title(texts[0])
        self.empty.set_description(texts[1])

    def _progressed(self, progress):
        self.progress = progress
        for sound_id, tile in self.tiles.items():
            tile.set_playing(progress.get(sound_id))

    def _closing(self, *_a):
        self.put_away()
        return False

    def put_away(self):
        width, height = self.get_default_size()
        self.board.call('setWindowSize', width, height)
        for watch in self.watches.values():
            watch.cancel()
        self.watches = {}
        if self.news:
            GLib.source_remove(self.news)
            self.news = 0
        self.board.forget()
        for handler in self.update_handlers:
            self.updates.disconnect(handler)

    # ---------- folders ----------

    def _choose(self, row):
        self.search.set_text('')
        self.favorites_open = row.tab is None
        if row.tab:
            self.board.settings['selectedTab'] = row.tab['id']
            self.board.call('selectTab', row.tab['id'])
        else:
            self.board.call('setIsOnFavorites', True)
        self._fill()
        if self.split.get_collapsed():
            self.split.set_show_sidebar(False)

    def _watch(self):
        """Sounds put into a folder show up by themselves"""
        paths = {tab['path'] for tab in self.board.tabs}
        for path in self.watches.keys() - paths:
            self.watches.pop(path).cancel()
        for path in paths - self.watches.keys():
            try:
                watch = Gio.File.new_for_path(path).monitor_directory(Gio.FileMonitorFlags.WATCH_MOVES, None)
            except GLib.Error:
                continue
            watch.connect('changed', self._folder_changed)
            self.watches[path] = watch

    def _folder_changed(self, _watch, file, other, event):
        if event == Gio.FileMonitorEvent.ATTRIBUTE_CHANGED or not any(
                (f.get_basename() or '').lower().endswith(SOUNDS) for f in (file, other) if f):
            return
        # once, after the last of many files
        if self.news:
            GLib.source_remove(self.news)

        def look():
            self.news = 0
            self.refresh()
            return GLib.SOURCE_REMOVE
        self.news = GLib.timeout_add(500, look)

    def _folder_menu(self, row, x, y):
        i = row.tab['id']
        shown = [tab['id'] for tab in self.board.tabs]      # those that are turned off are skipped
        place = shown.index(i)
        moves = []
        for name, to in ((_('Move Up'), place - 1), (_('Move Down'), place + 1)):
            if 0 <= to < len(shown):
                new, to = list(range(len(self.board.folders))), shown[to]
                new[i], new[to] = new[to], new[i]
                moves.append((name, lambda new=new: self._move(new)))
        popup_menu(row, [[(_('Open in Files'), lambda: self._open(row.tab['path'])),
                          (_('Look for New Sounds'), lambda: self.board.change('refreshTab', i))], moves,
                         [(_('Turn Off'), lambda: self._turn_off(row.tab)),
                          *([(_('Remove'), lambda: self.remove_folder(row.tab))] if not self.is_own(row.tab) else [])]],
                   x, y)

    def _turn_off(self, tab):
        self.board.change('setTabActive', tab['id'], False)
        self.toast(_('“{folder}” is off, turn it on again in the settings').format(folder=tab['name']))

    def is_own(self, tab):
        """The board's own folder, Music/Soundboard: it can be turned off, not removed"""
        return tab['path'] == self.board.state.get('ownFolder')

    def _move(self, order):
        selected = self.board.settings['selectedTab']
        if selected in order:
            self.board.call('selectTab', order.index(selected))
            if self.favorites_open:
                self.board.call('setIsOnFavorites', True)
        self.board.change('moveTabs', order)

    def remove_folder(self, tab):
        """Its files stay, and what was set for them is remembered by their names"""
        self.board.change('removeTab', tab['id'])
        self.toast(_('“{folder}” removed, its files are still there').format(folder=tab['name']))

    def add_folder(self):
        dialog = Gtk.FileDialog(title=_('Add Folders with Sounds'))
        music = GLib.get_user_special_dir(GLib.UserDirectory.DIRECTORY_MUSIC)
        if music:
            dialog.set_initial_folder(Gio.File.new_for_path(music))

        def chosen(dialog, result):
            try:
                folders = dialog.select_multiple_folders_finish(result)
            except GLib.Error:
                return
            self.open_paths([folder.get_path() for folder in folders if folder.get_path()])
        dialog.select_multiple_folders(self, None, chosen)

    def open_path(self, path):
        self.open_paths([path])

    def open_paths(self, paths):
        new = []

        def added(tabs):
            new.extend(tabs)
            if left:
                self.board.call('addTab', left.pop(0), then=added)
            elif new:
                self.favorites_open = False
                self.board.call('selectTab', new[0]['id'], then=lambda _a: self.board.reload())
            else:
                self.toast(_('On the board already'))
        left = list(paths)
        if left:
            added([])

    def open_folder(self):
        if self.tab:
            self._open(self.tab['path'])

    def _open(self, path):
        Gtk.FileLauncher(file=Gio.File.new_for_path(path)).launch(self, None, None)

    def refresh(self):
        for tab in self.board.tabs[:-1]:
            self.board.call('refreshTab', tab['id'])
        if self.board.tabs:
            self.board.change('refreshTab', self.board.tabs[-1]['id'])

    def refresh_folder(self, path):
        for tab in self.board.tabs:
            if tab['path'] == path:
                self.board.change('refreshTab', tab['id'])

    def _sort(self, _action, mode):
        if self.tab:
            self.board.change('setSortMode', self.tab['id'], mode.unpack())

    def switch_view(self):
        self.board.set(viewMode=GRID if self.board.settings['viewMode'] == LIST else LIST)
        self._fill()

    def _dropped(self, _target, files, _x, _y):
        tab = self.tab
        paths = [file for file in files.get_files() if file.get_path()]
        folders = [file for file in paths if os.path.isdir(file.get_path())]
        self.open_paths([folder.get_path() for folder in folders])
        sounds = [file for file in paths if file.get_path().lower().endswith(SOUNDS)]
        if not tab or not sounds:
            if not folders:
                self.toast(_('Open a folder first') if sounds else _('Only MP3, WAV and FLAC files can be played'))
            return bool(folders)
        self._copy(sounds, tab)
        return True

    def add_sounds(self):
        """Chosen files are copied into the open folder"""
        tab = self.tab
        if not tab:
            return
        kinds = Gtk.FileFilter(name=_('Sounds (MP3, WAV, FLAC)'))
        for end in SOUNDS:
            kinds.add_suffix(end[1:])
        filters = Gio.ListStore(item_type=Gtk.FileFilter)
        filters.append(kinds)
        dialog = Gtk.FileDialog(title=_('Add Sounds'), accept_label=_('Add'), filters=filters)
        downloads = GLib.get_user_special_dir(GLib.UserDirectory.DIRECTORY_DOWNLOAD)
        if downloads:
            dialog.set_initial_folder(Gio.File.new_for_path(downloads))

        def chosen(dialog, result):
            try:
                files = dialog.open_multiple_finish(result)
            except GLib.Error:
                return
            sounds = [file for file in files if file.get_path() and file.get_path().lower().endswith(SOUNDS)]
            if sounds:
                self._copy(sounds, tab)
        dialog.open_multiple(self, None, chosen)

    def _copy(self, sounds, tab):
        """Copies files into the folder, beside the window: a stick or a network drive may take its time"""
        def work(problems):
            for file in sounds:
                name, target = file.get_basename(), os.path.join(tab['path'], file.get_basename())
                try:
                    if os.path.exists(target):
                        problems.append(_('“{sound}” is in the folder already').format(sound=name))
                        continue
                    # under another name until it is whole: the board shows no half ones
                    shutil.copyfile(file.get_path(), target + '.part')
                    os.replace(target + '.part', target)
                except OSError as error:
                    problems.append(f'{name}: {error.strerror}')
            GLib.idle_add(done, problems)

        def done(problems):
            for problem in problems[:3]:
                self.toast(problem)
            self.refresh_folder(tab['path'])
            return GLib.SOURCE_REMOVE
        threading.Thread(target=work, args=([],), daemon=True).start()

    def from_link(self):
        if self.tab:
            LinkDialog(self, self.tab['path']).present(self)

    def _search(self):
        self.split.set_show_sidebar(True)
        self.search.grab_focus()

    # ---------- sounds ----------

    def play(self, sound):
        self.board.call('playSound', sound['id'])

    def stop_all(self):
        self.board.call('stopSounds', then=lambda _a: self.board.emit('playing'))

    def favorite(self, sound):
        self.board.change('markFavorite', sound['id'], not sound['isFavorite'])

    def edit_shortcut(self, sound):
        ShortcutDialog(self.board, sound['name'], sound['shortcut'],
                       lambda shortcut: self.board.change('setShortcut', sound['id'], shortcut),
                       sound['id']).present(self)

    def edit_volume(self, sound):
        VolumeDialog(self.board, sound).present(self)

    def show_in_files(self, sound):
        if not system.LINUX:
            Gtk.FileLauncher(file=Gio.File.new_for_path(sound['path'])).open_containing_folder(self, None, None)
            return
        uri = Gio.File.new_for_path(sound['path']).get_uri()
        self.board.bus.call('org.freedesktop.FileManager1', '/org/freedesktop/FileManager1',
                            'org.freedesktop.FileManager1', 'ShowItems', GLib.Variant('(ass)', ([uri], '')), None,
                            Gio.DBusCallFlags.NONE, -1, None, None)

    def delete(self, sound):
        trash = self.board.settings['deleteToTrash']
        dialog = Adw.AlertDialog(heading=_('Delete “{sound}”?').format(sound=sound['name']),
                                 body=_('Its file goes to the trash.') if trash else _('Its file is deleted for good.'))
        dialog.add_response('cancel', _('Cancel'))
        dialog.add_response('delete', _('Delete'))
        dialog.set_response_appearance('delete', Adw.ResponseAppearance.DESTRUCTIVE)
        dialog.set_close_response('cancel')
        dialog.connect('response',
                       lambda _d, response: response == 'delete' and self.board.change('deleteSound', sound['id']))
        dialog.present(self)

    # ---------- messages ----------

    def toast(self, text):
        self.toasts.add_toast(Adw.Toast(title=GLib.markup_escape_text(text), timeout=4))

    def _error(self, _board, code, text):
        # an app that isn't in a call is no news with every sound
        if code == NOT_RECORDING:
            if self.told_not_recording:
                return
            self.told_not_recording = True
        self.toast(text)

    def _check_shortcuts(self):
        """The shell extension takes the shortcuts: say so when it is off (only when there are shortcuts)"""
        used = any(sound['shortcut'] for sound in self.board.sounds()) or self.board.settings.get('stopShortcut')
        if not used:
            self.banner.set_revealed(False)
            return

        def told(state):
            if state == 'off':
                self.banner.set_title(_('The shortcuts are turned off in GNOME Shell'))
                self.banner.set_button_label(_('Turn On'))
            elif state == 'missing':
                self.banner.set_title(_('Log out and back in once, then the shortcuts work'))
                self.banner.set_button_label(None)
            elif state == 'install':
                self.banner.set_title(_('For the shortcuts GNOME needs a small extension'))
                self.banner.set_button_label(_('Install'))
            self.banner_state = state
            self.banner.set_revealed(state != 'on')
        system.extension_state(told)

    def _turn_on_shortcuts(self):
        if self.banner_state == 'install':
            system.install_extension()
        else:
            system.enable_extension()
        GLib.timeout_add(700, lambda: self._check_shortcuts() or GLib.SOURCE_REMOVE)

    def _show_update(self):
        updates = self.updates
        if updates.busy == 'load':
            title = _('Downloading the update… {percent} %').format(percent=updates.progress)
        elif updates.busy == 'install':
            title = _('Installing the update…')
        else:
            title = _('Version {version} is available').format(version=updates.version)
        self.news_banner.set_title(title)
        self.news_banner.set_button_label(None if updates.busy else _('Update'))
        self.news_banner.set_revealed(bool(updates.version) and updates.busy != 'check')


class SoundBoardApp(Adw.Application):
    def __init__(self):
        flags = Gio.ApplicationFlags.HANDLES_OPEN
        if system.ALONE:
            flags |= Gio.ApplicationFlags.NON_UNIQUE    # nobody to ask; the service knows of the other window
        super().__init__(application_id=APP_ID, flags=flags)
        self.board = None
        self.updates = Updates()
        self.again = False          # started once more when it has ended (after an update)
        quit_action = Gio.SimpleAction.new('quit', None)
        quit_action.connect('activate', lambda *_a: self.quit_window())
        self.add_action(quit_action)
        self.set_accels_for_action('app.quit', ['<Control>q'])
        self.set_accels_for_action('window.close', ['<Control>w'])

    def speak(self, language=None):
        """In the language of the settings; `language`: another one from now on"""
        if language is not None:
            text.save(language=language)
            text.use(language)
        Gtk.Widget.set_default_direction(
            Gtk.TextDirection.RTL if text.language in text.RIGHT_TO_LEFT else Gtk.TextDirection.LTR)
        if system.CABLE:
            self.board.call('setTexts', {'name': _('Sound Board'), 'open': _('Open Sound Board'),
                                         'stop': _('Stop All Sounds'), 'quit': _('Quit')})
        if language is not None:
            self.hold()
            old = self.window()
            old.put_away()
            old.destroy()           # (close would only close the settings in it)
            window = self.do_activate()
            self.release()
            Settings(window).present(window)

    def restart(self):
        self.again = True
        self.board.quit_service()       # the new one starts with the window
        self.quit()

    def window(self):
        """The board (a file chooser is a window too)"""
        return next((window for window in self.get_windows() if isinstance(window, SoundBoardWindow)), None)

    def quit_window(self):
        if window := self.window():
            window.close()

    def do_startup(self):
        Adw.Application.do_startup(self)
        self.board = Board()
        if system.ALONE:
            if self.board.ask('present'):
                sys.exit(0)         # the other window comes to the front
            self.board.connect('present', lambda *_a: self.activate())
            self.board.connect('gone', lambda *_a: self.quit())
        self.speak()
        look.apply()
        css = Gtk.CssProvider()
        css.load_from_path(os.path.join(HERE, 'style.css'))
        # above the MacTahoe theme, which comes as the user's own gtk.css (that has the priority USER)
        Gtk.StyleContext.add_provider_for_display(Gdk.Display.get_default(), css,
                                                  Gtk.STYLE_PROVIDER_PRIORITY_USER + 1)
        system.follow_appimage()
        system.forget_bundle()

    def do_activate(self):
        window = self.window()
        if not window:
            window = SoundBoardWindow(self, self.board)
            self.updates.look_daily()
        window.present()
        return window

    def do_open(self, files, _count, _hint):
        window = self.do_activate()
        for file in files:
            if file.get_path() and os.path.isdir(file.get_path()):
                window.open_path(file.get_path())


def main(argv):
    app = SoundBoardApp()
    status = app.run(argv)
    if app.again:
        text.give_back()
        command = system.run_program()
        if system.LINUX:
            subprocess.run(['systemctl', '--user', 'daemon-reload'], check=False, stderr=subprocess.DEVNULL)
            os.execv(command[0], command)
        subprocess.Popen(command)
    return status


if __name__ == '__main__':
    sys.exit(main(sys.argv))
