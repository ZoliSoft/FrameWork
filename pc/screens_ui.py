"""PC-owned monitor controls; async local socket reads, explicit CLI writes."""
import json
from pathlib import Path
import sys

from PySide6.QtCore import QProcess, QSignalBlocker, QTimer
from PySide6.QtNetwork import QLocalSocket
from PySide6.QtWidgets import (QCheckBox, QDoubleSpinBox, QFrame, QHBoxLayout,
                               QLabel, QPushButton, QScrollArea, QVBoxLayout, QWidget)
import screensctl


class ScreensControls(QScrollArea):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWidgetResizable(True)
        self.setFrameShape(QFrame.Shape.NoFrame)
        page = QWidget(); self.column = QVBoxLayout(page); self.column.setSpacing(16)
        self.setWidget(page)
        self.status_label = QLabel('Start SteamVR to display the selected PC monitors.')
        self.status_label.setWordWrap(True); self.column.addWidget(self.status_label)
        line = QHBoxLayout()
        for label, args in (('Show All', ['show']), ('Hide All', ['hide']),
                            ('Lock All', ['lock', 'on']), ('Unlock All', ['lock', 'off']),
                            ('Choose Monitors…', ['select']),('Add Virtual Monitor',['virtual_add'])):
            button = QPushButton(label)
            button.clicked.connect(lambda _checked=False, argv=args: self.command(argv))
            if args == ['select']:
                button.setToolTip('Choose the shared monitors when SteamVR next starts. The current capture stays connected.')
            line.addWidget(button)
        self.column.addLayout(line)
        self.notice = QLabel('Unlock a monitor to move it with a controller, then lock it when placed. Size controls keep its aspect ratio.')
        self.notice.setWordWrap(True); self.column.addWidget(self.notice)
        self.rows_box = QWidget(); self.rows = QVBoxLayout(self.rows_box); self.column.addWidget(self.rows_box)
        self.column.addStretch(1)
        self.cards = {}; self.live = {}; self.pending = []; self.process = None; self.query = None
        self.timer = QTimer(self); self.timer.setInterval(2000)
        self.timer.timeout.connect(lambda: self.refresh() if self.isVisible() else None)
        self.timer.start()

    def command(self, arguments):
        self.pending.append(list(arguments)); self._next()

    def _next(self):
        if self.process or not self.pending: return
        arguments = self.pending.pop(0)
        process = QProcess(self); self.process = process
        timeout = QTimer(process); timeout.setSingleShot(True); timeout.start(5000)
        timeout.timeout.connect(process.kill)
        process.finished.connect(lambda code, _status: self._done(process, code, arguments))
        process.errorOccurred.connect(lambda _error: self._failed(process, arguments))
        process.start(sys.executable, [str(Path(screensctl.__file__).resolve()), *arguments])

    def _failed(self, process, arguments):
        if self.process is not process: return
        self.notice.setText('Could not apply monitor control: ' + ' '.join(arguments))
        self.process = None; process.deleteLater(); self._next()

    def _done(self, process, code, arguments):
        if self.process is not process: return
        try:
            result = json.loads(bytes(process.readAllStandardOutput()))
            if code or result.get('ok') is not True:
                raise ValueError(result.get('error', 'Could not apply monitor control'))
            self.notice.setText('Confirm the new virtual display in the PC sharing dialog.' if arguments==['virtual_add'] else
                               'Monitor selection will be requested on the next normal SteamVR start.' if arguments == ['select']
                                else 'Saved. Placement stays fixed when games start; controller movement requires unlocking.')
        except (ValueError, TypeError) as exc:
            self.notice.setText(str(exc))
        self.process = None; process.deleteLater(); self.refresh(); self._next()

    def refresh(self):
        if self.query or self.process or self.pending: return
        self._render()
        stream = QLocalSocket(self); self.query = stream
        deadline = QTimer(stream); deadline.setSingleShot(True); deadline.start(2500)
        def finish():
            if self.query is not stream: return
            self.query = None; stream.abort(); stream.deleteLater()
        def unavailable(_error):
            if self.query is not stream: return
            self.live = {}; self._render(); finish()
        deadline.timeout.connect(lambda: unavailable(None))
        stream.errorOccurred.connect(unavailable)
        stream.connected.connect(lambda: stream.write(b'{"action":"status"}\n'))
        def ready():
            if not stream.canReadLine(): return
            try:
                receipt = json.loads(bytes(stream.readLine(65537)))
                self.live = receipt if isinstance(receipt, dict) else {}
                self._render()
            except (ValueError, TypeError): self.status_label.setText('Invalid monitor status received.')
            finish()
        stream.readyRead.connect(ready)
        stream.connectToServer(str(screensctl.socket_path()))

    def _render(self):
        try: config = screensctl.read_config()
        except (OSError, ValueError) as exc:
            self.status_label.setText(str(exc)); return
        current = {item['id']: item for item in self.live.get('screens', []) if isinstance(item, dict) and 'id' in item}
        self.status_label.setText(f"PC monitors: {len(current)} · {self.live.get('phase', 'Waiting for SteamVR')}" +
                                  (' · ' + self.live['error'] if self.live.get('error') else '') +
                                  (' · All displays hidden' if not config['visible'] else '') +
                                  (' · Selection change pending SteamVR restart' if self.live.get('selection_pending') else ''))
        saved_ids = {item['id'] for item in config['screens']}
        for identity, card in self.cards.items():
            if identity not in saved_ids: card[0].hide()
        for setting in config['screens']:
            identity = setting['id']; item = current.get(identity, {})
            if identity not in self.cards:
                box = QFrame(); box.setObjectName('card'); column = QVBoxLayout(box)
                title = QLabel(); column.addWidget(title)
                row = QHBoxLayout(); shown = QCheckBox('Show'); locked = QCheckBox('Placement Locked')
                size = QDoubleSpinBox(); size.setRange(0.3, 8); size.setSingleStep(0.1); size.setDecimals(2); size.setSuffix(' m wide')
                curve=QDoubleSpinBox();curve.setRange(0,35);curve.setSingleStep(5);curve.setDecimals(0);curve.setSuffix(' % curve')
                shrink = QPushButton('Smaller'); grow = QPushButton('Larger')
                for widget in (shown, locked, size, shrink, grow,curve): row.addWidget(widget)
                column.addLayout(row); self.rows.addWidget(box)
                shown.toggled.connect(lambda checked, target=identity: self.command(['show' if checked else 'hide', '--screen', target]))
                locked.toggled.connect(lambda checked, target=identity: self.command(['lock', 'on' if checked else 'off', '--screen', target]))
                size.editingFinished.connect(lambda target=identity, widget=size: self.command(['set','--screen',target,'--width',str(widget.value())]))
                shrink.clicked.connect(lambda _checked=False, target=identity: self.command(['scale','0.8','--screen',target]))
                grow.clicked.connect(lambda _checked=False, target=identity: self.command(['scale','1.25','--screen',target]))
                curve.editingFinished.connect(lambda target=identity,widget=curve:self.command(['set','--screen',target,'--curvature',str(widget.value()/100)]))
                self.cards[identity] = (box, title, shown, locked, size,curve)
            box, title, shown, locked, size,curve = self.cards[identity]
            title.setText(f"{identity} · " + (f"{item['kind'].capitalize()} · " if item.get('kind') else '') +
                          f"{item.get('phase', 'Not selected')} · " +
                          (f"{item.get('width', 0)} × {item.get('height', 0)}" if item else 'Saved placement') +
                          (f" · {item['error']}" if item.get('error') else ''))
            with QSignalBlocker(shown): shown.setChecked(setting['visible'])
            with QSignalBlocker(locked): locked.setChecked(not config['arrange'] or setting['locked'])
            if not size.hasFocus():
                with QSignalBlocker(size): size.setValue(setting['width'])
            if not curve.hasFocus():
                with QSignalBlocker(curve):curve.setValue(setting.get('curvature',0)*100)
            box.setVisible(True)

    def showEvent(self, event):
        super().showEvent(event); QTimer.singleShot(0, self.refresh)
