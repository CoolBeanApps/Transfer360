import copy
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen
import zipfile

spec=importlib.util.spec_from_file_location('xbbm_bridge',Path(__file__).resolve().parents[1]/'bridge/bridge.py')
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
from bug_reports import Reporter,ReportError,COUNTERS,API
from xbbm import channel_releases,candidate,release_wire,ReportAdapter
from release_updates import DOWNLOADS,UpdateError
from release_installer import APP_FILES,ReleaseInstaller


def release(version):
    name='Transfer360-v'+version+'.zip'
    out=io.BytesIO()
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
        for path in APP_FILES:
            z.writestr('Transfer360-v'+version+'/USB/Transfer360/'+path,b'XEX2fixture' if path.endswith('.xex') else b'fixture')
    data=out.getvalue()
    return dict(tag_name='v'+version,prerelease='-' in version,draft=False,body='## Fixes\nClearer text — easier controls.',assets=[dict(name=name,state='uploaded',size=len(data),digest='sha256:'+hashlib.sha256(data).hexdigest(),browser_download_url=DOWNLOADS+'v'+version+'/'+name)]),data


def payload():
    ident='0123456789abcdef'*2
    return dict(version=bridge.VERSION,request_id=ident,id=ident,date='2026-12-12',include_summary=True,events=[],counters={k:0 for k in COUNTERS})


class Tests(unittest.TestCase):
    def test_channels_stay_separate_and_switch_can_select_older_stable(self):
        catalog=[release(v)[0] for v in ['0.2.2-dev.1','0.2.3-dev.1','0.3.0-dev.1','0.2.4','0.1.0-dev.1']]
        developer=channel_releases(catalog,'developer');official=channel_releases(catalog,'official')
        self.assertEqual([e[1] for e in developer],['0.3.0-dev.1','0.2.3-dev.1','0.2.2-dev.1'])
        self.assertEqual([e[1] for e in official],['0.2.4'])
        self.assertEqual(candidate(developer,bridge.VERSION,'developer')[1],'0.3.0-dev.1')
        self.assertEqual(candidate(official,'0.3.0-dev.1','official')[1],'0.2.4')
        self.assertIsNone(candidate(official,'0.2.4','official'))

    def test_only_installable_versioned_assets_from_transfer360_are_listed(self):
        good,_=release('0.3.0-dev.1')
        for field,value in [('browser_download_url',good['assets'][0]['browser_download_url'].replace('Transfer360/','Jellyfin360/')),('digest','sha256:bad'),('size',33*1024*1024),('state','new')]:
            bad=copy.deepcopy(good);bad['assets'][0][field]=value
            self.assertFalse(channel_releases([bad],'developer'))
        with self.assertRaises(ValueError):channel_releases([good],'unknown')
        bad=copy.deepcopy(good);bad['assets']*=2;self.assertFalse(channel_releases([bad],'developer'))

    def test_wire_has_release_notes_and_compatible_previous_versions(self):
        catalog=[release(v)[0] for v in ['0.3.0-dev.1',bridge.VERSION,'0.2.2-dev.1','0.1.0-dev.1','1.0.0']]
        checker=bridge.ReleaseChecker();checker.catalog=lambda:catalog
        wire=release_wire(checker,bridge.VERSION,'developer')
        self.assertTrue(wire.startswith('XBBM1\tdeveloper\tavailable\t0.3.0-dev.1\nnotes\t'))
        self.assertIn('release\t0.2.2-dev.1\t',wire)
        self.assertNotIn('release\t'+bridge.VERSION,wire)
        self.assertNotIn('1.0.0',wire);self.assertNotIn('0.1.0',wire)
        self.assertIn('Clearer%20text%20-%20easier%20controls.',wire)

    def test_previous_release_requires_explicit_selection_and_same_channel(self):
        old,old_data=release('0.2.2-dev.1');new,_=release('0.3.0-dev.1')
        checker=bridge.ReleaseChecker();checker.catalog=lambda:[old,new]
        installer=ReleaseInstaller(checker)
        class Response:
            def __enter__(self):return self
            def __exit__(self,*_):pass
            def read(self,n):return old_data[:n]
        class Opener:
            def open(self,*_,**__):return Response()
        installer.opener=Opener()
        with self.assertRaises(UpdateError):installer.prepare(bridge.VERSION,'0.2.2-dev.1','developer',False)
        with self.assertRaises(UpdateError):installer.prepare(bridge.VERSION,'0.2.2-dev.1','official',True)
        self.assertTrue(installer.prepare(bridge.VERSION,'0.2.2-dev.1','developer',True).startswith('TRANSFER360_UPDATE_V1'))

    def adapter(self):
        reporter=Reporter();seen=[];saved=set();phone=set()
        def request(url,*,data=None,headers=None):
            ident=url.removeprefix(API).split('/')[0]
            seen.append((url,data,headers))
            if data is not None:saved.add(ident)
            return dict(reportId=ident,txtSaved=ident in saved,detailsSaved=ident in phone)
        reporter.request=request
        return ReportAdapter(reporter),seen,saved,phone

    def test_report_can_receive_phone_first_then_explicit_selected_txt(self):
        adapter,seen,saved,phone=self.adapter();obj=payload();phone.add(obj['id'])
        self.assertEqual(adapter.status(obj['id']),obj['id']+'\tok\t1\t0\n')
        self.assertFalse(any(data for _,data,_ in seen))
        obj['include_summary']=False;obj['events']=['app_started','transfer_failed']
        self.assertEqual(adapter.upload('PRIVATE_KEY',obj),obj['id']+'\tok\t1\t1\n')
        uploads=[(url,data,headers) for url,data,headers in seen if data]
        self.assertEqual(len(uploads),1);url,data,headers=uploads[0]
        self.assertEqual(url,API+obj['id']+'/upload.txt')
        self.assertIn(b'transfer_failed',data);self.assertNotIn(b'uptime_seconds:',data)
        self.assertNotIn('PRIVATE_KEY',data.decode()+json.dumps(headers))
        self.assertEqual(headers['Content-Type'],'text/plain; charset=utf-8')
        self.assertFalse(any('auth' in name.lower() or 'cookie' in name.lower() for name in headers))

    def test_report_can_receive_xbox_first_and_freezes_retry_data(self):
        adapter,seen,saved,phone=self.adapter();obj=payload()
        self.assertEqual(adapter.upload('device',obj),obj['id']+'\tok\t0\t1\n')
        adapter.upload('device',obj);self.assertEqual(sum(data is not None for _,data,_ in seen),1)
        changed=copy.deepcopy(obj);changed['counters']['uptime_seconds']=1
        with self.assertRaises(ReportError):adapter.upload('device',changed)
        phone.add(obj['id']);self.assertEqual(adapter.status(obj['id']),obj['id']+'\tok\t1\t1\n')
        original=next(data for _,data,_ in seen if data);self.assertIn(b'uptime_seconds: 0',original)

    def test_private_fields_raw_log_events_and_bad_receipts_are_rejected(self):
        adapter,_,_,_=self.adapter()
        for mutate in [lambda o:o.update(key='PRIVATE'),lambda o:o.update(events=['raw file path']),lambda o:o.update(include_summary='yes'),lambda o:o.update(date='2026-99-99'),lambda o:o.update(request_id='a')]:
            obj=payload();mutate(obj)
            with self.assertRaises(ValueError):adapter.upload('device',obj)
        adapter.reporter.request=lambda *_a,**_k:dict(reportId=payload()['id'],txtSaved='yes',detailsSaved=False)
        with self.assertRaises(ReportError):adapter.status(payload()['id'])
        def expired(*_a,**_k):raise ReportError('expired')
        adapter.reporter.request=expired
        self.assertEqual(adapter.status(payload()['id']),payload()['id']+'\texpired\t0\t0\n')

    def test_xbbm_http_routes_require_pairing_and_work_with_the_real_handler(self):
        with tempfile.TemporaryDirectory() as tmp:
            base=Path(tmp);share=base/'share';share.mkdir();store=bridge.Store(base/'data',share);token=store.pair(store.code)
            server=bridge.Server(('127.0.0.1',0),store);server.release_checker.catalog=lambda:[release('0.3.0-dev.1')[0]]
            adapter,_,_,_=self.adapter();server.xbbm_reports=adapter
            thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
            def get(path,data=None,auth=True):
                headers={'X-Transfer360-Key':token} if auth else {}
                if data is not None:headers['Content-Type']='application/json'
                request=Request('http://127.0.0.1:'+str(server.server_port)+path,data=json.dumps(data).encode() if data is not None else None,headers=headers)
                with urlopen(request,timeout=3) as response:return response.read().decode()
            try:
                for path,data in [('/api/xbbm/releases?version='+bridge.VERSION+'&channel=developer',None),('/api/xbbm/report/status?id='+payload()['id'],None),('/api/xbbm/report/upload',payload())]:
                    with self.assertRaises(HTTPError) as error:get(path,data,False)
                    self.assertEqual(error.exception.code,401)
                self.assertIn('available\t0.3.0-dev.1',get('/api/xbbm/releases?version='+bridge.VERSION+'&channel=developer'))
                self.assertTrue(get('/api/xbbm/report/upload',payload()).endswith('\tok\t0\t1\n'))
                self.assertTrue(get('/api/xbbm/report/status?id='+payload()['id']).endswith('\tok\t0\t1\n'))
            finally:server.shutdown();server.server_close();thread.join()

if __name__=='__main__':unittest.main()
