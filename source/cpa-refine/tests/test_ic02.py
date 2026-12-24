import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import time,unittest
from test_ic01 import IC01,man,upd,lanes_msg,lane
from test_cc_live import RgKombi
class IC02(IC01):
 def test_alias_60(self): self.case(old=0,new=3,d=60,after=51,ref=0)
 def test_alias_215(self): self.case(d=215,after=208)
 def test_alias_348(self): self.case(d=348,after=317,ref=12)
 def test_alias_463(self): self.case(d=463,after=438,ref=2)
 def prefetch(self,mode='ok'):
  (self.cfg/'kombi_g').write_text('1');(self.cfg/'debug_log').write_text('1');(self.cfg/'g30_cc_profile').write_text('G30CC1 7 4 120 120 600 250 5000 0 12000 2000 256 1 0 2\n');self.start()
  for j in range(3):self.msg(0x5202,man(9+j,j))
  self.msg(0x5204,lanes_msg(0,lane(0,2,[0],0)))
  self.msg(0x5201,upd(9,7,3575,0,src=True));time.sleep(.9)
  self.assertTrue(self.marker.exists(),self.logtext())
  self.msg(0x5201,upd(9,7,3575,0,'off'))
  self.msg(0x5204,lanes_msg(2,lane(0,0,[-45]),lane(1,0,[-45]),lane(2,2,[],45)))
  if mode=='stale':time.sleep(.15)
  self.msg(0x5201,upd(9,7,3575,2))
  for j in range(3):
   m=man(12+j,j,True)
   if j==0:m=m.replace(b'\x00\x00\x08\xd9',b'\x00\x00\x00\xf7')
   self.msg(0x5202,m)
  self.msg(0x5201,upd(12,7,3575,2,'dest' if mode=='dest' else ''))
  self.msg(0x5201,upd(12,246 if mode=='distance' else 247,3575,2))
  time.sleep(1);log=self.logtext();self.assertEqual('IC-02: pre-referenced fresh lane accepted' in log,mode=='ok',log[-5000:])
  if mode=='ok':self.assertNotIn('ambiguous transition timeout',log);self.assertIn('idx=12 metres=247 lanes=3',log)
  else:
   self.assertNotIn('IC-02: pre-referenced fresh lane accepted',log); self.assertNotIn('cleared, awaiting evidence',log); self.assertTrue(self.marker.exists())
 def test_prefetch_ok(self):self.prefetch()
 def test_prefetch_stale(self):self.prefetch('stale')
 def test_prefetch_dest(self):self.prefetch('dest')
 def test_prefetch_dist(self):self.prefetch('distance')
if __name__=='__main__':unittest.main(defaultTest='IC02',verbosity=2)
