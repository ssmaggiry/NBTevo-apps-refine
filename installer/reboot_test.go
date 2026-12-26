//go:build linux

package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// Stand-ins: /down = the unit is off (nothing on hu-omap answers). The tool needs LD_LIBRARY_PATH, as in the car.
const (
	fakeOnDown = "#!/bin/ksh\n[ -f /down ] && exit 1\nshift 2\nexport FAKE_NODE=hu-omap\nexec \"$@\"\n"
	fakeOnOff  = "#!/bin/ksh\ncase \":$LD_LIBRARY_PATH:\" in *:/opt/dsi/lib:*) ;; *) echo 'ldd:FATAL: Could not load library x.so.4'; exit 1 ;; esac\n[ \"$1\" = appreset ] || exit 2\n[ -f /tool_dead ] || echo > /down\n"
	fakeCatRB  = "#!/bin/ksh\nif [ -n \"$LD_PRELOAD\" ]; then p=$LD_PRELOAD; unset LD_PRELOAD; [ -s $p ] && [ ! -f /lib_dead ] && echo > /down; exit 1; fi\nexec busybox cat \"$@\"\n"
)

func TestReboot(t *testing.T) {
	w, p := rebootWait, rebootPoll
	rebootWait, rebootPoll = 100*time.Millisecond, 20*time.Millisecond
	defer func() { rebootWait, rebootPoll = w, p }()
	for _, c := range []struct {
		name   string
		marks  string // files at the root of the stand-in
		tool   bool
		ok     bool
		second bool
	}{
		{"appreset with the library folders", "", true, true, false},
		{"appreset does nothing", "tool_dead", true, true, true},
		{"no tool", "", false, true, true},
		{"nothing works", "tool_dead lib_dead", true, false, true},
	} {
		t.Run(c.name, func(t *testing.T) {
			root := newFakeRoot(t)
			put := func(rel, data string) {
				f := filepath.Join(root, rel)
				os.MkdirAll(filepath.Dir(f), 0o755)
				os.Remove(f)
				if err := os.WriteFile(f, []byte(data), 0o755); err != nil {
					t.Fatal(err)
				}
			}
			put("bin/on", fakeOnDown)
			put("bin/cat", fakeCatRB)
			put("opt/dsi/lib/x.so.4", "")
			if c.tool {
				put("opt/core/bin/OnOffDSICommander", fakeOnOff)
			}
			for _, m := range strings.Fields(c.marks) {
				put(m, "")
			}
			s := &server{savedPw: map[string]string{}}
			if _, err := s.hu.Connect(serveFakeHU(t, root, "127.0.0.1:0"), []string{defaultPassword}, s.info); err != nil {
				t.Fatal(err)
			}
			var log []string
			err := s.hu.Reboot(func(f string, a ...any) { s.info(f, a...); log = append(log, f) })
			if (err == nil) != c.ok || strings.Contains(strings.Join(log, "\n"), "두 번째") != c.second {
				t.Errorf("err %v, log %q", err, log)
			}
			if s.hu.Connected() == c.ok {
				t.Errorf("connected: %v", s.hu.Connected())
			}
			if _, e := os.Stat(filepath.Join(root, "down")); (e == nil) != c.ok {
				t.Errorf("down: %v", e)
			}
		})
	}
}
