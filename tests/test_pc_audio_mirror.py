"""Mirror Audio on a Linux PC (pc/audio_mirror.py): the headset and the speakers play together.
Every app playing to one of them is linked to the other too, from its own output ports, channel by
channel: made only while wanted and while VR Link's output is there, whatever the default output
is, never doubled, taken back exactly (by port id: two windows of one app share a name), and only
between the headset and a real device (an effects app's virtual sink is never taken for the
speakers, and apps on it are left alone)."""
import contextlib
import io
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'pc'))
sys.path.insert(1, str(ROOT / 'framework'))  # the shared modules (pc/app-files.txt)
import audio_mirror  # noqa: E402

FIIO, SPDIF, EFFECTS, HEADSET = 'alsa_output.fiio', 'alsa_output.spdif', 'easyeffects_sink', 'vrlink-sink'
PRIORITY = {FIIO: 1109, SPDIF: 736}  # WirePlumber's priority.session, as on the PC this was found on


class FakePipeWire:
    """pactl and pw-link over a few sinks (name: description, a device or virtual, channels) and apps
    playing to them. Ports and links have ids, as PipeWire's do, and two apps' ports may share a name."""

    def __init__(self):
        self.sinks = {EFFECTS: ('Easy Effects Sink', False, ('FL', 'FR')), SPDIF: ('Digital Stereo (IEC958)', True, ('FL', 'FR')),
                      FIIO: ('FiiO K5 Pro', True, ('FL', 'FR'))}
        self.default = FIIO
        self.ports = {}      # id -> name
        self.links = {}      # link id -> (output port id, input port id)
        self.next = 100
        self.modules = {}    # index: argument
        self.calls = []
        self.missing = ''
        self.link(self.new(f'{EFFECTS}:monitor_FL'), self.sink_port('ee_soe_spectrum:input_FL'))  # someone else's

    def new(self, name):
        self.ports[self.next], self.next = name, self.next + 1
        return self.next - 1

    def sink_port(self, name):
        return next((i for i, n in self.ports.items() if n == name), None) or self.new(name)

    def link(self, output, port):
        assert (output, port) not in self.links.values(), 'linked twice'
        self.links[self.next], self.next = (output, port), self.next + 1

    def play(self, app, sink, channels=('FL', 'FR')):
        """An app (a new stream, even if one of that name plays already) playing to `sink`."""
        for channel in channels:
            self.link(self.new(f'{app}:output_{channel}'), self.sink_port(f'{sink}:playback_{channel}'))

    def stop(self, app):
        gone = {i for i, n in self.ports.items() if n.startswith(app + ':')}
        self.links = {k: v for k, v in self.links.items() if v[0] not in gone}
        self.ports = {i: n for i, n in self.ports.items() if i not in gone}

    def named_links(self):
        return {(self.ports[o], self.ports[i]) for o, i in self.links.values()}

    def __call__(self, args, **kwargs):
        assert kwargs.get('timeout') and kwargs.get('capture_output')
        if args[0] == self.missing:
            raise FileNotFoundError(2, 'No such file', args[0])
        self.calls.append(args)
        out = ''
        if args[0] == 'pactl':
            out = self.pactl(args[1:])
        elif args[1:] == ['-lI']:
            linked = sorted({end for link in self.links.values() for end in link})
            for port in linked:
                out += f'{port:4d} {self.ports[port]}\n'
                for link, (o, i) in sorted(self.links.items()):
                    if o == port:
                        out += f'{link:4d}   |-> {i:4d} {self.ports[i]}\n'
                    if i == port:
                        out += f'{link:4d}   |<- {o:4d} {self.ports[o]}\n'
        elif args[1:] == ['-iI']:
            out = ''.join(f'{i:4d} {n}\n' for i, n in sorted(self.ports.items()) if ':playback_' in n or ':input_' in n)
        elif args[1] == '-d':
            del self.links[int(args[2])]
        else:
            self.link(int(args[1]), int(args[2]))
        return subprocess.CompletedProcess(args, 0, out, '')

    def pactl(self, args):
        if args == ['--format=json', 'list', 'sinks']:
            for sink, (_, _, channels) in self.sinks.items():
                for channel in channels:
                    self.sink_port(f'{sink}:playback_{channel}')
            return json.dumps([{'name': name, 'description': description,
                                'properties': {'device.api': 'alsa', 'priority.session': PRIORITY[name]} if device else
                                {'node.virtual': 'true', 'priority.session': 0}}
                               for name, (description, device, _) in self.sinks.items()])
        if args == ['get-default-sink']:
            return self.default + '\n'
        if args == ['list', 'short', 'modules']:
            return ''.join(f'{i}\tmodule-loopback\t{a}\t\n' for i, a in self.modules.items()) + '7\tmodule-null-sink\tx\t\n'
        if args[0] == 'unload-module':
            self.modules.pop(args[1])
            return ''
        raise AssertionError(args)

    def stream(self, on):
        if on:
            self.sinks[HEADSET] = ('Steam Frame (Steam Link)', False, ('FL', 'FR'))
            self.default = HEADSET
        else:
            self.sinks.pop(HEADSET, None)
            gone = {i for i, n in self.ports.items() if n.startswith(HEADSET + ':')}
            self.links = {k: v for k, v in self.links.items() if not gone & set(v)}
            self.ports = {i: n for i, n in self.ports.items() if i not in gone}
            self.default = FIIO

    def heard(self, app):
        """Where `app` plays: {sink: channels}."""
        out = {}
        for o, i in self.named_links():
            if o.startswith(app + ':'):
                sink, _, port = i.rpartition(':')
                out.setdefault(sink, set()).add(port.replace('playback_', ''))
        return out


STEREO = {'FL', 'FR'}


class AudioMirrorTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / 'audio_mirror.json'
        self.pw = FakePipeWire()

    def test_apps_play_in_the_headset_and_on_the_speakers_only_while_streaming(self):
        pw = self.pw
        pw.play('Zen', FIIO)
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        # Off, and not streaming: the speakers are remembered, nothing is made.
        self.assertEqual(mirror.sync(now=0), {
            'on': False, 'active': False, 'speakers': 'FiiO K5 Pro', 'device': '',
            'devices': [{'name': FIIO, 'label': 'FiiO K5 Pro'}, {'name': SPDIF, 'label': 'Digital Stereo (IEC958)'}],
            'reason': ''})
        # On before streaming: waits for VR Link's output.
        self.assertEqual(mirror.set(True)['reason'], 'Plays while the Frame streams from this PC')
        self.assertFalse(mirror.public()['active'])
        self.assertEqual(pw.heard('Zen'), {FIIO: STEREO})
        # Streaming, VR Link's output the default, the browser still on the speakers (WirePlumber put
        # it back there): it plays in the headset too; an app on the headset plays on the speakers too.
        pw.stream(True)
        pw.play('plasmashell', HEADSET)
        status = mirror.sync()
        self.assertEqual((status['active'], status['speakers'], status['reason']), (True, 'FiiO K5 Pro', ''))
        self.assertEqual(pw.heard('Zen'), {FIIO: STEREO, HEADSET: STEREO})
        self.assertEqual(pw.heard('plasmashell'), {HEADSET: STEREO, FIIO: STEREO})
        # Checked again: kept, not doubled (FakePipeWire refuses a second identical link).
        mirror.sync()
        # A new app is found at the next check; one that stopped leaves nothing behind.
        pw.play('game', HEADSET)
        pw.stop('plasmashell')
        mirror.sync()
        self.assertEqual(pw.heard('game'), {HEADSET: STEREO, FIIO: STEREO})
        # A restart knows its links again (they are kept with the choice).
        again = audio_mirror.AudioMirror(self.path, run=pw)
        self.assertTrue(again.on)
        again.sync()
        # Off: exactly its own links go; the apps' own links and other people's stay.
        self.assertFalse(again.set(False)['active'])
        self.assertEqual((pw.heard('Zen'), pw.heard('game')), ({FIIO: STEREO}, {HEADSET: STEREO}))
        self.assertIn((f'{EFFECTS}:monitor_FL', 'ee_soe_spectrum:input_FL'), pw.named_links())

    def test_two_windows_of_one_app_are_told_apart(self):
        # Two streams named alike: links by port id, so each is mirrored and taken back on its own.
        pw = self.pw
        pw.stream(True)
        pw.play('Zen', HEADSET)
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        pw.play('Zen', HEADSET)
        mirror.set(True)
        to_fiio = lambda: sorted(o for o, i in pw.links.values() if pw.ports[o].startswith('Zen:') and FIIO in pw.ports[i])
        self.assertEqual(len(to_fiio()), 4, 'both windows, both channels')
        pw.stop('Zen')
        pw.play('Zen', HEADSET)
        mirror.sync()
        self.assertEqual(len(to_fiio()), 2, "the closed window's links went with it; the new one has its own")
        mirror.set(False)
        self.assertEqual((to_fiio(), pw.heard('Zen')), ([], {HEADSET: STEREO}))

    def test_each_change_of_what_is_mirrored_is_one_journal_line(self):
        # A device stayed silent in a headset test with nothing to say which links were made.
        pw, err = self.pw, io.StringIO()
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        mirror.sync(now=0)
        pw.stream(True)
        pw.play('Zen', HEADSET)
        with contextlib.redirect_stderr(err):
            mirror.set(True)
            mirror.sync()  # nothing changed: no line
            pw.play('chime', HEADSET)
            mirror.sync()  # an app joins: a line
            pw.stop('chime')
            mirror.sync()  # one going is no news (system sounds come and go): no line
            pw.play('chime', HEADSET)
            mirror.sync()  # nor its coming back
            mirror.set_device(SPDIF)
            mirror.set(False)
        self.assertEqual(err.getvalue().splitlines(), [
            'FrameWork PC: Mirror Audio Steam Frame (Steam Link) and FiiO K5 Pro play together (Zen); '
            'Mirror Device Automatic: FiiO K5 Pro',
            'FrameWork PC: Mirror Audio Steam Frame (Steam Link) and FiiO K5 Pro play together (Zen, chime); '
            'Mirror Device Automatic: FiiO K5 Pro',
            'FrameWork PC: Mirror Audio Steam Frame (Steam Link) and Digital Stereo (IEC958) play together (Zen, chime); '
            'Mirror Device Digital Stereo (IEC958)',
            'FrameWork PC: Mirror Audio off; Mirror Device Digital Stereo (IEC958)'])
        self.assertEqual(pw.heard('Zen'), {HEADSET: STEREO})

    def test_an_effects_apps_sink_is_never_the_speakers_and_its_apps_are_left_alone(self):
        """EasyEffects' sink (listed first, the default at times) was taken for the speakers: the
        copy went into the effects app, which played it back into VR Link's output, over and over."""
        pw = self.pw
        pw.stream(True)  # first run while streaming: the real device WirePlumber ranks highest
        pw.play('music', EFFECTS)
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        self.assertEqual(mirror.set(True)['speakers'], 'FiiO K5 Pro')
        pw.default = EFFECTS  # not remembered as the speakers
        mirror.sync()
        self.assertNotEqual(json.loads(self.path.read_text())['speakers'], EFFECTS)
        self.assertEqual(pw.heard('music'), {EFFECTS: STEREO}, 'it plays on a device of its own')

    def test_an_old_copy_and_loopback_are_removed_and_off_is_cheap(self):
        pw = self.pw
        pw.modules['536870916'] = f'source=vrlink-sink.monitor sink={FIIO} sink_input_properties=media.name={audio_mirror.TAG}'
        pw.modules['9'] = 'source=mic sink=x'
        pw.stream(True)
        for channel in ('FL', 'FR'):  # 1.2.1's copy: the headset's monitor to the speakers
            pw.link(pw.new(f'{HEADSET}:monitor_{channel}'), pw.sink_port(f'{FIIO}:playback_{channel}'))
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        mirror.sync(now=100)
        self.assertEqual(pw.modules, {'9': 'source=mic sink=x'})
        self.assertFalse([link for link in pw.named_links() if link[0].startswith(HEADSET + ':monitor')])
        # Off: looked at again only every OFF_CHECK_SECONDS (to keep knowing the speakers).
        pw.calls.clear()
        mirror.sync(now=110)
        self.assertEqual(pw.calls, [])
        mirror.sync(now=100 + audio_mirror.OFF_CHECK_SECONDS)
        self.assertTrue(pw.calls)

    def test_a_chosen_mirror_device_is_that_device_or_nothing(self):
        pw = self.pw
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        mirror.set(True)
        pw.stream(True)
        pw.play('Zen', HEADSET)
        status = mirror.set_device(SPDIF)
        self.assertEqual((status['device'], status['speakers'], status['active']), (SPDIF, 'Digital Stereo (IEC958)', True))
        self.assertEqual(pw.heard('Zen'), {HEADSET: STEREO, SPDIF: STEREO})
        self.assertEqual([d['name'] for d in status['devices']], [FIIO, SPDIF], 'real devices only, best ranked first')
        # Its device gone (switched off): nothing plays there, and it says so; never another device.
        del pw.sinks[SPDIF]
        pw.links = {k: v for k, v in pw.links.items() if SPDIF not in pw.ports[v[1]]}
        status = mirror.sync()
        self.assertEqual((status['active'], status['reason']), (False, 'Digital Stereo (IEC958) is not connected'))
        self.assertEqual(pw.heard('Zen'), {HEADSET: STEREO})
        self.assertEqual(status['devices'][-1], {'name': SPDIF, 'label': 'Digital Stereo (IEC958) (not connected)'})
        # Remembered, with its name, after a restart.
        again = audio_mirror.AudioMirror(self.path, run=pw)
        self.assertEqual(again.sync()['reason'], 'Digital Stereo (IEC958) is not connected')
        # Automatic again: the speakers.
        self.assertEqual(again.set_device('')['speakers'], 'FiiO K5 Pro')
        self.assertEqual(pw.heard('Zen'), {HEADSET: STEREO, FIIO: STEREO})
        for bad in (7, 'bad name;rm', 'x' * 300):
            with self.assertRaises(ValueError):
                again.set_device(bad)

    def test_apps_on_another_device_are_left_alone(self):
        pw = self.pw
        mirror = audio_mirror.AudioMirror(self.path, run=pw)
        mirror.set_device(FIIO)
        mirror.set(True)
        pw.stream(True)
        pw.play('game', SPDIF)
        mirror.sync()
        self.assertEqual(pw.heard('game'), {SPDIF: STEREO})

    def test_channels_mono_and_missing_tools(self):
        inputs = {'b:playback_FL', 'b:playback_FR', 'm:playback_MONO'}
        self.assertEqual(audio_mirror.mirror_channels('FL', 'b', inputs), ['b:playback_FL'])
        self.assertEqual(audio_mirror.mirror_channels('MONO', 'b', inputs), ['b:playback_FL', 'b:playback_FR'])
        self.assertEqual(audio_mirror.mirror_channels('FR', 'm', inputs), ['m:playback_MONO'])
        self.assertEqual(audio_mirror.mirror_channels('RL', 'b', inputs), [])
        self.assertEqual(audio_mirror.parse_graph(' 76 Zen:output_FL\n 140   |->  190 fiio:playback_FL\n'),
                         ({76: 'Zen:output_FL', 190: 'fiio:playback_FL'}, {140: (76, 190)}))
        for tool in ('pw-link', 'pactl'):
            self.pw.missing = tool
            mirror = audio_mirror.AudioMirror(self.path, run=self.pw)
            self.assertEqual(mirror.set(True)['reason'], f'Needs PipeWire ({tool} was not found)')

    def test_pipewire_not_answering_and_bad_switch(self):
        def broken(args, **kwargs):
            return subprocess.CompletedProcess(args, 1, '', 'Connection failure')
        mirror = audio_mirror.AudioMirror(self.path, run=broken)
        self.assertEqual(mirror.sync()['reason'], 'PipeWire is not answering')
        with self.assertRaises(ValueError):
            mirror.set('yes')


if __name__ == '__main__':
    unittest.main()
