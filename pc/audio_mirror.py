"""Mirror Audio (Linux): while the Frame streams from this PC, the sound plays in the headset and on
a device of the PC's (the Mirror Device) together.

Every app playing to one of the two also plays to the other: beside the link an app already has to
the headset (VR Link's output, `vrlink-sink`) or to the Mirror Device, a direct PipeWire link goes
from the same output port to the other one, channel by channel. Apps choose their own outputs
(WirePlumber puts each back on the one it used last), so the default output says little about
where the sound is: copying one output's monitor to the other (as 1.2.1 did) left an app on the
speakers silent in the headset while the headset was the default. And an app's own output carries
only its own sound, so a copy can never reach itself. Apps on any other output (another device, an
effects app's virtual sink) are left alone.

The Mirror Device is a real device (an output with a `device.api`: ALSA, Bluetooth), never a
virtual one. Chosen (`set_device`), it is that device or nothing: one not connected is said so,
never swapped for another. Automatic (''), it is the device that was the default before VR Link
took it, remembered whenever a device is the default, else the one WirePlumber ranks highest.
The choices, and the links this made (to take back exactly those), are kept in `path`. Links are
made by port id (two windows of one app share a name); a new app is found at the next check.
Links an older version made from an output's monitor, and its loopback module (tagged TAG), are
removed. (On Windows, SteamVR mirrors audio itself: framework_pc.py sets audio/enablePlaybackMirror
instead.)

Standard library only."""
import json
import re
import subprocess
import sys
import threading
import time
from pathlib import Path
import storage

VR_SINKS = ('vrlink-sink',)
TAG = 'framework-audio-mirror'  # the loopback module 1.3.0 builds before beta.1 made
MONITOR, PLAYBACK = 'monitor_', 'playback_'
OFF_CHECK_SECONDS = 30  # while off: how often the outputs are looked at (the device list, the speakers)
SINK_NAME = re.compile(r'^[A-Za-z0-9_.:@+-]{1,255}$')
FAILED = (OSError, RuntimeError, ValueError, subprocess.SubprocessError)


def is_device(sink):
    """A real output device (ALSA, Bluetooth), not a virtual sink (an effects app's, a null sink)."""
    properties = sink.get('properties')
    return isinstance(properties, dict) and bool(properties.get('device.api'))


def priority(sink):
    """WirePlumber's own ranking of an output (priority.session: what it picks when nothing is chosen)."""
    try:
        return int(sink['properties'].get('priority.session', 0))
    except (KeyError, TypeError, ValueError, AttributeError):
        return 0


PORT_LINE = re.compile(r'^\s*(\d+) (\S.*)$')
LINK_LINE = re.compile(r'^\s*(\d+)\s+\|(->|<-)\s+(\d+) (\S.*)$')


def parse_graph(listing):
    """`pw-link -lI` as ({port id: name}, {link id: (output port id, input port id)})."""
    ports, links, port = {}, {}, None
    for line in listing.splitlines():
        if found := LINK_LINE.match(line):
            if port is None:
                continue
            link, direction, other, name = int(found[1]), found[2], int(found[3]), found[4].strip()
            ports[other] = name
            links[link] = (port, other) if direction == '->' else (other, port)
        elif found := PORT_LINE.match(line):
            port = int(found[1])
            ports[port] = found[2].strip()
    return ports, links


def parse_ports(listing):
    """`pw-link -iI` (or -oI) as {port id: name}."""
    return {int(found[1]): found[2].strip() for line in listing.splitlines() if (found := PORT_LINE.match(line))}


def sink_channel(port):
    """(sink, channel) for a sink's playback port ('vrlink-sink:playback_FL'), else None."""
    node, _, name = port.rpartition(':')
    return (node, name[len(PLAYBACK):]) if node and name.startswith(PLAYBACK) else None


def mirror_channels(channel, target, inputs):
    """The playback ports of `target` that a stream's `channel` goes to: the same channel, else the
    target's only one (MONO); a mono stream to each side of a stereo target."""
    same = f'{target}:{PLAYBACK}{channel}'
    if same in inputs:
        return [same]
    if channel == 'MONO':
        return [name for name in (f'{target}:{PLAYBACK}FL', f'{target}:{PLAYBACK}FR') if name in inputs]
    mono = f'{target}:{PLAYBACK}MONO'
    return [mono] if mono in inputs else []


class AudioMirror:
    def __init__(self, path, run=subprocess.run):
        self.path, self.run = Path(path), run
        self.lock = threading.Lock()
        saved = storage.read_json(self.path, {}, dict)
        self.on = saved.get('on') is True
        text = lambda key: saved.get(key) if isinstance(saved.get(key), str) else ''
        self.speakers = text('speakers') or None   # the device last seen as the default (Automatic)
        self.device = text('device') if SINK_NAME.match(text('device')) else ''  # the chosen device; '' Automatic
        self.labels = {self.device: text('device_label')} if self.device and text('device_label') else {}
        # The links this made, as (output port id, its name, input port id, its name).
        self.made = {tuple(link) for link in saved.get('links', []) if isinstance(link, list) and len(link) == 4
                     and type(link[0]) is int and type(link[2]) is int and all(isinstance(link[i], str) for i in (1, 3))}
        self.logged = None  # (the pair, the apps mirrored with it so far) at the last journal line
        self.state = {'active': False, 'speakers': None, 'devices': [], 'reason': ''}
        self.checked_at = float('-inf')  # the first check also removes what an earlier run left

    def public(self):
        return {'on': self.on, 'device': self.device, **self.state}

    def set(self, on):
        if type(on) is not bool:
            raise ValueError('Mirror Audio must be on or off')
        with self.lock:
            self.on = on
            self.checked_at = float('-inf')
            self._save()
        return self.sync()

    def set_device(self, name):
        """The Mirror Device by its output name, or '' for Automatic."""
        if not isinstance(name, str) or (name and not SINK_NAME.match(name)):
            raise ValueError('Invalid mirror device')
        with self.lock:
            self.device = name
            self.checked_at = float('-inf')
            self._save()
        return self.sync()

    def sync(self, now=None):
        """Makes the links match the choice; returns public(). While off, only every OFF_CHECK_SECONDS."""
        with self.lock:
            now = time.monotonic() if now is None else now
            if not self.on and now - self.checked_at < OFF_CHECK_SECONDS:
                return self.public()
            first = self.checked_at == float('-inf')
            self.checked_at = now
            try:
                self._sync(first)
            except FileNotFoundError as exc:
                missing = 'pw-link' if 'pw-link' in str(exc) else 'pactl'
                self._failed(f'Needs PipeWire ({missing} was not found)')
            except FAILED:
                self._failed('PipeWire is not answering')
            return self.public()

    def _failed(self, reason):
        self.state = {**self.state, 'active': False, 'reason': reason}

    def _sync(self, first=False):
        sinks = [sink for sink in json.loads(self._run('pactl', '--format=json', 'list', 'sinks'))
                 if isinstance(sink, dict) and isinstance(sink.get('name'), str)]
        names = {sink['name']: sink.get('description') or sink['name'] for sink in sinks}
        # Real devices, the one WirePlumber ranks highest first (the speakers when none is remembered).
        devices = [sink['name'] for sink in sorted(sinks, key=priority, reverse=True)
                   if is_device(sink) and sink['name'] not in VR_SINKS]
        self.labels.update({name: names[name] for name in devices})
        default = self._run('pactl', 'get-default-sink').strip()
        if default in devices and default != self.speakers:
            self.speakers = default
            self._save()
        if self.device:
            device = self.device if self.device in devices else None
        else:
            device = self.speakers if self.speakers in devices else next(iter(devices), None)
        headset = next((name for name in VR_SINKS if name in names), None)
        if first:
            self._remove_old_loopbacks()
        ports, links = parse_graph(self._run('pw-link', '-lI'))
        pair = (headset, device) if self.on and headset and device else ()
        made = {link for link in self.made if ports.get(link[0]) == link[1] and ports.get(link[2]) == link[3]}
        # Where each app plays, by the links it has itself (not the ones this made).
        plays = {}   # output port id -> {sink: channel}
        for output, port in links.values():
            target = sink_channel(ports[port])
            if target and target[0] in pair and MONITOR not in ports[output] and \
                    (output, ports[output], port, ports[port]) not in made:
                plays.setdefault(output, {})[target[0]] = target[1]
        # Every output's inputs, linked or not (-lI lists only ports with links).
        inputs = {name: ident for ident, name in parse_ports(self._run('pw-link', '-iI')).items()
                  if sink_channel(name) and sink_channel(name)[0] in pair} if pair else {}
        want = set()
        for output, targets in plays.items():
            for sink, channel in targets.items():
                other = pair[1] if sink == pair[0] else pair[0]
                if other not in targets:
                    want |= {(output, ports[output], inputs[name], name) for name in mirror_channels(channel, other, inputs)}
        for link, (output, port) in sorted(links.items()):
            here = (output, ports[output], port, ports[port])
            if (here in made and here not in want) or self._old_mirror_link(ports[output], ports[port], devices):
                self._run('pw-link', '-d', str(link))
                made.discard(here)
        present = {(output, ports[output], port, ports[port]) for output, port in links.values()}
        for link in sorted(want - present):
            self._run('pw-link', str(link[0]), str(link[2]))
            made.add(link)
        if made != self.made:
            self.made = made
            self._save()
        self.state = {'active': bool(pair), 'speakers': self._label(device) if device else None,
                      'devices': [{'name': name, 'label': self.labels[name]} for name in devices] +
                      ([{'name': self.device, 'label': self._label(self.device) + ' (not connected)'}]
                       if self.device and self.device not in devices else []),
                      'reason': self._reason(pair, headset, device)}
        # A line when the pair changes or an app joins it (system sounds come and go every few seconds:
        # one going is no news).
        playing = {ports[output].rpartition(':')[0] for output, *_ in want}
        logged_pair, heard = self.logged or ((), set())
        if pair != logged_pair or not playing <= heard or first or self.logged is None:
            heard = playing | (heard if pair == logged_pair else set())
            self.logged = (pair, heard)
            self._log_change(pair, tuple(sorted(playing)), names, device)

    def _reason(self, pair, headset, device):
        if pair or not self.on:
            return ''
        if self.device and not device:
            return f'{self._label(self.device)} is not connected'
        if not device:
            return 'No speakers found'
        return 'Plays while the Frame streams from this PC'

    def _log_change(self, pair, playing, names, device):
        """One journal line whenever what is mirrored changes."""
        label = lambda name: names.get(name, name)
        if pair:
            apps = ', '.join(playing) or 'nothing playing yet'
            text = f'{label(pair[0])} and {label(pair[1])} play together ({apps})'
        elif not self.on:
            text = 'off'
        else:
            text = 'on, no copy' + (f' ({self.state["reason"]})' if self.state.get('reason') else '')
        chosen = label(self.device) if self.device else f'Automatic: {label(device) if device else "none"}'
        print(f'FrameWork PC: Mirror Audio {text}; Mirror Device {chosen}', file=sys.stderr, flush=True)

    def _label(self, name):
        return self.labels.get(name) or name

    @staticmethod
    def _old_mirror_link(output, port, devices):
        """A link 1.3.0 builds before beta.1 made: one output's monitor to another's
        playback (VR Link's output and a device, or two devices)."""
        node, _, channel = output.rpartition(':')
        target, _, other = port.rpartition(':')
        if not (channel.startswith(MONITOR) and other.startswith(PLAYBACK)) or node == target:
            return False
        ends = (*VR_SINKS, *devices)
        return node in ends and target in ends

    def _remove_old_loopbacks(self):
        for line in self._run('pactl', 'list', 'short', 'modules').splitlines():
            parts = line.split('\t')
            if len(parts) >= 3 and parts[1] == 'module-loopback' and TAG in parts[2]:
                self._run('pactl', 'unload-module', parts[0])

    def _run(self, *args):
        result = self.run(list(args), capture_output=True, text=True, timeout=3)
        if result.returncode:
            raise RuntimeError((result.stderr or '').strip()[:200] or f'{args[0]} failed')
        return result.stdout

    def _save(self):
        try:
            storage.write_json(self.path, {'on': self.on, 'speakers': self.speakers, 'device': self.device,
                                           'device_label': self.labels.get(self.device, ''),
                                           'links': [list(link) for link in sorted(self.made)]})
        except OSError:
            pass
