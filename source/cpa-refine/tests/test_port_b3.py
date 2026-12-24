"""Independent 1.9.03 proof policy: same numeric distance in a subsequent message is valid."""
import sys as _sys, pathlib as _pl; _sys.path.insert(0, str(_pl.Path(__file__).resolve().parent))  # v2.0: run from the repository too
import os,struct,time,unittest
from test_ic01 import upd,man
import test_cc_live as live
from test_cc_live import tlv
live.HARNESS=live.HARNESS.replace('if (!strncmp(line, "sleep ", 6))', '''if (!strncmp(line, "view", 4)) {
      struct rg_view v; rg_view_get(&v);
      printf("B3 %u %u %u %u\\n", v.index,v.dist,v.transition_pending,v.transition_ready);
    } else if (!strncmp(line, "sleep ", 6))''')
class B3Port(live.RgKombi):
 def view(self):
    self.p.stdin.write('view\n'); self.p.stdin.flush(); vals=self.p.stdout.readline().strip().split(); self.assertEqual(vals[0],'B3'); self.assertEqual(self.p.stdout.readline().strip(),'ok'); return tuple(map(int,vals[1:]))
 def test_same_distance_after_change(self):
    (self.cfg/'kombi_g').write_text('1');(self.cfg/'g30_cc_profile').write_text('G30CC1 7 4 120 120 600 250 5000 0 12000 2000 256 1 1 2\n'); self.start()
    self.msg(0x5202,man(6,0)); self.msg(0x5202,man(9,1));self.msg(0x5201,upd(6,18,100,0,'off',src=True));
    self.msg(0x5201,upd(9,18,100,0,'off'));self.assertEqual(self.view(),(9,18,1,0));
    self.msg(0x5201,upd(9,18,100,0,'off'));self.assertEqual(self.view(),(9,18,1,1));
if __name__=='__main__':unittest.main(defaultTest='B3Port.test_same_distance_after_change',verbosity=2)
