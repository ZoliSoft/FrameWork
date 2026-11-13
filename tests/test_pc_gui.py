"""Desktop theme and connection input checks without opening a GUI session."""
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

try:
    import PySide6.QtWebEngineWidgets  # noqa: F401
except ImportError:
    raise unittest.SkipTest('PySide6 WebEngine is not installed')

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'pc'))
from framework_gui import (HOST, ICON_TEMPLATE, FrameInstallDialog, MovableCard, OverviewBoard, Window, settle_grid, battery_fill_levels, parse_frame_status, frame_state_serial,
                           parse_frame_theme, read_settings, themed_svg, vr_link_state)  # noqa: E402


class PcGuiTests(unittest.TestCase):
    def _board(self, titles, saved=None, width=1104):
        os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
        from PySide6.QtWidgets import QApplication
        app = QApplication.instance() or QApplication([])
        cards = [MovableCard(title) for title in titles]
        board = OverviewBoard(cards, lambda: None, saved)
        board.resize(width, 400)
        board.show()
        app.processEvents()
        return board, cards

    def test_grid_settles_pushed_cards_and_fills_gaps(self):
        placed = settle_grid({'a': [0, 0, 6, 4], 'b': [6, 0, 6, 4], 'c': [0, 9, 12, 3]})
        self.assertEqual(placed['c'], [0, 4, 12, 3])
        moved = settle_grid({'a': [0, 0, 6, 4], 'b': [0, 1, 6, 4], 'c': [6, 0, 6, 4]}, 'b')
        self.assertEqual(moved['b'], [0, 0, 6, 4])
        self.assertEqual(moved['a'], [0, 4, 6, 4])
        self.assertEqual(moved['c'], [6, 0, 6, 4])

    def test_card_can_land_on_any_side_with_a_landing_box(self):
        from PySide6.QtCore import QPoint
        saved = {'source': [0, 0, 4, 5], 'target': [4, 5, 4, 5]}
        for side, cell, expected in (('left', (0, 5), [0, 5, 4, 5]), ('right', (8, 5), [8, 5, 4, 5]),
                                     ('above', (4, 0), [4, 0, 4, 5]), ('below', (4, 10), [4, 10, 4, 5])):
            with self.subTest(side=side):
                board, (source, target) = self._board(('Source', 'Target'), saved)
                # Hold the card away from the target first so the target rises to the top.
                unit = (board.width() + 16) / 12
                board.drag_preview(source, board.mapToGlobal(QPoint(round(cell[0] * unit), cell[1] * 56)), QPoint(0, 0))
                self.assertTrue(board.marker.isVisible())
                landing = board.pending[source]
                self.assertEqual((board.marker.x(), board.marker.y(), board.marker.width(), board.marker.height()),
                                 board._pixels(landing))
                board.commit(source)
                self.assertFalse(board.marker.isVisible())
                self.assertEqual((source.x(), source.y(), source.width(), source.height()), board._pixels(landing))
                self.assertFalse(source.geometry().intersects(target.geometry()))
                relation = {'left': source.geometry().right() < target.geometry().left(),
                            'right': source.geometry().left() > target.geometry().right(),
                            'above': source.geometry().bottom() < target.geometry().top(),
                            'below': source.geometry().top() > target.geometry().bottom()}[side]
                self.assertTrue(relation, (side, expected, board.rects[source], board.rects[target]))
                board.close()

    def test_card_resizes_to_the_full_board_width_and_layout_round_trips(self):
        board, (one, two) = self._board(('One', 'Two'))
        board.resize_preview(one, 5000, 300)
        board.commit(one)
        self.assertEqual(board.rects[one][2], 12)
        self.assertEqual(one.width(), board.width())
        self.assertFalse(one.geometry().intersects(two.geometry()))
        saved = board.grid()
        board.close()
        again, (first, second) = self._board(('One', 'Two'), saved)
        self.assertEqual(again.grid(), saved)
        again.close()

    def test_card_grip_sits_on_the_top_edge_and_content_stays_at_the_top(self):
        from PySide6.QtWidgets import QPushButton
        board, (card_item,) = self._board(('Clipboard',))
        self.assertLessEqual(card_item.handle.geometry().bottom(), 22)
        board.close()
        loose = MovableCard('Diagnostics')
        button = QPushButton('Pull diagnostic logs')
        loose.column.addWidget(button)
        board, _cards = self._board((), None)
        board.add_card(loose)
        board.resize_preview(loose, 600, 500)
        board.commit(loose)
        self.assertLess(button.mapTo(loose, button.rect().topLeft()).y(), 110)
        board.close()

    def test_pc_file_browser_can_move_from_transfer_to_content_parent(self):
        fake = SimpleNamespace(pc_browser_root='/tmp/FrameWork', pc_relative='Transfer',
                               _refresh_files=lambda _side: None)
        Window._file_up(fake, 'pc')
        self.assertEqual(fake.pc_relative, '')
        self.assertEqual(Window._file_directory(fake, 'pc'), Path('/tmp/FrameWork'))
        with tempfile.TemporaryDirectory() as root:
            refreshed = []
            fake = SimpleNamespace(pc_browser_root=root, pc_relative='Transfer',
                                   pc_folder_edit=SimpleNamespace(text=lambda: root),
                                   _refresh_pc_files=lambda: refreshed.append(True),
                                   save_pc_folder=lambda: self.fail('Browsing must not change the transfer default'))
            Window.go_pc_folder(fake)
            self.assertEqual(fake.pc_relative, '')
            self.assertEqual(refreshed, [True])

    def test_card_titles_actions_and_move_bar_share_one_row(self):
        os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
        from PySide6.QtCore import QPoint
        from PySide6.QtWidgets import QApplication, QPushButton
        app = QApplication.instance() or QApplication([])
        for title, action in (('Directories', None), ('Desktop capture', 'Restart')):
            with self.subTest(title=title):
                card = MovableCard(title)
                button = QPushButton(action) if action else None
                if button:
                    card.set_header_action(button)
                card.resize(500, 220)
                card.show()
                app.processEvents()
                heading = card.findChild(type(card.handle), 'cardHeading')
                self.assertLessEqual(abs(card.handle.geometry().center().x() - card.width() / 2), 1)
                self.assertLess(card.handle.geometry().bottom(), heading.geometry().top() + 4)
                if button:
                    button_y = button.mapTo(card, QPoint()).y() + button.height() / 2
                    self.assertLessEqual(abs(button_y - heading.geometry().center().y()), 5)
                card.set_collapsed(True)
                self.assertFalse(card.body.isVisible())
                self.assertEqual(card.chevron.accessibleName(), 'Expand ' + title)
                card.set_collapsed(False)
                self.assertTrue(card.body.isVisible())
                card.close()

    def test_first_frame_install_fetches_latest_github_release(self):
        os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
        from PySide6.QtWidgets import QApplication, QWidget
        app = QApplication.instance() or QApplication([])
        with tempfile.TemporaryDirectory() as root, patch('framework_gui.STATE_DIR', Path(root)):
            parent = QWidget()
            dialog = FrameInstallDialog(parent)
            calls = []
            dialog._run = lambda program, args, callback, **kwargs: calls.append((program, args, callback))
            dialog._prepare_bundle()
            self.assertEqual(calls[0][0:2], ('git', ['ls-remote', '--tags', '--refs',
                                                        'https://github.com/ZoliSoft/FrameWork.git']))
            dialog._last_process_output = b'abc\trefs/tags/v1.0.16\n'
            calls[0][2]()
            self.assertEqual(calls[1][1][0:6], ['clone', '--quiet', '--depth', '1', '--branch', 'v1.0.16'])
            (Path(root) / 'pairing.json').write_text('{"token":"test","port":47621}')
            installed = []
            dialog.window = SimpleNamespace(frame_host='steamos@frame', refresh_theme=lambda: None,
                                            refresh_status=lambda: None,
                                            _update_installed_target=lambda *args: installed.append(args))
            dialog._installed()
            self.assertEqual(installed, [('frame', 'v1.0.16')])
            self.assertEqual(calls[2][0], 'ssh')
            calls[2][2]()
            self.assertEqual(calls[3][0], 'scp')
            calls[3][2]()
            self.assertEqual(calls[4][0], 'ssh')
            calls[4][2]()
            self.assertIn('paired', dialog.state.text())
            dialog.reject()
        self.assertIsNotNone(app)

    def test_update_banner_names_only_outdated_installations(self):
        class Widget:
            def __init__(self):
                self.visible = False
                self.text = ''

            def setText(self, value):
                self.text = value

            def show(self):
                self.visible = True

            def hide(self):
                self.visible = False

            def setVisible(self, value):
                self.visible = value

        for frame, pc, label in ((None, '1.0.12', 'PC companion'),
                                 ('1.0.12', '1.0.13', 'Frame'),
                                 ('1.0.12', '1.0.12', 'Frame and PC companion')):
            with self.subTest(frame=frame, pc=pc):
                rows = {'frame': (Widget(), Widget()), 'pc': (Widget(), Widget())}
                fake = SimpleNamespace(latest_release='v1.0.13', frame_version=frame, pc_version=pc,
                                       latest_release_versions=None, dismissed_update={},
                                       update_rows=rows, update_banner=Widget(),
                                       frame_update_button=Widget(), pc_update_button=Widget(), message=Widget())
                Window._refresh_update_offer(fake)
                self.assertTrue(fake.update_banner.visible)
                self.assertEqual(fake.update_targets, {'frame', 'pc'} if label == 'Frame and PC companion'
                                 else {label.lower().split()[0]})
                for target in fake.update_targets:
                    self.assertTrue(rows[target][0].visible)
                    self.assertTrue(rows[target][1].text.startswith(('Frame' if target == 'frame' else 'PC Companion') + ' update'))
                fake.dismissed_update = {target: 'v1.0.13' for target in fake.update_targets}
                Window._refresh_update_offer(fake)
                self.assertFalse(fake.update_banner.visible)
        rows = {'frame': (Widget(), Widget()), 'pc': (Widget(), Widget())}
        fake = SimpleNamespace(latest_release='v1.0.20', frame_version='1.0.19', pc_version='1.0.19',
                               latest_release_versions={'frame': '1.0.19', 'pc': '1.0.20'},
                               dismissed_update={}, update_rows=rows, update_banner=Widget(),
                               frame_update_button=Widget(), pc_update_button=Widget(), message=Widget())
        Window._refresh_update_offer(fake)
        self.assertEqual(fake.update_targets, {'pc'})
        self.assertFalse(rows['frame'][0].visible)
        self.assertTrue(rows['pc'][0].visible)

    def test_pc_update_stages_files_then_prompts_for_restart(self):
        os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
        from PySide6.QtWidgets import QApplication, QWidget
        app = QApplication.instance() or QApplication([])
        with tempfile.TemporaryDirectory() as root:
            source = Path(root) / 'source/pc'
            source.mkdir(parents=True)
            (source / 'install-pc.sh').write_text('#!/bin/bash\n')
            dialog = FrameInstallDialog(QWidget(), 'v1.0.19', {'pc'})
            dialog.workdir = Path(root)
            calls = []
            dialog._run = lambda program, args, callback, **kwargs: calls.append((program, args, callback, kwargs))
            dialog.update_pc()
            self.assertEqual(calls[0][0], 'bash')
            self.assertEqual(calls[0][3]['env_vars'], {'FRAMEWORK_PC_DEFER_RESTART': '1'})
            calls[0][2]()
            self.assertEqual(dialog.progress.value(), 3)
            self.assertIn('Application Restart is required', dialog.state.text())
            self.assertTrue(dialog.restart_button.isVisible() if dialog.isVisible() else not dialog.restart_button.isHidden())
            with patch('framework_gui.subprocess.run', return_value=SimpleNamespace(returncode=0)) as scheduled, \
                    patch('framework_gui.QApplication') as application:
                dialog.restart_application()
            self.assertEqual(scheduled.call_args.args[0][0:4],
                             ['systemd-run', '--user', '--collect', '--on-active=2s'])
            application.instance.return_value.quit.assert_called_once()
            dialog.reject()
        self.assertIsNotNone(app)

    def test_four_battery_sections_keep_exact_fraction(self):
        self.assertEqual(battery_fill_levels(None), (0, 0, 0, 0))
        self.assertEqual(battery_fill_levels(13), (0.52, 0, 0, 0))
        self.assertEqual(battery_fill_levels(25), (1, 0, 0, 0))
        self.assertEqual(battery_fill_levels(99), (1, 1, 1, 0.96))

    def test_live_frame_status_validates_battery_and_theme(self):
        value = {'config': {'modules': {'customization': {'theme': 'hev', 'profiles': []}}},
                 'battery': {'percent': 86, 'state': 'On battery', 'charging': False, 'plugged': False}}
        config, name, colors, battery, version = parse_frame_status(json.dumps({'ok': True, 'value': value}).encode())
        self.assertEqual((name, battery['percent'], config['modules']['customization']['theme']), ('HEV', 86, 'hev'))
        self.assertIsNone(version)
        value['version'] = '1.0.13'
        self.assertEqual(parse_frame_status(json.dumps({'ok': True, 'value': value}).encode())[4], '1.0.13')
        self.assertEqual(colors['accent'], '#ffb454')
        for invalid in (-1, 101, '86', True):
            value['battery']['percent'] = invalid
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                parse_frame_status(json.dumps({'ok': True, 'value': value}).encode())
        value['battery']['percent'] = None
        self.assertIsNone(parse_frame_status(json.dumps({'ok': True, 'value': value}).encode())[3]['percent'])
        with self.assertRaises(ValueError):
            parse_frame_status(b'{"ok":false,"error":"Frame unavailable"}')

    def test_state_serial_from_desktop_status(self):
        self.assertEqual(frame_state_serial(b'{"ok":true,"value":{"state_serial":7}}'), 7)
        for raw in (b'{"ok":true,"value":{}}', b'{"ok":true,"value":{"state_serial":true}}', b'not json',
                    b'{"ok":true,"value":{"state_serial":"7"}}'):
            with self.subTest(raw=raw):
                self.assertIsNone(frame_state_serial(raw))

    def test_builtin_and_custom_frame_palettes(self):
        config = {'modules': {'customization': {'theme': 'hev', 'profiles': []}}}
        name, colors = parse_frame_theme(json.dumps(config).encode())
        self.assertEqual(name, 'HEV')
        self.assertEqual(colors['accent'], '#ffb454')
        config['modules']['customization'] = {'theme': 'user_123', 'profiles': [
            {'id': 'user_123', 'name': 'My palette', 'colors': {'accent': '#112233'}}]}
        name, colors = parse_frame_theme(json.dumps(config).encode())
        self.assertEqual(name, 'My palette')
        self.assertEqual(colors['accent'], '#112233')
        self.assertEqual(colors['text'], '#f4f8ff')

    def test_invalid_colors_and_hosts_are_rejected(self):
        config = {'modules': {'customization': {'theme': 'user_123', 'profiles': [
            {'id': 'user_123', 'name': 'Bad', 'colors': {'accent': 'red; background: white'}}]}}}
        with self.assertRaises(ValueError):
            parse_frame_theme(json.dumps(config).encode())
        self.assertIsNone(HOST.fullmatch('steamos@frame;reboot'))
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / 'gui.json'
            self.assertEqual(read_settings(path)['pc_folder'], str(Path.home() / 'Documents/FrameWork/Transfer'))
            self.assertEqual(read_settings(path)['pc_content_folders']['logs'],
                             str(Path.home() / 'Documents/FrameWork/Logs'))
            self.assertEqual(read_settings(path)['frame_content_root'], '~/Documents/FrameWork')
            path.write_text(json.dumps({'frame_host': 'steamos@frame;reboot'}))
            self.assertEqual(read_settings(path)['frame_host'], 'steamos@frame')
            path.write_text(json.dumps({'pc_folder': '/tmp/my-existing-transfer',
                                        'frame_content_root': '~/Videos/Boot_Videos'}))
            self.assertEqual(read_settings(path)['pc_folder'], str(Path.home() / 'Documents/FrameWork/Transfer'))
            self.assertEqual(read_settings(path)['frame_content_root'], '~/Videos/Boot_Videos')
            path.write_text(json.dumps({'dashboard_widgets': ['cooling', 'cooling', 'invalid'],
                                        'pc_content_folders': {'logs': '/tmp/my-logs'},
                                        'frame_content_folders': {'boot_videos': '~/Videos/Custom'}}))
            self.assertEqual(read_settings(path)['dashboard_widgets'], ['cooling'])
            self.assertEqual(read_settings(path)['pc_content_folders']['logs'], str(Path.home() / 'Documents/FrameWork/Logs'))
            self.assertEqual(read_settings(path)['frame_content_folders']['boot_videos'], '~/Documents/FrameWork/Boot_Videos')
            path.write_text(json.dumps({'dismissed_update': 'v1.0.14'}))
            self.assertEqual(read_settings(path)['dismissed_update'], {'frame': 'v1.0.14', 'pc': 'v1.0.14'})

    def test_vr_link_settings_change_only_while_the_frame_streams(self):
        vr = {'values': {'multilink': True, 'foveated_angle': 4}}
        values, editable, note = vr_link_state(vr, True)
        self.assertEqual(values, vr['values'])
        self.assertTrue(editable)
        for streaming in (False, None):
            values, editable, note = vr_link_state(vr, streaming)
            self.assertEqual(values, vr['values'], 'still shown as configured')
            self.assertFalse(editable)
        self.assertIn('Not streaming', vr_link_state(vr, False)[2])
        values, editable, note = vr_link_state({'values': None, 'reason': 'SteamVR is not running'}, True)
        self.assertEqual((values, editable, note), ({}, False, 'SteamVR is not running'))
        self.assertFalse(vr_link_state(None, True)[1])

    def test_icon_uses_active_frame_palette(self):
        template = ICON_TEMPLATE.read_text('utf-8')
        name, colors = parse_frame_theme(json.dumps({'modules': {'customization': {
            'theme': 'hev', 'profiles': []}}}).encode())
        self.assertEqual(name, 'HEV')
        svg = themed_svg(template, colors)
        self.assertIn('stop-color="#ff8c32"', svg)
        self.assertIn('stop-color="#ffb454"', svg)
        self.assertIn('fill="#252321"', svg)
        self.assertNotIn('#30b9ff', svg)
        with self.assertRaises(ValueError):
            themed_svg(template, {**colors, 'blue': 'red'})
