import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('release_updates', Path(__file__).resolve().parents[1] / 'bridge/release_updates.py')
updates = importlib.util.module_from_spec(spec)
spec.loader.exec_module(updates)


def release(version, *, prerelease=True, draft=False, asset=True, digest=True):
    name = 'Transfer360-v' + version + '.zip'
    return dict(tag_name='v' + version, draft=draft, prerelease=prerelease,
                assets=[dict(name=name, state='uploaded', size=1234,
                             digest='sha256:' + 'a' * 64 if digest else None,
                             browser_download_url=updates.DOWNLOADS + 'v' + version + '/' + name)] if asset else [])


class Response:
    def __init__(self, data):
        self.data = data
    def __enter__(self):
        return self
    def __exit__(self, *_):
        pass
    def read(self, limit):
        return self.data[:limit]


class Tests(unittest.TestCase):
    def test_selects_highest_valid_prerelease(self):
        entries = [release('0.2.1-dev.2'), release('0.2.2-dev.1', asset=False),
                   release('0.2.1-dev.4', draft=True), release('0.2.1-dev.3', digest=False),
                   release('0.3.0', prerelease=False), release('0.2.1-dev.1')]
        self.assertEqual(updates.newest_release(entries, '0.2.0-dev'), '0.2.1-dev.2')
        self.assertIsNone(updates.newest_release(entries, '0.2.1-dev.2'))
        self.assertEqual(updates.newest_release([release('0.3.0', prerelease=False)], '0.2.1'), '0.3.0')

    def test_rejects_malicious_or_incomplete_assets(self):
        wrong = release('0.2.1-dev.2')
        wrong['assets'][0]['browser_download_url'] = 'https://evil.example/update.zip'
        self.assertIsNone(updates.newest_release([wrong, release('0.2.1-dev.3', asset=False)], '0.2.1-dev.1'))
        for value in ['v0.2.1-dev.1', '0.2.1-..', '0.2.1-dev.01', '0.2.1-dev.1\tbad']:
            with self.assertRaises(ValueError):
                updates.version_key(value)

    def test_fetch_is_https_fixed_host_bounded_and_cached(self):
        checker = updates.ReleaseChecker()
        data = json.dumps([release('0.2.1-dev.2')]).encode()
        with patch.object(updates.urllib.request, 'urlopen', return_value=Response(data)) as fetch:
            self.assertEqual(checker.check('0.2.1-dev.1'), 'available\t0.2.1-dev.2\n')
            self.assertEqual(checker.check('0.2.1-dev.2'), 'current\t0.2.1-dev.2\n')
            self.assertEqual(fetch.call_count, 1)
            request = fetch.call_args.args[0]
            self.assertEqual(request.full_url, updates.RELEASES)
            self.assertEqual(request.get_method(), 'GET')
        with patch.object(updates.urllib.request, 'urlopen', return_value=Response(b'x' * (1024 * 1024 + 1))):
            with self.assertRaises(updates.UpdateError):
                updates.ReleaseChecker().check('0.2.1-dev.1')


if __name__ == '__main__':
    unittest.main()
