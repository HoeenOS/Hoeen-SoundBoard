"""What has to be settled before GTK is loaded: the renderer, the language. And what needs no window."""

import os
import sys

USAGE = '''hoeen-soundboard [FOLDER…]      the window; adds the folders to the board
hoeen-soundboard --play NAME    plays the sound of this name (for the shortcuts of a desktop that isn't GNOME)
hoeen-soundboard --stop         stops all sounds
hoeen-soundboard --version'''


def main(argv):
    # drawn by GTK's cairo renderer (unless GSK_RENDERER says otherwise): no graphics driver loaded into the app (about
    # 115 MB less, measured), and nothing that can stay black with NVIDIA's driver
    os.environ.setdefault('GSK_RENDERER', 'cairo')

    if len(argv) > 1 and argv[1].startswith('--'):
        return command(argv[1:])
    from . import text
    text.use(text.saved().get('language', ''))
    from .main import main as window
    return window(argv)


def command(arguments):
    if arguments[0] == '--version':
        from . import system
        print(system.VERSION)
        return 0
    if arguments[0] == '--stop':
        from .service import Board
        Board().ask('stopSounds')
        return 0
    if arguments[0] == '--play' and len(arguments) == 2:
        from .service import Board
        board = Board()
        board.state = board.ask('getState')
        wanted = arguments[1].casefold()
        sound = next((sound for sound in board.sounds() if sound['name'].casefold() == wanted), None)
        return 0 if sound and board.ask('playSound', sound['id']) else 1
    print(USAGE)
    return 0 if arguments[0] == '--help' else 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
