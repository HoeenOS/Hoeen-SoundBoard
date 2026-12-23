// Sound Board Hoeen: the sound board's keyboard shortcuts. On Wayland no program sees the keys typed into other
// windows (Soundux polled the X11 keyboard, so its hotkeys were dead there); GNOME Shell does, so it takes them here
// and tells the sound board's service, which D-Bus starts when it doesn't run.
//
// The service writes the shortcuts to ~/.local/state/hoeen-soundboard/shortcuts.json: they work without it running.

import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';
import Shell from 'gi://Shell';

import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const SERVICE = 'io.github.hoeenos.SoundBoard.Service';
const OBJECT = '/io/github/hoeenos/SoundBoard/Service';

// Held while playing a game (sprint, crouch, walk, push-to-talk): a shortcut counts with these held too. For mutter
// Shift+F9 is another shortcut than F9, so each one is taken with every mix of them. Mod5 is AltGr. Without Super:
// those are GNOME's.
const HELD = ['Shift', 'Control', 'Alt', 'Mod5'];

// Every key combination to take → the shortcut it stands for. One that is set itself keeps its keys; of two others the
// one with more of the keys in it gets them (Ctrl+Shift+F9 is Ctrl+F9 and not F9, when both are set).
function combinations(shortcuts) {
    const name = (mods, key) => `${mods.map(mod => `<${mod}>`).join('')}${key}`;
    const parsed = shortcuts.map(shortcut => {
        const [, mods, key] = shortcut.match(/^((?:<[^>]+>)*)(.+)$/);
        const own = [...mods.matchAll(/<([^>]+)>/g)].map(match => match[1]);
        return {shortcut, key, own, others: own.filter(mod => !HELD.includes(mod))};
    }).sort((a, b) => b.own.length - a.own.length);

    const all = new Map();
    for (const {shortcut, key, own, others} of parsed)
        all.set(name([...others, ...HELD.filter(mod => own.includes(mod))], key), shortcut);
    for (const {shortcut, key, own, others} of parsed) {
        for (let mix = 1; mix < 1 << HELD.length; mix++) {
            const held = HELD.filter((mod, i) => own.includes(mod) || mix & 1 << i);
            const combination = name([...others, ...held], key);
            if (!all.has(combination))
                all.set(combination, shortcut);
        }
    }
    return all;
}

export default class SoundBoardExtension extends Extension {
    enable() {
        this._combinations = new Map();     // key combination → its shortcut
        this._grabs = new Map();            // mutter's action id → key combination

        const folder = GLib.build_filenamev([GLib.get_user_state_dir(), 'hoeen-soundboard']);
        GLib.mkdir_with_parents(folder, 0o700);
        this._file = Gio.File.new_for_path(GLib.build_filenamev([folder, 'shortcuts.json']));
        this._monitor = this._file.monitor_file(Gio.FileMonitorFlags.WATCH_MOVES, null);
        this._monitor.connect('changed', (_monitor, _file, _other, event) => {
            if (event !== Gio.FileMonitorEvent.ATTRIBUTE_CHANGED)
                this._reload();
        });

        this._activated = global.display.connect('accelerator-activated', (_display, action) => {
            const shortcut = this._combinations.get(this._grabs.get(action));
            if (shortcut)
                this._activate(shortcut);
        });
        this._reload();
    }

    disable() {
        if (this._activated)
            global.display.disconnect(this._activated);
        this._activated = null;
        this._monitor?.cancel();
        this._monitor = null;
        this._file = null;
        for (const action of [...this._grabs.keys()])
            this._ungrab(action);
        this._grabs = null;
        this._combinations = null;
    }

    _reload() {
        const file = this._file;
        file.load_contents_async(null, (_file, result) => {
            let shortcuts = [];
            try {
                const [, contents] = file.load_contents_finish(result);
                shortcuts = JSON.parse(new TextDecoder().decode(contents)).shortcuts ?? [];
            } catch (error) {
                if (!error.matches?.(Gio.IOErrorEnum, Gio.IOErrorEnum.NOT_FOUND))
                    console.warn(`Sound Board: ${error.message}`);
            }
            if (this._file === file)    // still enabled
                this._apply(shortcuts.filter(shortcut => typeof shortcut === 'string' && shortcut));
        });
    }

    _apply(shortcuts) {
        this._combinations = combinations(shortcuts);
        const missing = new Set(this._combinations.keys());
        for (const [action, combination] of [...this._grabs]) {
            if (!missing.delete(combination))
                this._ungrab(action);
        }
        for (const combination of missing) {
            // (not while a window may take all the keys, as a VM's: mutter has no such shortcut for extensions)
            const action = global.display.grab_accelerator(combination, Meta.KeyBindingFlags.IGNORE_AUTOREPEAT);
            if (action === Meta.KeyBindingAction.NONE) {
                // with a key held besides (F4 and Alt+F4, which closes windows) it stays what it was
                if (shortcuts.includes(combination))
                    console.warn(`Sound Board: ${combination} is taken by something else`);
                continue;
            }
            Main.wm.allowKeybinding(Meta.external_binding_name_for_action(action), Shell.ActionMode.ALL);
            this._grabs.set(action, combination);
        }
    }

    _ungrab(action) {
        Main.wm.allowKeybinding(Meta.external_binding_name_for_action(action), Shell.ActionMode.NONE);
        global.display.ungrab_accelerator(action);
        this._grabs.delete(action);
    }

    _activate(shortcut) {
        Gio.DBus.session.call(SERVICE, OBJECT, SERVICE, 'Activate', new GLib.Variant('(s)', [shortcut]), null,
            Gio.DBusCallFlags.NONE, 10000, null, (connection, result) => {
                try {
                    connection.call_finish(result);
                } catch (error) {
                    console.warn(`Sound Board: ${error.message}`);
                }
            });
    }
}
