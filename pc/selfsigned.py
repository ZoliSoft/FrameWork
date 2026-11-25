"""This PC's own certificate, without the openssl program (Windows has none).

One P-256 key and a certificate it signs itself, as `openssl req -x509` made them: the Frame pins the
certificate by its fingerprint. Made once, on this PC; everything else about TLS is Python's ssl.
"""
import base64
import hashlib
import secrets
import time

P = 2**256 - 2**224 + 2**192 + 2**96 - 1
N = 0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551
G = (0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
     0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5)
P256, EC_KEY = '1.2.840.10045.3.1.7', '1.2.840.10045.2.1'
ECDSA_SHA256, COMMON_NAME, BASIC_CONSTRAINTS = '1.2.840.10045.4.3.2', '2.5.4.3', '2.5.29.19'


def _add(a, b):
    if a is None:
        return b
    if b is None:
        return a
    if a[0] == b[0]:
        if (a[1] + b[1]) % P == 0:
            return None
        slope = (3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, P) % P
    else:
        slope = (b[1] - a[1]) * pow(b[0] - a[0], -1, P) % P
    x = (slope * slope - a[0] - b[0]) % P
    return x, (slope * (a[0] - x) - a[1]) % P


def _multiply(n, point):
    result = None
    while n:
        if n & 1:
            result = _add(result, point)
        point, n = _add(point, point), n >> 1
    return result


def _sign(key, data):
    digest = int.from_bytes(hashlib.sha256(data).digest(), 'big')
    while True:
        k = secrets.randbelow(N - 1) + 1
        r = _multiply(k, G)[0] % N
        s = pow(k, -1, N) * (digest + r * key) % N
        if r and s:
            return _sequence(_integer(r), _integer(s))


def _der(tag, *parts):
    body = b''.join(parts)
    if len(body) < 128:
        return bytes((tag, len(body))) + body
    size = len(body).to_bytes((len(body).bit_length() + 7) // 8, 'big')
    return bytes((tag, 128 | len(size))) + size + body


def _sequence(*parts):
    return _der(0x30, *parts)


def _integer(value):
    return _der(2, value.to_bytes(value.bit_length() // 8 + 1, 'big'))


def _oid(text):
    first, second, *rest = map(int, text.split('.'))
    out = [first * 40 + second]
    for number in rest:
        group = [number & 127]
        while number := number >> 7:
            group.append(number & 127 | 128)
        out += reversed(group)
    return _der(6, bytes(out))


def _time(at):
    return _der(0x17, time.strftime('%y%m%d%H%M%SZ', time.gmtime(at)).encode())


def _pem(label, der):
    text = base64.b64encode(der).decode()
    lines = [text[n:n + 64] for n in range(0, len(text), 64)]
    return '\n'.join([f'-----BEGIN {label}-----', *lines, f'-----END {label}-----', ''])


def generate(name='FrameWork PC', days=3650, now=None):
    """(certificate, key) as PEM text."""
    now = time.time() if now is None else now
    key = secrets.randbelow(N - 1) + 1
    x, y = _multiply(key, G)
    public = _der(3, b'\0\4' + x.to_bytes(32, 'big') + y.to_bytes(32, 'big'))
    subject = _sequence(_der(0x31, _sequence(_oid(COMMON_NAME), _der(0x0c, name.encode()))))
    algorithm = _sequence(_oid(ECDSA_SHA256))
    body = _sequence(
        _der(0xa0, _integer(2)), _integer(secrets.randbits(120) | 1), algorithm, subject,
        _sequence(_time(now - 86400), _time(now + days * 86400)), subject,
        _sequence(_sequence(_oid(EC_KEY), _oid(P256)), public),
        _der(0xa3, _sequence(_sequence(_oid(BASIC_CONSTRAINTS), _der(1, b'\xff'),
                                       _der(4, _sequence(_der(1, b'\xff')))))))
    certificate = _sequence(body, algorithm, _der(3, b'\0' + _sign(key, body)))
    private = _sequence(_integer(1), _der(4, key.to_bytes(32, 'big')), _der(0xa0, _oid(P256)), _der(0xa1, public))
    return _pem('CERTIFICATE', certificate), _pem('EC PRIVATE KEY', private)
