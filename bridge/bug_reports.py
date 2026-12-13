"""Private TXT reports using the existing Cool Bean Apps receiver.

Only the fields listed in COUNTERS can leave the LAN. Never upload runtime logs,
configuration, source paths, addresses, pairing keys, or cloud credentials.
"""
from datetime import datetime, timezone
import hashlib
import json
import re
import secrets
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

from qrencoder import QRCode, QRErrorCorrectLevel
from release_updates import version_key

API = 'https://coolbeanapps.lol/api/bug-reports/'
FORM = 'https://coolbeanapps.lol/submit-bug-report-xbox-360/'
COUNTERS = ('uptime_seconds', 'paired', 'menu', 'queued', 'downloading',
            'paused', 'complete', 'failed', 'canceled', 'free_bytes', 'update_state')


class ReportError(Exception):
    pass


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *_args, **_kwargs):
        raise ReportError('Report service redirected. Try again later.')


def qr_wire(link):
    qr = QRCode(None, QRErrorCorrectLevel.M)
    qr.addData(link)
    qr.make()
    n = qr.getModuleCount()
    if not 21 <= n <= 85:
        raise ReportError('QR link is too long')
    return ''.join(''.join('1' if qr.isDark(y, x) else '0' for x in range(n)) + '\n'
                   for y in range(n))


def diagnostics(obj):
    if not isinstance(obj, dict) or set(obj) != {'version', 'request_id', 'counters'}:
        raise ValueError('Unsupported diagnostic fields')
    version = obj['version']
    version_key(version)
    nonce = obj['request_id']
    if not isinstance(nonce, str) or not re.fullmatch(r'[0-9a-f]{1,40}', nonce):
        raise ValueError('Invalid report request ID')
    values = obj['counters']
    if not isinstance(values, dict) or set(values) != set(COUNTERS):
        raise ValueError('Unsupported diagnostic counters')
    for name, value in values.items():
        if type(value) is not int or not 0 <= value <= 2**63 - 1:
            raise ValueError('Invalid diagnostic counter')
    if values['paired'] > 1 or values['menu'] > 3 or values['update_state'] > 4:
        raise ValueError('Invalid diagnostic state')
    return version, nonce, dict(values)


def report_text(version, values, report_id, date):
    lines = ['TRANSFER360 BUG REPORT', 'Application: Transfer360',
             'Version: ' + version, 'Report ID: ' + report_id, 'Date: ' + date, '',
             'Anonymous diagnostic counters']
    lines.extend(name + ': ' + str(values[name]) for name in COUNTERS)
    lines.extend(['', 'No account information, file names, paths, server addresses,',
                  'pairing keys, passwords, or raw logs are included.', ''])
    return '\n'.join(lines).encode('utf-8')


class Reporter:
    def __init__(self):
        self.lock = threading.Lock()
        self.sessions = {}
        self.opener = urllib.request.build_opener(NoRedirect())

    def request(self, url, *, data=None, headers=None):
        # Explicit headers only. Xbox credentials/cookies never reach the website.
        request = urllib.request.Request(url, data=data, method='POST' if data is not None else 'GET',
                                         headers={'User-Agent': 'Transfer360-bug-report', **(headers or {})})
        try:
            with self.opener.open(request, timeout=8) as response:
                raw = response.read(8193)
            if len(raw) > 8192:
                raise ReportError('Report response is too large')
            value = json.loads(raw)
            if not isinstance(value, dict):
                raise ValueError('Invalid report response')
            return value
        except urllib.error.HTTPError as exc:
            if exc.code == 410:
                raise ReportError('expired') from None
            if exc.code == 429:
                raise ReportError('Report limit reached. Wait before trying again.') from None
            raise ReportError('Report service is unavailable. Try again later.') from None
        except (urllib.error.URLError, TimeoutError, OSError, ValueError):
            raise ReportError('Could not reach the report service. Try again later.') from None

    @staticmethod
    def owner(key):
        return hashlib.sha256(key.encode('ascii')).hexdigest()

    def start(self, key, obj):
        version, nonce, values = diagnostics(obj)
        owner = self.owner(key)
        ident = (owner, nonce)
        with self.lock:
            self.sessions = {k: v for k, v in self.sessions.items() if v['until'] > time.monotonic()}
            session = self.sessions.get(ident)
            if session is None:
                if len(self.sessions) >= 256 or sum(k[0] == owner for k in self.sessions) >= 10:
                    raise ReportError('Too many report links. Reuse your current report or try later.')
                date = datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
                report_id = secrets.token_hex(16)
                params = urllib.parse.urlencode(dict(id=report_id, application='Transfer360', version=version, date=date))
                session = dict(id=report_id, date=date, version=version, link=FORM + '?' + params,
                               text=report_text(version, values, report_id, date),
                               until=time.monotonic() + 86400, uploaded=False, lock=threading.Lock())
                self.sessions[ident] = session
        with session['lock']:
            if not session['uploaded']:
                result = self.request(API + session['id'] + '/upload.txt', data=session['text'], headers={
                    'Content-Type': 'text/plain; charset=utf-8',
                    'Content-Disposition': 'attachment; filename="Transfer360-report.txt"',
                    'X-Application': 'Transfer360', 'X-App-Version': version, 'X-Report-Date': session['date']})
                if result.get('reportId') != session['id'] or result.get('txtSaved') is not True:
                    raise ReportError('The website did not confirm the TXT report')
                session['uploaded'] = True
        return session['id'] + '\n' + session['link'] + '\n' + qr_wire(session['link'])

    def status(self, key, report_id):
        if not re.fullmatch(r'[0-9a-f]{32}', report_id):
            raise ValueError('Invalid report ID')
        owner = self.owner(key)
        with self.lock:
            session = next((v for (who, _), v in self.sessions.items()
                            if who == owner and v['id'] == report_id), None)
        if session is None:
            raise PermissionError('Create a report from this paired Xbox first')
        if session['until'] <= time.monotonic():
            return 'expired'
        try:
            result = self.request(API + report_id)
        except ReportError as exc:
            if str(exc) == 'expired':
                return 'expired'
            raise
        if result.get('reportId') != report_id:
            raise ReportError('The report response did not match')
        return 'complete' if result.get('txtSaved') is True and result.get('detailsSaved') is True else 'waiting'
