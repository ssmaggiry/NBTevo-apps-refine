import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import os,struct,time,unittest
import test_cc_live as host
from test_cc_live import RgKombi,tlv
# Host clock: rghook uses QNX clock ID 2, Linux monotonic is 1.
host.HARNESS=host.HARNESS.replace("int main(void) {", "extern int clock_gettime(int, struct rg_ts *); static int host_clock(int id, struct rg_ts *t) { return clock_gettime(1,t); }\nint main(void) {").replace("r_close = close; r_unlink = unlink; inited = 1;", "r_close = close; r_unlink = unlink; r_clock = host_clock; inited = 1;")
from test_rghook_lanes import lane,lanes_msg
U=lambda x:struct.pack('>H',x)
D=lambda x:struct.pack('>I',x)
Z=lambda x:x.encode()+b'\0'
roads=['Test Road A','Test Road B','Test Road C']
def man(i,j,change=False):
 return b''.join(tlv(k,v) for k,v in [(0,U(0xf0e)),(1,U(i)),(2,Z([roads[0],'830m','232m'][j])),(3,bytes([1 if j==0 else 2])),(4,Z('other' if change else roads[j])),(5,D([2265,830,232][j])),(8,b'\0'),(9,b'\0')])
def upd(i,d,r,ref,alter='',src=False):
 f={0:U(0xf0e),1:bytes([5 if alter=='reroute' else 1]),2:b'\x02',4:Z('other' if alter=='dest' else 'Test destination'),7:D(r+int(alter=='rem')),10:D(d),11:Z('2.1' if d>=2000 else '1.4' if d>=1000 else str(d)),12:b'\0',13:U(i)+U(i+1)+U(i+2),16:U(ref),18:bytes([0 if alter=='off' else 1])}
 if src:f[19]=Z('TMAP')
 if alter=='omit':del f[16]
 return b''.join(tlv(k,v) for k,v in f.items())
class IC01(RgKombi):
 def case(self,old=6,new=9,d=2106,r=3302,ref=1,n=3,after=2087,alter='',expect=True,follow=False,blocked=False):
  (self.cfg/'kombi_g').write_text('1');(self.cfg/'debug_log').write_text('1');(self.cfg/'g30_cc_profile').write_text('G30CC1 7 4 120 120 600 250 5000 0 12000 2000 256 1 0 2\n');self.start()
  for j in range(3):self.msg(0x5202,man(old+j,j))
  rows=[lane(0,0,[-45]),lane(1,2,[],0),lane(2,2,[90],0)] if n==3 else [lane(0,0,[-180])]+[lane(j,0,[-90]) for j in range(1,5)]+[lane(5,2,[],0),lane(6,2,[90],0)]
  self.msg(0x5204,lanes_msg(ref,*rows));self.msg(0x5201,upd(old,d,r,ref,src=True));time.sleep(0.9)
  self.assertTrue(self.marker.exists(),self.logtext());self.k.take()
  if blocked:
   self.msg(0x5201,upd(old,d-300,r-300,ref));time.sleep(.5)
   self.msg(0x5201,upd(old,d,r,ref));time.sleep(.5)
   self.assertIn('moving away; old lanes invalidated',self.logtext())
  for j in range(3):self.msg(0x5202,man(new+j,j,alter=='third' and j==2))
  self.msg(0x5201,upd(new,d,r,ref,alter));
  if not alter:self.msg(0x5201,upd(new,after,r,ref))
  time.sleep(1.0);log=self.logtext();self.assertEqual('IC-01: equivalent maneuver list renumbered' in log,expect,log[-3000:])
  if expect:
   self.assertNotIn('ambiguous transition timeout',log);self.assertTrue(self.marker.exists());self.assertEqual(log.count('route start (the whole graph)'),1)
   if blocked:
    self.assertEqual(log.count('lane row installed/replaced'),1);self.assertEqual(log.count('lane row cleared'),1)
    self.assertNotIn('lanes=3',log.split('IC-01: equivalent maneuver list renumbered')[-1])
   else:self.assertIn('idx=%d metres=%d lanes=%d'%(old,after,n),log)
   if not blocked:self.assertNotIn('lane row cleared',log)
   if follow:
    # A genuinely new maneuver after alias must leave the old logical index.
    m=new+3
    for j in range(3):self.msg(0x5202,man(m+j,j,True))
    self.msg(0x5204,lanes_msg(ref+1,lane(0,2,[0],0),lane(1,2,[90],90)))
    self.msg(0x5201,upd(m,830,r-200,ref+1));self.msg(0x5201,upd(m,810,r-200,ref+1));time.sleep(1.1)
    self.assertIn('idx=%d metres=810 lanes=2'%m,self.logtext());self.assertNotIn('ambiguous transition timeout',self.logtext())
  elif alter not in ('off','reroute'):
   self.assertIn('sent as it came (not cleared)',log,log[-3000:]); self.assertNotIn('cleared, awaiting evidence',log); self.assertTrue(self.marker.exists())
 def test_ic_1(self):self.case(expect=not bool(os.getenv("IC01_BASELINE")))
 def test_ic_2(self):self.case(12,15,1429,2625,2,7,1417,expect=not bool(os.getenv("IC01_BASELINE")))
 def test_ic_3(self):self.case(alter='third',expect=False)
 def test_ic_4(self):self.case(alter='dest',expect=False)
 def test_ic_5(self):self.case(alter='omit',expect=False)
 def test_ic_6(self):self.case(d=18,after=12,expect=False)
 def test_ic_7(self):self.case(alter='rem',expect=False)
 def test_ic_8(self):self.case(alter='reroute',expect=False)
 def test_ic_9(self):self.case(alter='off',expect=False)
 def test_ic_10(self):self.case(follow=True)
 def test_ic_11(self):self.case(blocked=True)
if __name__=='__main__':
 suite=unittest.TestSuite(IC01(x) for x in (['test_ic_1','test_ic_2'] if os.getenv('IC01_BASELINE') else sorted(k for k in vars(IC01) if k.startswith('test_ic_'))))
 raise SystemExit(not unittest.TextTestRunner(verbosity=2).run(suite).wasSuccessful())
