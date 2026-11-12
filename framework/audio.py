"""The Frame's output volume and microphone, through PipeWire's own command-line client (no root)."""
import re
import subprocess

SINK = '@DEFAULT_AUDIO_SINK@'
SOURCE = '@DEFAULT_AUDIO_SOURCE@'  # the microphone
VOLUME = re.compile(r'^Volume:\s*(\d+(?:\.\d+)?)(\s*\[MUTED\])?')


def status(runner=subprocess.run, target=SINK):
    """{'available', 'volume' (0-100), 'muted'}; unavailable when PipeWire has no such device."""
    try:
        result = runner(['wpctl', 'get-volume', target], capture_output=True, text=True, timeout=1.5, check=False)
    except (OSError, subprocess.TimeoutExpired):
        return {'available': False, 'volume': None, 'muted': False}
    match = VOLUME.match(result.stdout.strip()) if result.returncode == 0 else None
    if not match:
        return {'available': False, 'volume': None, 'muted': False}
    return {'available': True, 'volume': max(0, min(100, round(float(match.group(1)) * 100))),
            'muted': bool(match.group(2))}


def _run(arguments, runner):
    try:
        result = runner(['wpctl', *arguments], capture_output=True, text=True, timeout=2, check=False)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise ValueError('Audio is unavailable') from exc
    if result.returncode != 0:
        raise ValueError('Audio is unavailable')


def set_volume(percent, runner=subprocess.run, target=SINK):
    if type(percent) not in (int, float) or not 0 <= percent <= 100:
        raise ValueError('Choose a volume from 0 to 100')
    _run(['set-volume', target, f'{round(percent) / 100:.2f}'], runner)


def set_muted(muted, runner=subprocess.run, target=SINK):
    if not isinstance(muted, bool):
        raise ValueError('Invalid mute setting')
    _run(['set-mute', target, '1' if muted else '0'], runner)
