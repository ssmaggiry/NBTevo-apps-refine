"""FR-01 loopback tests: actual sender/receiver, exact rejection and bounded recovery."""
import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import time, unittest, struct
import test_ic01 # host monotonic clock adapter
import test_cc_live as host
from test_cc_live import RgKombi, maneuver, update
from test_kombi import FakeKombi

class RejectKombi(FakeKombi):
    def __init__(self, count=1, fail_cancel=False, code=0x26, bad_session=False):
        self.remaining=count; self.fail_cancel=fail_cancel; self.code=code; self.bad_session=bad_session
        self.errors=0; self.cancel_errors=0
        super().__init__()
    def client(self,c):
        try:
            while True:
                h=self.recvn(c,16); length=int.from_bytes(h[4:8],'big'); body=self.recvn(c,length-8)
                svc,method,client,session=struct.unpack('>HHHH',h[:4]+h[8:12]); code=0; typ=0x80
                with self.lock:
                    self.requests.append(dict(svc=svc,method=method,client=client,session=session,proto=h[12:16],body=body))
                    if method==0xE and len(body)>8 and body[8]==40 and body[5:8]==b'\0\0\3' and self.remaining:
                        self.remaining-=1; self.errors+=1; code=self.code; typ=0x81
                        if self.bad_session: session=(session+1)&65535
                    elif self.fail_cancel and self.errors and 400<=session<420:
                        self.cancel_errors+=1; code=0x26; typ=0x81
                c.sendall(h[:4]+struct.pack('>I',8)+h[8:10]+struct.pack('>H',session)+bytes([1,1,typ,code]))
        except (EOFError,OSError): pass
        finally: c.close()

class FR01(RgKombi):
    def setup_case(self, **kw):
        self.k.close(); self.k=RejectKombi(**kw); self.addCleanup(self.k.close)
        (self.cfg/'kombi_g').write_text('1'); (self.cfg/'debug_log').write_text('1')
        (self.cfg/'g30_cc_profile').write_text('G30CC1 7 4 120 120 600 250 5000 0 12000 2000 256 1 0 2\n')
        self.start(); self.msg(0x5202,maneuver(0,2,'Main Street')); self.msg(0x5201,update())
    def wait_log(self, phrase, seconds=4):
        t=time.monotonic()+seconds
        while time.monotonic()<t:
            if phrase in self.logtext(): return
            time.sleep(.025)
        self.fail(phrase+' not found: '+self.logtext()[-3000:])
    def fresh_after_cooldown(self):
        time.sleep(5.2); self.msg(0x5201,update(metres=431,text='431')); self.wait_log('one whole-graph recovery attempt')
    def test_fr01_recover(self):
        self.setup_case(); self.wait_log('full cancel OK'); self.assertFalse(self.marker.exists())
        reqs=self.k.take(); self.assertTrue(any(r['session']==400 for r in reqs)); self.assertEqual(self.k.errors,1)
        time.sleep(5.2); self.assertEqual(self.k.take(),[]) # old snapshot cannot restart
        self.msg(0x5201,update(metres=431,text='431')); self.wait_log('route start (the whole graph)'); self.assertTrue(self.marker.exists())
        self.assertEqual(self.k.errors,1); self.assertEqual(self.logtext().count('one whole-graph recovery attempt'),1)
    def test_fr01_repeated_rejection_stops(self):
        self.setup_case(count=2); self.wait_log('full cancel OK'); self.fresh_after_cooldown(); self.wait_log('retry budget exhausted')
        self.assertFalse(self.marker.exists()); self.assertEqual(self.k.errors,2); self.k.take()
        self.msg(0x5201,update(metres=400,text='400')); time.sleep(.4); self.assertEqual(self.k.take(),[])
    def test_fr01_failed_cancel_stops(self):
        self.setup_case(fail_cancel=True); self.wait_log('full cancel FAILED'); self.assertTrue(self.marker.exists()); self.assertEqual(self.k.cancel_errors,1)
        self.k.take(); self.msg(0x5201,update()); time.sleep(.4); self.assertEqual(self.k.take(),[])
    # v2.0 (merged into CPA_own): any other rejection goes CPA_own v1.9.09's way (kombi.h rejected(): cleared, the whole graph again
    # 10 s later, off after 3 in a row), not FR-01's; his port stopped the output at once there
    def test_fr01_other_error_unchanged(self):
        self.setup_case(code=1); self.wait_log('rejected the route graph (1 of 3)'); self.assertNotIn('FR-01:',self.logtext())
    def test_fr01_mismatched_session_unchanged(self):
        self.setup_case(bad_session=True); self.wait_log('rejected the route graph (1 of 3)'); self.assertNotIn('FR-01:',self.logtext())
    def test_fr01_bmw_yield(self):
        self.setup_case(); self.wait_log('full cancel OK'); self.bmw('RouteGuidanceStarted','NaviRouteVisibleInMap sourceHandle = 12')
        self.wait_log('recovery abandoned for BMW route'); self.k.take(); self.msg(0x5201,update()); time.sleep(.5); self.assertEqual(self.k.take(),[])
    def test_fr01_no_replay_arrived(self):
        self.setup_case(); self.wait_log('full cancel OK'); self.k.take(); self.msg(0x5201,update(state=2)); time.sleep(.5); self.assertEqual(self.k.take(),[])
if __name__=='__main__':
    suite=unittest.TestSuite(FR01(k) for k in sorted(vars(FR01)) if k.startswith('test_fr01_'))
    raise SystemExit(not unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful())
