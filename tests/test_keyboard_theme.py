"""Keyboard theme: settings, the colours it resolves, which page it reaches, and the RPC."""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

from framework.config import Store, default, validate
from framework.customization import CLASSIC_COLORS, THEMES, save_theme, theme_colors
from framework.keyboard_theme import (COLOR_ROLES, KeyboardTheme, change_keyboard, keyboard_config,
                                      keyboard_pages, resolved_colors, keyboard_settings)
from framework.server import FrameWork

ROOT = Path(__file__).resolve().parents[1]
KEYBOARD = {'type': 'page', 'id': 'keyboard', 'webSocketDebuggerUrl': 'ws://x/devtools/page/keyboard',
            'url': 'about:blank?vrOverlayKey=valve.steam.gamepadui.keyboard'}
MAIN = {'type': 'page', 'id': 'main', 'webSocketDebuggerUrl': 'ws://x/devtools/page/main',
        'url': 'about:blank?vrOverlayKey=valve.steam.gamepadui.main'}


class KeyboardSettingsTest(unittest.TestCase):
    def test_off_by_default_and_colours_follow_the_theme(self):
        ember = {'theme': 'ember'}
        self.assertIsNone(keyboard_config(ember, theme_colors(ember)), 'Steam\'s own keyboard until switched on')
        change_keyboard(ember, {'enabled': True})
        config = keyboard_config(ember, theme_colors(ember))
        colors = THEMES['ember']['colors']
        self.assertEqual(config['colors'], {'background': colors['surface'], 'key': colors['surface-raised'],
                                            'label': CLASSIC_COLORS['text'], 'special': colors['control'],
                                            'highlight': colors['accent'], 'active': colors['selected'],
                                            'hover': colors['accent'], 'pressed': colors['accent']})
        self.assertEqual((config['style'], config['roundness'], config['key_opacity'], config['background_opacity']),
                         ('glow', 6, 100, 92))
        self.assertIsNone(keyboard_config(ember, theme_colors(ember), enabled=False), 'Customization off')
        # Classic has no colours of its own: FrameWork's Classic palette.
        classic = {'keyboard': {'enabled': True}}
        self.assertEqual(keyboard_config(classic, {})['colors']['highlight'], CLASSIC_COLORS['accent'])

    def test_chosen_colours_win_and_none_follows_the_theme_again(self):
        conf = {'theme': 'mint'}
        change_keyboard(conf, {'enabled': True, 'style': 'outline', 'roundness': 12,
                               'colors': {'highlight': '#FF0000', 'key': '#101010'}})
        self.assertEqual(conf['keyboard']['colors'], {'highlight': '#ff0000', 'key': '#101010'})
        colors = resolved_colors(keyboard_settings(conf), theme_colors(conf))
        self.assertEqual((colors['highlight'], colors['key'], colors['background']),
                         ('#ff0000', '#101010', THEMES['mint']['colors']['surface']))
        first = keyboard_config(conf, theme_colors(conf))['hash']
        change_keyboard(conf, {'colors': {'highlight': None}})
        self.assertEqual(conf['keyboard']['colors'], {'key': '#101010'})
        self.assertNotEqual(keyboard_config(conf, theme_colors(conf))['hash'], first)
        self.assertEqual(set(COLOR_ROLES), {'background', 'key', 'label', 'special', 'highlight', 'active',
                                            'hover', 'pressed'})

    def test_a_theme_can_set_keyboard_colours_and_the_keyboard_tab_still_wins(self):
        conf = {'theme': 'ember', 'keyboard': {'enabled': True}}
        save_theme(conf, 'Ember', {'keyboard-highlight': '#00ff00', 'keyboard-key': '#222222'}, 'ember')
        colors = resolved_colors(keyboard_settings(conf), theme_colors(conf))
        self.assertEqual((colors['highlight'], colors['key'], colors['hover'], colors['pressed']),
                         ('#00ff00', '#222222', '#00ff00', '#00ff00'), 'pointed-at and pressed follow it')
        self.assertEqual(colors['background'], THEMES['ember']['colors']['surface'])
        change_keyboard(conf, {'colors': {'highlight': '#ff0000'}})
        self.assertEqual(resolved_colors(keyboard_settings(conf), theme_colors(conf))['highlight'], '#ff0000')

    def test_invalid_changes_are_refused_and_change_nothing(self):
        conf = {'keyboard': {'enabled': True, 'roundness': 4}}
        for bad in ({'style': 'neon'}, {'roundness': 17}, {'roundness': 3.5}, {'key_opacity': 10},
                    {'background_opacity': 101}, {'enabled': 'yes'}, {'colors': {'glow': '#000000'}},
                    {'colors': {'key': 'red'}}, {'colors': {}}, {'unknown': 1}, {}, None):
            with self.assertRaises(ValueError, msg=bad):
                change_keyboard(json.loads(json.dumps(conf)), bad)
        self.assertEqual(conf, {'keyboard': {'enabled': True, 'roundness': 4}})

    def test_config_validation(self):
        config = default()
        config['modules']['customization']['keyboard'] = {'enabled': True, 'style': 'raised', 'colors': {'label': '#ffffff'}, 'size': 150}
        validate(config)
        for bad in ({'enabled': 1}, {'style': 'x'}, {'colors': {'key': '#fff'}}, {'extra': True}, [], {'size': 40}, {'size': 1.5}):
            config['modules']['customization']['keyboard'] = bad
            with self.assertRaises(ValueError, msg=bad):
                validate(config)

    def test_only_steams_keyboard_page(self):
        self.assertEqual(keyboard_pages([KEYBOARD, MAIN, {'type': 'page'}], 8080), [KEYBOARD])
        self.assertEqual(keyboard_pages([KEYBOARD], 8087), [], 'SteamVR\'s pages are left alone')
        self.assertEqual(KeyboardTheme.PORTS, (8080,))


class KeyboardThemeSyncTest(unittest.IsolatedAsyncioTestCase):
    async def test_sync_reaches_the_keyboard_and_restores_it(self):
        calls = []

        async def list_pages(port):
            return [KEYBOARD, MAIN]

        theme = KeyboardTheme(list_pages=list_pages)

        async def evaluate(tab, port, config):
            calls.append((port, tab['id'], (config or {}).get('hash')))
        theme.evaluate = evaluate
        conf = {'theme': 'ember', 'keyboard': {'enabled': True}}
        theme.want(keyboard_config(conf, theme_colors(conf)))
        await theme.sync(0)
        self.assertEqual(calls, [(8080, 'keyboard', theme.wanted['hash'])], 'the keyboard page only')
        calls.clear()
        await theme.restore()
        self.assertEqual(calls, [(8080, 'keyboard', None)], 'Steam\'s keyboard back on exit')

    async def test_rpc(self):
        with tempfile.TemporaryDirectory() as directory:
            app = FrameWork(Store(Path(directory) / 'layout.json'))

            async def send(which, expr, require_truthy=False):
                return True
            app.send_js = send
            rpc = lambda action, **arg: app.rpc('main', {'action': action, 'arg': arg})
            self.assertIsNone(app.keyboard_theme.wanted)
            await rpc('set_theme', theme='ember')
            state = await rpc('set_keyboard_theme', changes={'enabled': True, 'style': 'flat'})
            self.assertEqual(state['config']['modules']['customization']['keyboard'], {'enabled': True, 'style': 'flat'})
            self.assertEqual(app.keyboard_theme.wanted['colors']['highlight'], THEMES['ember']['colors']['accent'])
            await rpc('set_theme', theme='mint')
            self.assertEqual(app.keyboard_theme.wanted['colors']['highlight'], THEMES['mint']['colors']['accent'],
                             'follows a theme change')
            await rpc('set_keyboard_theme', changes={'colors': {'highlight': '#123456'}})
            self.assertEqual(app.keyboard_theme.wanted['colors']['highlight'], '#123456')
            with self.assertRaises(ValueError):
                await rpc('set_keyboard_theme', changes={'roundness': 99})
            self.assertEqual(app.store.state['modules']['customization']['keyboard'],
                             {'enabled': True, 'style': 'flat', 'colors': {'highlight': '#123456'}}, 'unchanged')
            await rpc('set_module_enabled', module_id='customization', enabled=False)
            self.assertIsNone(app.keyboard_theme.wanted, 'disabling Customization restores Steam\'s keyboard')
            # Systems → Keyboard: which keyboard and its layouts need no module; its look does.
            await rpc('set_keyboard_theme', changes={'takeover': True, 'layout': '75'})
            self.assertTrue(app.store.state['modules']['customization']['keyboard']['takeover'])
            with self.assertRaisesRegex(ValueError, 'Customization is disabled'):
                await rpc('set_keyboard_theme', changes={'takeover': False, 'style': 'flat'})
            await rpc('set_keyboard_theme', changes={'takeover': False})
            await rpc('set_module_enabled', module_id='customization', enabled=True)
            reloaded = FrameWork(Store(Path(directory) / 'layout.json'))
            self.assertEqual(reloaded.keyboard_theme.wanted, app.keyboard_theme.wanted, 'kept across restarts')
            await rpc('set_keyboard_theme', changes={'enabled': False})
            self.assertIsNone(app.keyboard_theme.wanted)


class KeyboardScriptTest(unittest.TestCase):
    """modules/customization/keyboard_theme.js against a stand-in for Steam's keyboard page."""

    def run_script(self, configs):
        program = r'''
const fs = require('fs');
const source = fs.readFileSync(process.argv[1], 'utf8');
const configs = JSON.parse(process.argv[2]);
const styles = new Map();
const rule = (selectorText, props) => ({selectorText, style: {getPropertyValue: name => props[name] || ''}});
const sheet = {ownerNode: {}, cssRules: [
  rule('._root.DefaultTheme', {'--key-background-color': 'rgb(20, 20, 20)'}),
  rule('._key._focused', {'background-color': 'var(--key-focused-background-color)'}),
  rule('._emoji:hover, ._key._touched, ._key:hover', {'background-color': 'var(--key-touched-background-color)'}),
]};
const key = {classList: ['_key', 'Col_1', 'KeyTheme_q']};
global.window = {};
global.document = {
  styleSheets: [sheet], head: {appendChild: el => styles.set(el.id, el)},
  querySelector: selector => selector === '[class*="KeyTheme_"]' ? key : null,
  getElementById: id => { const el = styles.get(id); return el && {...el, remove: () => styles.delete(id)}; },
  createElement: () => ({dataset: {}}),
};
const results = configs.map(config => {
  const result = eval('(' + source + ')')(config);
  const style = [...styles.values()][0];
  return {result, css: style ? style.textContent : null};
});
console.log(JSON.stringify(results));
'''
        out = subprocess.run(['node', '-e', program, str(ROOT / 'modules/customization/keyboard_theme.js'),
                              json.dumps(configs)], capture_output=True, text=True, check=True).stdout
        return json.loads(out)

    def test_styles_the_keyboard_through_its_variables_and_reverts(self):
        conf = {'theme': 'ember', 'keyboard': {'enabled': True, 'roundness': 9, 'colors': {'highlight': '#ff0000'}}}
        config = keyboard_config(conf, theme_colors(conf))
        applied, again, removed = self.run_script([config, config, None])
        self.assertEqual(applied['result'], {'applied': True, 'found': True, 'states': 3})
        css = applied['css']
        self.assertIn('._root{--background-color:rgba(37, 26, 27, 0.920)!important', css)
        self.assertIn('--key-focused-background-color:#ff0000!important', css, 'hover follows the highlight')
        self.assertIn('--key-touched-background-color:#ff0000!important', css, 'and so does pressed')
        self.assertIn('--key-touched-color:#ffffff!important', css, 'white text on a dark highlight')
        self.assertIn('._root [class*="KeyTheme_"]{border-radius:9px!important', css)
        # A key pointed at (Steam's focused state, and :hover) and one pressed (touched, :active).
        self.assertIn('._root ._key._focused,._root ._key:hover,._root [class*="KeyTheme_"]:hover,'
                      '._root [class*="KeyTheme_"]:focus{', css, 'pointed-at selectors found')
        self.assertIn('._root ._key._touched,._root [class*="KeyTheme_"]:active{background:#ff0000!important;'
                      'color:#ffffff!important;', css, 'pressed selectors found')
        self.assertLess(css.index('._key._focused,'), css.index('._key._touched,'), 'pressed wins over pointed at')
        self.assertNotIn('_emoji', css, 'only the keys\' own state selectors')
        self.assertEqual(again['result'], {'applied': True, 'unchanged': True})
        self.assertEqual(removed, {'result': {'applied': False, 'restored': True}, 'css': None})

    def test_hover_and_pressed_colours(self):
        conf = {'theme': 'ember', 'keyboard': {'enabled': True, 'style': 'flat',
                                               'colors': {'hover': '#00ff00', 'pressed': '#0000ff'}}}
        config = keyboard_config(conf, theme_colors(conf))
        self.assertEqual((config['colors']['hover'], config['colors']['pressed']), ('#00ff00', '#0000ff'))
        css = self.run_script([config])[0]['css']
        self.assertIn('--key-focused-background-color:#00ff00!important', css)
        self.assertIn('--key-focused-color:#000000!important', css, 'dark text on a light hover colour')
        self.assertIn('--key-touched-background-color:#0000ff!important', css)
        self.assertIn('--key-touched-color:#ffffff!important', css)
        # The key pointed at is filled in the Hover colour, over the fill Steam's keyboard skins give
        # it (red in some, whatever the theme), and the skins' ::before layers are cleared.
        self.assertIn(':focus{background:#00ff00!important;color:#000000!important;'
                      'box-shadow:inset 0 0 0 2px #00ff00!important', css)
        self.assertIn('._root ._key._focused::before,', css)
        self.assertIn(':focus::before,', css)
        self.assertRegex(css, r':active::before\{background:none!important\}')
        self.assertIn(':active{background:#0000ff!important;color:#ffffff!important;box-shadow:inset 0 0 0 2px #0000ff', css)
        self.assertIn('::after{border-radius:6px!important;background-color:rgba(0, 0, 255, 0.350)', css,
                      'the press flash in the pressed colour')
        # A config without them (an older service's) still applies, in the highlight.
        old = {**config, 'colors': {k: v for k, v in config['colors'].items() if k not in ('hover', 'pressed')}}
        result = self.run_script([old])[0]
        self.assertTrue(result['result']['applied'])
        self.assertIn(f"--key-focused-background-color:{config['colors']['highlight']}!important", result['css'])


if __name__ == '__main__':
    unittest.main()
