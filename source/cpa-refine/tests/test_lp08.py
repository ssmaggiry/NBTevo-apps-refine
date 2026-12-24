"""LP-08: deterministic G-series Output tests against upstream fake SOME/IP KOMBI.
Raw iAP2 receiver provenance is separately tested by test_lp08_receiver.py.
Set LP_BASELINE=1 with baseline headers to compare the initial delay.
"""
import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import os, subprocess, tempfile, unittest
from pathlib import Path
from test_kombi import FakeKombi
ROOT=Path(__file__).resolve().parents[1]
BASE=os.environ.get('LP_BASELINE')=='1'
HARNESS=r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "kombi.h"
extern "C" unsigned rg_g30_value(unsigned i) { static const unsigned p[]={7,4,120,120,600,250,5000,0,12000,2000,256,1,0,2}; return p[i]; }
extern "C" int rg_g30_profile_valid(){return 1;}
int main(int argc,char**argv){
  kombi::gSeries()=true; kombi::lanesWithin()=0;
  static kombi::Output o; o.init(); unsigned char ip[]={127,0,0,1}; o.c.init(ip,atoi(argv[1]),2000);
  unsigned now,n,idx,epoch,gen,lid,metres,have;
  while(scanf("%u %u %u %u %u %u %u %u",&now,&n,&idx,&epoch,&gen,&lid,&metres,&have)==8){
    kombi::Man m={}; m.index=idx;m.laneEpoch=epoch;m.dir=7;m.unit=3;m.metres=metres;m.hasStep=true;
    strcpy(m.road,"Main");snprintf(m.dist,sizeof m.dist,"%u",metres);
    m.lanes.n=n; for(unsigned i=0;i<n;i++){m.lanes.kind[i]=2;m.lanes.arrow[i]=1;}
#ifndef LP_BASELINE
    m.lpGeneration=gen;m.lpLaneId=lid;
#endif
    o.tick(have,m,now);printf("%u %u %u\n",o.lastLanes.n,o.shown,o.failed);fflush(stdout);
  }
}
'''
class LPOutput(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
    cls.temp=tempfile.TemporaryDirectory(); d=Path(cls.temp.name); (d/'h.cpp').write_text(HARNESS); cls.exe=d/'h'
    subprocess.run(['clang++','-std=c++11','-DKOMBI_HOST','-DG30_CC',*(['-DLP_BASELINE'] if BASE else []),'-I',str(ROOT/('orig_src' if BASE else 'src')),str(d/'h.cpp'),'-o',str(cls.exe)],check=True)
 @classmethod
 def tearDownClass(cls): cls.temp.cleanup()
 def setUp(self):
    self.k=FakeKombi(); self.p=subprocess.Popen([str(self.exe),str(self.k.port)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 def tearDown(self):
    self.p.kill(); self.p.wait(); self.p.stdin.close(); self.p.stdout.close();self.k.close()
 def tick(self,t,n=0,idx=1,epoch=1,gen=1,lid=3,metres=300,have=1):
    self.p.stdin.write(f'{1000+t} {n} {idx} {epoch} {gen} {lid} {metres} {have}\n'); self.p.stdin.flush(); line=self.p.stdout.readline();self.assertTrue(line)
    row,shown,failed=map(int,line.split());self.assertFalse(failed); reqs=self.k.take();self.assertTrue(all(r['svc']==0xB006 for r in reqs));return row,any(r['method']==0x10 and r['body'][4:9]==b'\x1b\x00\x00\x00\x1b' for r in reqs)
 def test_initial_valid(self):
    self.tick(0); t_first=None
    for t in range(120,5161,120):
        row,tx=self.tick(t,3)
        if tx and row==3: t_first=t;break
    self.assertEqual(t_first,5040 if BASE else 840);print('first Type27 at',t_first,'ms')
 def test_no_proof_no_fast(self):
    self.tick(0)
    for t in range(120,5040,120): self.assertEqual(self.tick(t,3,gen=0)[0],0)
    self.assertEqual(self.tick(5040,3,gen=0)[0],3)
 def test_id_change_restarts_fast_proof(self):
    self.tick(0)
    for t in range(120,1200,120):
        self.assertEqual(self.tick(t,3,lid=3 if t<480 else 4)[0],0)
    self.assertEqual(self.tick(1200,3,lid=4)[0],0 if BASE else 3)
 def test_transient_wrong_row(self):
    self.tick(0)
    for t in range(120,600,120): self.assertEqual(self.tick(t,4)[0],0)
    for t in range(600,1320,120): self.assertEqual(self.tick(t,3,lid=4)[0],0)
    self.assertEqual(self.tick(1320,3,lid=4)[0],0 if BASE else 3)
 def test_existing_row_not_accelerated_and_missing_held(self):
    self.assertEqual(self.tick(0,3)[0],3)
    self.assertEqual(self.tick(120,0)[0],3)
    for t in range(240,5040,120): self.assertEqual(self.tick(t,4,lid=4)[0],3)
    self.assertEqual(self.tick(5040,4,lid=4)[0],4)
 def test_invalidation_not_first_row(self):
    self.tick(0,3,metres=100);self.assertEqual(self.tick(120,3,metres=351)[0],0)
    for t in range(240,1200,120): self.assertEqual(self.tick(t,4,lid=4,metres=351)[0],0)
 def test_new_epoch_normal_immediate(self):
    self.tick(0,3);self.assertEqual(self.tick(120,4,idx=1,epoch=2,lid=4)[0],4)
 def test_same_row_no_redraw(self):
    self.tick(0,3)
    for t in range(120,1080,120): self.assertEqual(self.tick(t,3,lid=4),(3,False))
if __name__=='__main__': unittest.main()
