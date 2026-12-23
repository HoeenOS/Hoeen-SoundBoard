"""Sound Board.app starts here: PyInstaller's own Python; the window's code lies beside it as on the other systems"""

import os
import sys

sys.path.insert(0, os.path.join(sys._MEIPASS, 'share', 'hoeen-soundboard'))

from hoeensoundboard.start import main  # noqa: E402

sys.exit(main(sys.argv))
