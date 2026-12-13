import hashlib
import importlib.util
import io
from pathlib import Path
import unittest
import zipfile

spec = importlib.util.spec_from_file_location('installer_bridge', Path(__file__).resolve().parents[1] / 'bridge/bridge.py')
bridge = importlib.util.module_from_spec(spec); spec.loader.exec_module(bridge)
from release_installer import APP_FILES, ReleaseInstaller, unpack_asset
from release_updates import UpdateError, DOWNLOADS

TARGET = '0.3.0-dev.1'


def archive(*, missing=None, extra=None, invalid_xex=False):
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for path in APP_FILES:
            if path != missing:
                data = b'XEX2test' if path.endswith('.xex') and not invalid_xex else b'data'
                z.writestr('Transfer360-v'+TARGET+'/USB/Transfer360/'+path, data)
        if extra: z.writestr(extra, b'bad')
    return out.getvalue()


class Response:
    def __init__(self, data): self.data = data
    def __enter__(self): return self
    def __exit__(self, *_): pass
    def read(self, size): return self.data[:size]


class Tests(unittest.TestCase):
    def installer(self, data):
        name = 'Transfer360-v'+TARGET+'.zip'
        release = dict(tag_name='v'+TARGET, prerelease=True, draft=False, assets=[dict(
            name=name, state='uploaded', size=len(data), digest='sha256:'+hashlib.sha256(data).hexdigest(),
            browser_download_url=DOWNLOADS+'v'+TARGET+'/'+name)])
        checker = bridge.ReleaseChecker(); checker.catalog = lambda: [release]
        installer = ReleaseInstaller(checker)
        class Opener:
            requests = []
            def open(self, request, timeout):
                self.requests.append(request)
                return Response(data)
        installer.opener = Opener()
        return installer, release

    def test_verified_download_exposes_only_fixed_files_and_caches(self):
        data = archive(); installer, _ = self.installer(data)
        manifest = installer.prepare(bridge.VERSION, TARGET)
        self.assertIn('TRANSFER360_UPDATE_V1\t'+TARGET, manifest)
        self.assertEqual(set(installer.files), set(APP_FILES))
        self.assertEqual(installer.file(TARGET, 'default.xex'), b'XEX2test')
        self.assertEqual(installer.prepare(bridge.VERSION, TARGET), manifest)
        self.assertEqual(len(installer.opener.requests), 1)
        request = installer.opener.requests[0]
        self.assertEqual(list(request.header_items()), [('User-agent', 'Transfer360-installer/'+bridge.VERSION)])
        with self.assertRaises(FileNotFoundError): installer.file(TARGET, '../settings.json')

    def test_corrupt_download_never_exposes_app_files(self):
        installer, release = self.installer(archive())
        release['assets'][0]['digest'] = 'sha256:'+'0'*64
        with self.assertRaises(UpdateError): installer.prepare(bridge.VERSION, TARGET)
        self.assertFalse(installer.files)
        release['assets'][0]['size'] += 1
        with self.assertRaises(UpdateError): installer.prepare(bridge.VERSION, TARGET)

    def test_rejects_unsupported_version_and_release_without_installer(self):
        installer, _ = self.installer(archive())
        with self.assertRaises(UpdateError): installer.prepare(bridge.VERSION, '0.3.1-dev.1')
        for data in [archive(missing='updater.xex'), archive(invalid_xex=True),
                     archive(extra='../escape'), archive(extra='Transfer360-v'+TARGET+'/USB/Transfer360/transfer360.cfg')]:
            with self.assertRaises(UpdateError): unpack_asset(data, TARGET)


if __name__ == '__main__': unittest.main()
