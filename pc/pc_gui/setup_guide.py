"""The first-run walkthrough uses the existing Systems editors and their live preview."""
from pathlib import Path

from PySide6.QtWidgets import QFrame, QHBoxLayout, QLabel, QPushButton, QVBoxLayout

from .common import SETUP_STEPS, TAB_DASHBOARD, TAB_FRAME, write_backup

STEP_TEXT = {
    'panel': ('Panel', 'Choose the rail buttons you use most, then set the text size and docking in Fit.'),
    'bar': ('Command Bar', 'Pick the controls you want within reach. Use Fit to place the Bar.'),
    'bracer': ('Bracers', 'Enable the wrists you use, choose a primary wrist, and arrange its buttons.'),
    'visor': ('Visor', 'Choose what stays in view, then set its position and the interaction chord.'),
    'screens': ('Monitors', 'Enable Monitors to bring PC displays into VR. If you see PC Capture Service, '
                'select Start. Restart SteamVR if it is already running.'),
}


# Zoli's Dashboard, in columns and eight-pixel rows, with each card's collapsed state.
ZOLI_DASHBOARD = (
    ('connections', (0, 0, 4, 35), False),
    ('cooling', (4, 0, 4, 45), True),
    ('clipboard', (8, 0, 4, 45), True),
    ('diagnostics', (0, 35, 4, 46), False),
    ('customization', (4, 45, 4, 45), True),
    ('devices', (8, 45, 4, 45), True),
    ('controls', (0, 81, 4, 53), False),
    ('desktop_capture', (4, 90, 4, 45), True),
    ('compatibility', (8, 90, 4, 45), True),
    ('files', (4, 135, 8, 63), False),
)


class SetupGuide(QFrame):
    def __init__(self, window):
        super().__init__(objectName='card')
        self.window = window
        column = QVBoxLayout(self)
        column.setContentsMargins(14, 10, 14, 10)
        self.title = QLabel('Setup Guide', objectName='cardHeading')
        self.detail = QLabel(objectName='muted')
        self.detail.setWordWrap(True)
        column.addWidget(self.title)
        column.addWidget(self.detail)
        actions = QHBoxLayout()
        self.skip = QPushButton('Skip Setup')
        self.skip.clicked.connect(self.finish)
        self.connect = QPushButton('Connect Frame')
        self.connect.clicked.connect(window.show_connect)
        self.back = QPushButton('Back')
        self.back.clicked.connect(lambda: self.move(-1))
        self.defaults = QPushButton('Start with Zoli Defaults')
        self.defaults.clicked.connect(self.apply_defaults)
        self.forward = QPushButton('Customize My Setup', objectName='primary')
        self.forward.clicked.connect(lambda: self.move(1))
        actions.addWidget(self.skip)
        actions.addWidget(self.connect)
        actions.addStretch()
        for button in (self.back, self.defaults, self.forward):
            actions.addWidget(button)
        column.addLayout(actions)
        self.hide()

    def open(self):
        self.set_step('welcome')

    def resume(self):
        if self.window.setup_step:
            self.show_step()

    def set_step(self, step):
        self.window.setup_step = step
        try:
            self.window._save_settings()
        except OSError as exc:
            self.window.message.setText('Could not save Setup Guide progress. ' + str(exc)[:160])
        self.show_step()

    def show_step(self):
        step = self.window.setup_step
        self.setVisible(step is not None)
        if step is None:
            return
        welcome = step == 'welcome'
        self.back.setVisible(not welcome)
        self.defaults.setVisible(welcome)
        if welcome:
            self.title.setText('Setup Guide')
            self.detail.setText('Set up your interface step by step, or apply Zoli’s Frame and Dashboard layout '
                                'and adjust it as you go.')
            self.forward.setText('Customize My Setup')
            return
        index = SETUP_STEPS.index(step)
        title, detail = STEP_TEXT[step]
        self.title.setText(f'Setup Guide · {title} ({index + 1} of {len(SETUP_STEPS)})')
        self.detail.setText(detail)
        self.forward.setText('Finish' if index == len(SETUP_STEPS) - 1 else 'Next')
        self.window.frame_switch.setCurrentIndex(list(self.window.FRAME_VIEWS).index(step))
        self.window._select_tab(TAB_FRAME)

    def move(self, direction):
        step = self.window.setup_step
        index = -1 if step == 'welcome' else SETUP_STEPS.index(step)
        target = index + direction
        if target >= len(SETUP_STEPS):
            self.finish()
        else:
            self.set_step('welcome' if target < 0 else SETUP_STEPS[target])

    def finish(self):
        self.set_step(None)
        self.window._select_tab(TAB_DASHBOARD)

    def apply_defaults(self):
        self.setEnabled(False)
        self.detail.setText('Applying Zoli Defaults on the Frame…')
        self.window._frame_rpc('setup_preset', {'preset': 'zoli'}, self._frame_applied, self._preset_failed)

    def _preset_failed(self, exc):
        self.setEnabled(True)
        problem = str(exc)
        if problem == 'Unknown action':
            problem = 'Update FrameWork on the Frame before applying Zoli Defaults.'
        self.detail.setText(problem[:250])
        return True

    def _frame_applied(self, _state):
        self.window.refresh_frame()
        try:
            self.window._save_settings()
            write_backup(Path(self.window.pc_content_root) / 'Backups', None, '-before-zoli-defaults')
            self.window.apply_dashboard_layout(ZOLI_DASHBOARD)
        except OSError as exc:
            self.setEnabled(True)
            self.detail.setText('Zoli layout applied on the Frame. Could not save the PC layout or backup. ' + str(exc)[:160])
            return
        self.window.companion('POST', '/screens/control', {'action': 'set', 'settings': {'fps': 120}},
                              self._monitor_rate_applied)

    def _monitor_rate_applied(self, _result, error):
        if error:
            self._preset_finished(None, error)
        else:
            self.window.companion('POST', '/screens/service', {'enabled': True}, self._preset_finished)

    def _preset_finished(self, service, error):
        self.setEnabled(True)
        self.set_step(SETUP_STEPS[0])
        startup = (service or {}).get('autostart') or {}
        problem = error or startup.get('error')
        if problem:
            self.window.message.setText('Zoli layout applied on the Frame and Dashboard. Review Monitors setup on this PC. ' + problem)
        else:
            detail = startup.get('note') if startup.get('pending') else 'Review each section to make it yours.'
            self.window.message.setText('Zoli Defaults applied. ' + (detail or ''))
