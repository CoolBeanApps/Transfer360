import copy
import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import patch
from urllib.parse import parse_qs, urlsplit

spec = importlib.util.spec_from_file_location('report_bridge', Path(__file__).resolve().parents[1] / 'bridge/bridge.py')
bridge = importlib.util.module_from_spec(spec); spec.loader.exec_module(bridge)
from bug_reports import Reporter, ReportError, COUNTERS, FORM, API, diagnostics, NoRedirect


def payload():
    return dict(version=bridge.VERSION, request_id='123456', counters={k: 0 for k in COUNTERS})


class Tests(unittest.TestCase):
    def test_rejects_any_private_or_unknown_fields(self):
        value = payload()
        for extra in ['key', 'password', 'server', 'filename', 'logs', 'token']:
            obj = copy.deepcopy(value); obj[extra] = 'PRIVATE'
            with self.assertRaises(ValueError): diagnostics(obj)
            obj = copy.deepcopy(value); obj['counters'][extra] = 'PRIVATE'
            with self.assertRaises(ValueError): diagnostics(obj)
        for bad in [-1, True, 'password', 2**63]:
            obj = copy.deepcopy(value); obj['counters']['failed'] = bad
            with self.assertRaises(ValueError): diagnostics(obj)

    def test_retry_uses_same_private_report_and_sends_txt_only(self):
        reporter = Reporter(); seen = []
        def remote(url, *, data=None, headers=None):
            seen.append((url, data, headers))
            if len(seen) == 1: raise ReportError('temporary failure')
            return {'reportId': url.split('/')[-2], 'txtSaved': True}
        reporter.request = remote
        with self.assertRaises(ReportError): reporter.start('PRIVATE_PAIRING_KEY', payload())
        wire = reporter.start('PRIVATE_PAIRING_KEY', payload())
        self.assertEqual(seen[0][0], seen[1][0])
        report_id, link, *rows = wire.splitlines()
        self.assertEqual(len(report_id), 32)
        self.assertEqual(parse_qs(urlsplit(link).query)['id'], [report_id])
        self.assertTrue(link.startswith(FORM))
        self.assertTrue(21 <= len(rows) <= 85)
        self.assertTrue(all(len(row) == len(rows) and set(row) <= {'0', '1'} for row in rows))
        text = seen[1][1].decode()
        self.assertNotIn('PRIVATE_PAIRING_KEY', text + link + json.dumps(seen[1][2]))
        self.assertIn('Application: Transfer360', text)
        self.assertIn('Version: ' + bridge.VERSION, text)
        self.assertEqual(seen[1][2]['Content-Type'], 'text/plain; charset=utf-8')
        self.assertEqual(reporter.start('PRIVATE_PAIRING_KEY', payload()), wire)
        self.assertEqual(len(seen), 2)

    def test_status_requires_same_paired_xbox_and_detects_completion(self):
        reporter = Reporter()
        def remote(url, **kwargs):
            ident = url.removeprefix(API).split('/')[0]
            return dict(reportId=ident, txtSaved=True, detailsSaved=not kwargs)
        reporter.request = remote
        report_id = reporter.start('device-one', payload()).splitlines()[0]
        self.assertEqual(reporter.status('device-one', report_id), 'complete')
        with self.assertRaises(PermissionError): reporter.status('device-two', report_id)
        reporter.sessions[next(iter(reporter.sessions))]['until'] = 0
        self.assertEqual(reporter.status('device-one', report_id), 'expired')

    def test_unconfirmed_upload_and_redirect_are_rejected(self):
        reporter = Reporter(); reporter.request = lambda *_a, **_k: dict(reportId='wrong', txtSaved=True)
        with self.assertRaises(ReportError): reporter.start('device', payload())
        with self.assertRaises(ReportError): NoRedirect().redirect_request(None, None, 302, '', {}, 'http://wrong.example')


if __name__ == '__main__': unittest.main()
