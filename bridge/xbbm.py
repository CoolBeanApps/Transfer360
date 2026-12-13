"""XBBM channel/history metadata and the Jellyfin-compatible TXT report adapter."""
from datetime import datetime
import re
import threading
import time
import unicodedata
from urllib.parse import quote
from bug_reports import API, COUNTERS, ReportError, diagnostics
from release_updates import DOWNLOADS, UpdateError, version_key

EVENTS = ('app_started', 'companion_found', 'paired', 'transfer_queued',
          'transfer_complete', 'transfer_failed', 'update_checked', 'update_staged')


def channel_releases(catalog, channel):
    if channel not in ('official', 'developer'):
        raise ValueError('Unknown release channel')
    if not isinstance(catalog, list) or len(catalog) > 100:
        raise UpdateError('Invalid GitHub release list')
    selected = []
    for release in catalog:
        if not isinstance(release, dict) or release.get('draft') or bool(release.get('prerelease')) != (channel == 'developer'):
            continue
        tag = release.get('tag_name', '')
        if not isinstance(tag, str) or not tag.startswith('v'):
            continue
        version = tag[1:]
        try:
            key = version_key(version)
        except ValueError:
            continue
        if ('-' in version) != (channel == 'developer') or key < version_key('0.2.2-dev.1'):
            continue
        name = 'Transfer360-v' + version + '.zip'
        assets = release.get('assets', [])
        if not isinstance(assets, list) or len(assets) > 100:
            continue
        matches = [a for a in assets if isinstance(a, dict) and a.get('name') == name]
        if len(matches) != 1:
            continue
        asset = matches[0]
        if (asset.get('state') != 'uploaded' or type(asset.get('size')) is not int or not 0 < asset['size'] <= 32*1024*1024
                or asset.get('browser_download_url') != DOWNLOADS + tag + '/' + name
                or not isinstance(asset.get('digest'), str) or not re.fullmatch(r'sha256:[0-9a-fA-F]{64}', asset['digest'])):
            continue
        selected.append((key, version, release))
    return sorted(selected, key=lambda entry: entry[0], reverse=True)


def candidate(entries, installed, channel):
    key = version_key(installed)
    switched = ('-' in installed) != (channel == 'developer')
    return next((entry for entry in entries if entry[0] > key or switched and entry[1] != installed), None)


def notes(release, limit=2000):
    text = release.get('body') or ''
    if not isinstance(text, str):
        return ''
    text = text.replace('\u2014', ' - ').replace('\u2013', '-').replace('\u2019', "'").replace('\u2026', '...')
    text = unicodedata.normalize('NFKD', text).encode('ascii', 'ignore').decode()
    return ' '.join(text.replace('**', '').replace('##', '').split())[:limit]


def release_wire(checker, installed, channel):
    entries = channel_releases(checker.catalog(), channel)
    choice = candidate(entries, installed, channel)
    version = choice[1] if choice else ''
    rows = ['XBBM1\t' + channel + '\t' + ('available' if choice else 'current') + '\t' + version,
            'notes\t' + quote(notes(choice[2] if choice else entries[0][2] if entries else {}), safe='')]
    for key, previous, release in entries:
        if previous != version and previous != installed and (key < version_key(installed) or ('-' in installed) != (channel == 'developer')):
            rows.append('release\t' + previous + '\t' + quote(notes(release, 700), safe=''))
            if len(rows) >= 14:
                break
    return '\n'.join(rows) + '\n'


class ReportAdapter:
    def __init__(self, reporter):
        self.reporter = reporter
        self.lock = threading.Lock()
        self.pending = {}

    def upload(self, key, obj):
        fields = {'version', 'request_id', 'counters', 'id', 'date', 'include_summary', 'events'}
        if not isinstance(obj, dict) or set(obj) != fields:
            raise ValueError('Unsupported XBBM report fields')
        version, nonce, counters = diagnostics({name: obj[name] for name in ('version', 'request_id', 'counters')})
        ident, date = obj['id'], obj['date']
        if not isinstance(ident, str) or not re.fullmatch(r'[0-9a-f]{32}', ident) or nonce != ident:
            raise ValueError('Invalid private report ID')
        if not isinstance(date, str) or not re.fullmatch(r'\d{4}-\d\d-\d\d', date):
            raise ValueError('Invalid report date')
        datetime.strptime(date, '%Y-%m-%d')
        include_summary, events = obj['include_summary'], obj['events']
        if type(include_summary) is not bool or not isinstance(events, list) or len(events) > len(EVENTS) or any(type(x) is not str or x not in EVENTS for x in events):
            raise ValueError('Only selected diagnostic counters and safe event names are accepted')
        lines = ['TRANSFER360 XBBM BUG REPORT', 'Application: Transfer360', 'Version: '+version, 'Report ID: '+ident, 'Date: '+date]
        if include_summary:
            lines += ['', 'App summary'] + [name+': '+str(counters[name]) for name in COUNTERS]
        if events:
            lines += ['', 'Selected safe log event names'] + list(dict.fromkeys(events))
        lines += ['', 'No credentials, addresses, filenames, paths, or raw log lines are included.', '']
        data = '\n'.join(lines).encode()
        owner = self.reporter.owner(key)
        with self.lock:
            self.pending = {k: v for k, v in self.pending.items() if v['until'] > time.monotonic()}
            item = self.pending.get((owner, ident))
            if item is None:
                if len(self.pending) >= 256:
                    raise ReportError('Too many pending reports. Try later.')
                item = dict(data=data, version=version, date=date, until=time.monotonic()+86400, lock=threading.Lock(), saved=False)
                self.pending[(owner, ident)] = item
        with item['lock']:
            if item['data'] != data:
                raise ReportError('This report keeps the original diagnostic selection. Start a new report to change it.')
            if not item['saved']:
                result = self.reporter.request(API+ident+'/upload.txt', data=item['data'], headers={
                    'Content-Type': 'text/plain; charset=utf-8', 'Content-Disposition': 'attachment; filename="transfer360-report.txt"',
                    'X-Application': 'Transfer360', 'X-App-Version': item['version'], 'X-Report-Date': item['date']})
                if result.get('reportId') != ident or result.get('txtSaved') is not True:
                    raise ReportError('The website did not confirm this diagnostic TXT')
                item['saved'] = True
        return self.status(ident)

    def status(self, ident):
        if not isinstance(ident, str) or not re.fullmatch(r'[0-9a-f]{32}', ident):
            raise ValueError('Invalid private report ID')
        try:
            result = self.reporter.request(API+ident)
        except ReportError as exc:
            if str(exc) == 'expired':
                return ident+'\texpired\t0\t0\n'
            raise
        if result.get('reportId') != ident or type(result.get('txtSaved')) is not bool or type(result.get('detailsSaved')) is not bool:
            raise ReportError('Invalid report receipt')
        return ident+'\tok\t'+str(int(result['detailsSaved']))+'\t'+str(int(result['txtSaved']))+'\n'
