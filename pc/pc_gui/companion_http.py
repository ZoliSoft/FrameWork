"""One request to this PC's companion service, for the PC app's window and its tray alike."""
import json
from PySide6.QtCore import QUrl
from PySide6.QtNetwork import QNetworkReply, QNetworkRequest
from . import common
from .common import PORT

NOT_INSTALLED = 'The PC companion service is not installed on this PC'
NOT_RUNNING = 'The PC companion service is not running on this PC'


def companion_request(network, method, path, payload, done, timeout=None):
    """Asks the companion on `network` (a QNetworkAccessManager); `done(data, error)` follows, one of
    them None (at once when the pairing token is missing). True when it was sent. A GET gives up
    after 5 s, a change after 19 s: SteamVR may take a while to take a setting."""
    try:
        token = common.TOKEN_FILE.read_text('utf-8').strip()
        if len(token) < 20:
            raise ValueError('Invalid pairing token')
    except (OSError, ValueError):
        done(None, NOT_INSTALLED)
        return False
    request = QNetworkRequest(QUrl(f'http://127.0.0.1:{PORT}{path}'))
    request.setRawHeader(b'Authorization', ('Bearer ' + token).encode())
    request.setHeader(QNetworkRequest.KnownHeaders.ContentTypeHeader, 'application/json')
    request.setTransferTimeout(timeout or (5000 if method == 'GET' else 19000))
    reply = network.get(request) if method == 'GET' else network.post(request, json.dumps(payload).encode())

    def finished():
        try:
            data = json.loads(bytes(reply.readAll()))
        except ValueError:
            data = None
        reply.deleteLater()
        error = data.get('error') if isinstance(data, dict) else None
        if reply.error() == QNetworkReply.NetworkError.ConnectionRefusedError:
            error = NOT_RUNNING
        elif not error and (reply.error() != QNetworkReply.NetworkError.NoError or not isinstance(data, dict)):
            error = reply.errorString() or 'Invalid companion response'
        done(*((None, str(error)[:200]) if error else (data, None)))
    reply.finished.connect(finished)
    return True
