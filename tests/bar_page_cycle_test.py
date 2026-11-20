"""Exercise the real persistent Command Bar page without a VR runtime."""
import json
import os
from pathlib import Path
import sys

os.environ['QT_QPA_PLATFORM'] = 'offscreen'
os.environ['QTWEBENGINE_CHROMIUM_FLAGS'] = '--no-sandbox --disable-gpu --disable-dev-shm-usage'
from PySide6.QtCore import QTimer, QUrl
from PySide6.QtWebEngineCore import QWebEnginePage
from PySide6.QtWebEngineWidgets import QWebEngineView
from PySide6.QtWidgets import QApplication

app = QApplication([])
sizes = []
passed = False


class Page(QWebEnginePage):
    def javaScriptConsoleMessage(self, level, message, line, source):
        if message.startswith('FW_BAR:'):
            value = json.loads(message[7:])
            if value.get('type') == 'size':
                sizes.append(value['height'])


view = QWebEngineView()
view.setPage(Page(view))
view.resize(640, 200)
view.show()


def first():
    state = {'html': '<div class="fw-strip"><button>Return Command Bar</button></div>',
             'css': '.fw-strip{height:56px;margin:0;padding:0}'}
    view.page().runJavaScript('fwBar.show(' + json.dumps(state) + ')')
    QTimer.singleShot(250, returned)


def returned():
    if not sizes or sizes[-1] <= 0:
        app.exit(1)
        return
    view.hide()
    QTimer.singleShot(100, detached)


def detached():
    view.show()
    # Same page, same markup, same width. A ResizeObserver need not fire.
    sizes.clear()
    view.page().runJavaScript('fwBar.refresh()')
    QTimer.singleShot(250, check)


def check():
    global passed
    passed = bool(sizes and sizes[-1] == 56)
    print('Reused Command Bar re-announced unchanged height:', sizes, flush=True)
    app.exit(0 if passed else 1)


view.loadFinished.connect(lambda ok: QTimer.singleShot(100, first) if ok else app.exit(1))
view.load(QUrl.fromLocalFile(str(Path(__file__).resolve().parents[1] / 'native/bar.html')))
QTimer.singleShot(8000, lambda: app.exit(2))
result = app.exec()
sys.exit(result if passed else result or 1)
