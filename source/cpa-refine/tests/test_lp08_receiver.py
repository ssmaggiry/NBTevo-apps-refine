"""Feed synthetic raw iAP2 RG payloads to the actual C receiver + C++ worker.
Inspect rg_view evidence and, for a valid initial row, verify fake KOMBI receives Type 27 early.
No real car, no captured-packet replay claim.
"""
import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import os, struct, subprocess, tempfile, time, unittest
from pathlib import Path
import test_cc_live as live
from test_rghook_lanes import lanes_msg, lane
ROOT=Path(__file__).resolve().parents[1]
H=live.HARNESS.replace('if (!strncmp(line, "sleep ", 6))', '''if (!strncmp(line, "view", 4)) {
      struct rg_view v; rg_view_get(&v);
      printf("VIEW %u %u %u %u %u\\n",v.lp_generation,v.lane_index,v.nl,v.lane_epoch,v.index);
    } else if (!strncmp(line, "sleep ", 6))''')
class LPReceiver(live.RgKombi):
 @classmethod
 def setUpClass(cls):
    cls.tmp=tempfile.TemporaryDirectory(); d=Path(cls.tmp.name); (d/'h.c').write_text(H); inc=['-I',str(ROOT/'src')]
    subprocess.run(['clang','-w','-c','-DRGHOOK_KOMBI','-DG30_CC',*inc,'-o',str(d/'h.o'),str(d/'h.c')],check=True)
    subprocess.run(['clang++','-w','-std=c++11','-DKOMBI_HOST','-DG30_CC','-c',*inc,'-o',str(d/'k.o'),str(ROOT/'src/rgkombi.cpp')],check=True)
    cls.exe=d/'h'; subprocess.run(['clang++','-o',str(cls.exe),str(d/'h.o'),str(d/'k.o'),'-lpthread'],check=True)
 def setup_lp(self):
    (self.cfg/'kombi_g').write_text('1'); (self.cfg/'g30_cc_profile').write_text('G30CC1 7 4 120 120 600 250 5000 0 12000 2000 256 1 0 1\n'); self.start()
    self.msg(0x5201,live.update(idx=1)+live.tlv(4,b'Dest A\0')); self.msg(0x5202,live.maneuver(1,1,'Main'))
 def ref(self,i=3,show=1): self.msg(0x5201,live.tlv(16,struct.pack('>H',i))+live.tlv(18,bytes([show])))
 def detail(self,i=3): self.msg(0x5204,lanes_msg(i,lane(0,1,[0]),lane(1,2,[90]),lane(2,1,[0])))
 def view(self):
    self.p.stdin.write('view\n');self.p.stdin.flush(); vals=self.p.stdout.readline().strip().split(); self.assertEqual(vals[0],'VIEW');self.assertEqual(self.p.stdout.readline().strip(),'ok'); return tuple(map(int,vals[1:]))
 def test_lp_unreferenced_future_not_displayed(self):
    self.setup_lp();self.detail();self.assertEqual(self.view()[0],0);self.assertEqual(self.view()[2],0)
    self.ref();g,i,n,e,j=self.view();self.assertGreater(g,0);self.assertEqual((i,n,j),(3,3,1))
    self.detail(4);self.assertEqual(self.view()[1:3],(3,3))
 def test_lp_ref_before_detail(self):
    self.setup_lp(); self.ref();self.assertEqual(self.view()[0],0); self.detail();self.assertGreater(self.view()[0],0)
 def test_lp_destination_change_invalidates_fast_proof(self):
    self.setup_lp(); self.detail();self.ref();self.assertGreater(self.view()[0],0)
    self.msg(0x5201,live.tlv(4,b'Dest B\0'));self.ref();self.assertEqual(self.view()[0],0)
    self.detail();self.assertEqual(self.view()[0],0);self.msg(0x5202,live.maneuver(1,1,'Main'));self.msg(0x5201,live.update(idx=1));self.assertGreater(self.view()[0],0)
 def test_lp_route_state_gap_invalidates_fast_proof(self):
    self.setup_lp(); self.detail();self.ref();self.assertGreater(self.view()[0],0)
    self.msg(0x5201,live.update(state=0,idx=1));self.msg(0x5201,live.update(idx=1));self.ref();self.assertEqual(self.view()[0],0)
 def test_lp_show_off_disables_fast_proof(self):
    self.setup_lp();self.detail();self.ref();self.assertGreater(self.view()[0],0);self.ref(show=0);self.assertEqual(self.view()[0],0)
 def test_lp_new_maneuver_needs_own_reference(self):
    self.setup_lp();self.detail();self.ref();self.msg(0x5202,live.maneuver(2,1,'Next'));self.msg(0x5201,live.update(idx=2,metres=900,text='900 m'));self.assertEqual(self.view()[0],0)
    self.detail(4);self.ref(4);self.assertGreater(self.view()[0],0)
 def test_lp_type27_end_to_end(self):
    self.setup_lp(); self.assertTrue(self.wait_requests(1)); self.k.take(); self.detail(); self.ref(); start=time.monotonic(); found=False
    while time.monotonic()-start<3:
      if any(r['method']==0x10 and r['body'][4:9]==b'\x1b\0\0\0\x1b' for r in self.k.take()):found=True;break
      time.sleep(.05)
    self.assertTrue(found);self.assertIn('LP-08: first lane proof; graph interval exception',self.logtext()); print('raw TLV to fake Type27 elapsed',round((time.monotonic()-start)*1000),'ms')
if __name__=='__main__':
    suite=unittest.TestSuite(LPReceiver(n) for n in unittest.defaultTestLoader.getTestCaseNames(LPReceiver) if n.startswith('test_lp_'))
    result=unittest.TextTestRunner(verbosity=2).run(suite);raise SystemExit(not result.wasSuccessful())
