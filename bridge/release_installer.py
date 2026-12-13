"""Download an official repository asset, verify it, and expose only app files."""
import hashlib
import io
from pathlib import PurePosixPath
import stat
import threading
import urllib.error
import urllib.request
import zipfile

from release_updates import DOWNLOADS, VERSION, UpdateError, newest_release, version_key

# Keep the executable last so a failed install can still start the old app.
APP_FILES = ('assets/FONT-LICENSE.txt', 'assets/font.png', 'assets/icon.svg',
             'assets/white.png', 'updater.xex', 'default.xex')
MAX_ZIP = 32 * 1024 * 1024
MAX_FILE = 16 * 1024 * 1024


class AssetRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        from urllib.parse import urlsplit
        url = urlsplit(newurl)
        if url.scheme != 'https' or url.hostname not in ('github.com', 'release-assets.githubusercontent.com',
                                                        'objects.githubusercontent.com') or url.username or url.password:
            raise UpdateError('Untrusted GitHub download redirect')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def unpack_asset(payload, version):
    prefix = 'Transfer360-v' + version + '/USB/Transfer360/'
    try:
        with zipfile.ZipFile(io.BytesIO(payload)) as archive:
            if len(archive.infolist()) > 128:
                raise UpdateError('Update archive has too many entries')
            selected = {}
            total = 0
            for item in archive.infolist():
                path = PurePosixPath(item.filename)
                if path.is_absolute() or '..' in path.parts or '\\' in item.filename or stat.S_ISLNK(item.external_attr >> 16):
                    raise UpdateError('Unsafe update archive path')
                if item.is_dir() or not item.filename.startswith(prefix):
                    continue
                relative = item.filename[len(prefix):]
                if relative not in APP_FILES or relative in selected:
                    raise UpdateError('Unexpected or duplicate Xbox app file')
                if not 0 < item.file_size <= MAX_FILE or item.flag_bits & 1:
                    raise UpdateError('Invalid Xbox app file size')
                total += item.file_size
                if total > MAX_ZIP:
                    raise UpdateError('Expanded update is too large')
                selected[relative] = archive.read(item)
    except (zipfile.BadZipFile, RuntimeError, OSError, ValueError, NotImplementedError) as exc:
        raise UpdateError('Could not read the GitHub update archive') from exc
    if set(selected) != set(APP_FILES):
        raise UpdateError('This release does not support installation on Xbox')
    if any(not selected[name].startswith(b'XEX2') for name in ('updater.xex', 'default.xex')):
        raise UpdateError('The release contains an invalid Xbox executable')
    return selected


class ReleaseInstaller:
    def __init__(self, checker):
        self.checker = checker
        self.lock = threading.Lock()
        self.version = None
        self.files = {}
        self.manifest = ''
        self.opener = urllib.request.build_opener(AssetRedirect())

    def prepare(self, installed, target, channel=None, previous=False):
        version_key(installed)
        version_key(target)
        with self.lock:
            releases = self.checker.catalog()
            if channel is None:
                if newest_release(releases, installed) != target:
                    raise UpdateError('The available release changed. Check for updates again.')
            else:
                from xbbm import channel_releases, candidate
                entries = channel_releases(releases, channel)
                choice = candidate(entries, installed, channel)
                if not any(entry[1] == target for entry in entries) or not previous and (choice is None or choice[1] != target):
                    raise UpdateError('Select a compatible release from this channel first.')
            if self.version == target:
                return self.manifest
            name = 'Transfer360-v' + target + '.zip'
            url = DOWNLOADS + 'v' + target + '/' + name
            assets = [a for r in releases if r.get('tag_name') == 'v' + target
                      for a in r.get('assets', []) if isinstance(a, dict) and a.get('name') == name]
            if len(assets) != 1:
                raise UpdateError('Ambiguous GitHub release asset')
            asset = assets[0]
            if not 0 < asset['size'] <= MAX_ZIP:
                raise UpdateError('Update download is too large')
            request = urllib.request.Request(url, headers={'User-Agent': 'Transfer360-installer/' + VERSION})
            try:
                with self.opener.open(request, timeout=30) as response:
                    payload = response.read(asset['size'] + 1)
            except (urllib.error.URLError, TimeoutError, OSError):
                raise UpdateError('Could not download the update from GitHub') from None
            if len(payload) != asset['size'] or 'sha256:' + hashlib.sha256(payload).hexdigest() != asset['digest'].lower():
                raise UpdateError('GitHub update checksum did not match. Nothing was installed.')
            files = unpack_asset(payload, target)
            manifest = 'TRANSFER360_UPDATE_V1\t' + target + '\n'
            manifest += ''.join(path + '\t' + str(len(files[path])) + '\t' + hashlib.sha256(files[path]).hexdigest() + '\n'
                                for path in APP_FILES)
            self.version, self.files, self.manifest = target, files, manifest
            return manifest

    def file(self, version, path):
        with self.lock:
            if version != self.version or path not in self.files:
                raise FileNotFoundError('Prepare the GitHub update again')
            return self.files[path]
