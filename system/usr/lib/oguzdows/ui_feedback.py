"""Optional, fail-safe short audible feedback for local OğuzDows GTK tools."""
from __future__ import annotations

import os
import subprocess


def enabled():
    try:
        import desktop_state
        return bool(desktop_state.load().get('feedback'))
    except (ImportError, OSError, ValueError):
        return False


def play():
    """Never make a completed operation depend on PulseAudio/PipeWire."""
    player = '/usr/bin/paplay'
    sound = '/usr/share/oguzdows/ui/confirm.wav'
    if not enabled() or not os.access(player, os.X_OK) or not os.path.isfile(sound):
        return False
    try:
        subprocess.Popen([player, '--property=media.role=event', sound], stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, close_fds=True)
        return True
    except OSError:
        return False
