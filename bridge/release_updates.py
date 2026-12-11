"""Bounded, read-only release lookup for the paired Xbox client."""
import json
import re
import threading
import time
import urllib.error
import urllib.request

VERSION = '0.2.1-dev.1'
REPOSITORY = 'CoolBeanApps/Transfer360'
RELEASES = 'https://api.github.com/repos/' + REPOSITORY + '/releases?per_page=100'
DOWNLOADS = 'https://github.com/' + REPOSITORY + '/releases/download/'
VERSION_RE = re.compile(r'^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([0-9A-Za-z.-]+))?$')


class UpdateError(Exception):
    pass


def version_key(value):
    if not isinstance(value, str) or len(value) > 64:
        raise ValueError('Invalid app version')
    match = VERSION_RE.fullmatch(value)
    if not match:
        raise ValueError('Invalid app version')
    pre = match.group(4)
    identifiers = []
    if pre:
        for part in pre.split('.'):
            if not part or (part.isdigit() and len(part) > 1 and part[0] == '0'):
                raise ValueError('Invalid prerelease version')
            identifiers.append((0, int(part)) if part.isdigit() else (1, part))
    return tuple(int(match.group(i)) for i in (1, 2, 3)), (0, tuple(identifiers)) if pre else (1, ())


def newest_release(releases, installed):
    current_key = version_key(installed)
    channel = 'developer' if '-' in installed else 'official'
    best = None
    if not isinstance(releases, list) or len(releases) > 100:
        raise UpdateError('Invalid GitHub release list')
    for release in releases:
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
        if key <= current_key or (channel == 'developer' and '-' not in version) or (channel == 'official' and '-' in version):
            continue
        expected = 'Transfer360-v' + version + '.zip'
        assets = release.get('assets', [])
        if not isinstance(assets, list) or len(assets) > 100:
            continue
        valid = any(isinstance(a, dict) and a.get('name') == expected and a.get('state') == 'uploaded'
                    and isinstance(a.get('size'), int) and 0 < a['size'] <= 128 * 1024 * 1024
                    and a.get('browser_download_url') == DOWNLOADS + tag + '/' + expected
                    and isinstance(a.get('digest'), str) and re.fullmatch(r'sha256:[0-9a-fA-F]{64}', a['digest'])
                    for a in assets)
        if valid and (best is None or key > best[0]):
            best = key, version
    return best[1] if best else None


class ReleaseChecker:
    def __init__(self):
        self.lock = threading.Lock()
        self.cached = None
        self.until = 0

    def catalog(self):
        with self.lock:
            if self.cached is not None and time.monotonic() < self.until:
                return self.cached
            request = urllib.request.Request(RELEASES, headers={
                'Accept': 'application/vnd.github+json', 'User-Agent': 'Transfer360-update-check/' + VERSION})
            try:
                with urllib.request.urlopen(request, timeout=8) as response:
                    data = response.read(1024 * 1024 + 1)
                if len(data) > 1024 * 1024:
                    raise UpdateError('GitHub release list is too large')
                parsed = json.loads(data)
                if not isinstance(parsed, list) or len(parsed) > 100:
                    raise UpdateError('Invalid GitHub release list')
            except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
                raise UpdateError('Could not check GitHub releases') from exc
            self.cached = parsed
            self.until = time.monotonic() + 900
            return parsed

    def check(self, installed):
        try:
            version_key(installed)
        except ValueError as exc:
            raise UpdateError('Invalid installed version') from exc
        candidate = newest_release(self.catalog(), installed)
        return 'available\t' + candidate + '\n' if candidate else 'current\t' + installed + '\n'
