//go:build linux

package main

// CPA Refine removal on the stand-in head unit (fakehu_test.go), with the real release zip and its own script.

import (
	"os"
	"path/filepath"
	"sort"
	"strings"
	"testing"
	"time"
)

const (
	tPlugin   = "fs/sda1/opt/hmi/data/ID5/Plugins/CarPlayMenu"
	tSettings = "fs/sda1/opt/hmi/data/ID5/carplaymenu"
	tBackups  = "fs/sda1/opt/carplay-advanced-backups"
	tVoice    = "/var/opt/hmi/data/rw/carplaymenu/voice/Connectivity"
)

func newestCPA(t *testing.T) string {
	z, _ := filepath.Glob("../releases/hud-advanced/hud-advanced-v*.zip")
	if len(z) == 0 {
		t.Skip("no HUD Advanced zip in releases/")
	}
	ver := func(p string) string {
		return strings.TrimSuffix(strings.TrimPrefix(filepath.Base(p), "hud-advanced-v"), ".zip")
	}
	sort.Slice(z, func(i, j int) bool { return verLess(ver(z[i]), ver(z[j])) })
	return z[len(z)-1]
}

// installedCPA: a connected installer, CPA Refine installed by installScript, a changed setting, the voice link, and a line another
// mod added to start_screen.sh after the install.
func installedCPA(t *testing.T, addr string) (*server, App, string, string) {
	t.Helper()
	t.Setenv("XDG_CONFIG_HOME", t.TempDir())
	root := newFakeRoot(t)
	at := serveFakeHU(t, root, addr)
	s := &server{}
	s.catalog, _ = parseCatalog(embeddedCatalog)
	a, _ := s.appByID("hud-advanced")
	if _, err := s.hu.Connect(at, []string{defaultPassword}, s.info); err != nil {
		t.Fatal(err)
	}
	zb, err := os.ReadFile(newestCPA(t))
	if err != nil {
		t.Fatal(err)
	}
	p, err := openPackage(a, zb)
	if err != nil {
		t.Fatal(err)
	}
	if err := s.installScript(a, p); err != nil {
		t.Fatalf("install: %v\n%s", err, logText(s))
	}
	if o, err := inRoot(root, `echo 6000 > /var/opt/hmi/data/rw/carplaymenu/hud_shift_rpm; mkdir -p /var/opt/hmi/data/rw/carplaymenu/voice; echo patched > `+tVoice+
		`; ln -sP `+tVoice+` /opt/conn/bin/Connectivity; echo "other_mod &" >> /bin/start_screen.sh`); err != nil {
		t.Fatal(o)
	}
	if !strings.Contains(read(root, "bin/start_screen.sh"), cpaHookMark) || !isLink(root, "opt/conn/bin/carplay/mm-ipod") {
		t.Fatalf("not installed as expected\n%s", logText(s))
	}
	return s, a, root, p.Version
}

func logText(s *server) string {
	var b strings.Builder
	for _, l := range s.log {
		b.WriteString(l.Lvl + " " + l.Msg + "\n")
	}
	return b.String()
}
func read(root, rel string) string { b, _ := os.ReadFile(filepath.Join(root, rel)); return string(b) }
func exists(root, rel string) bool { _, err := os.Lstat(filepath.Join(root, rel)); return err == nil }
func isLink(root, rel string) bool {
	fi, err := os.Lstat(filepath.Join(root, rel))
	return err == nil && fi.Mode()&os.ModeSymlink != 0
}

func checkGone(t *testing.T, s *server, root string) {
	t.Helper()
	if got := read(root, "bin/start_screen.sh"); got != fakeStart+"other_mod &\n" {
		t.Errorf("start_screen.sh: %q", got)
	}
	if exists(root, tPlugin) || exists(root, "fs/sda1/opt/cpa-own") {
		t.Error("app folders left")
	}
	for _, f := range []string{"opt/conn/bin/carplay/mm-ipod", "opt/conn/bin/Connectivity"} {
		if read(root, f) != "original "+f || isLink(root, f) {
			t.Errorf("%s is not the original", f)
		}
	}
	if read(root, tBackups+"/originals/mm-ipod") == "" || read(root, tBackups+"/originals/start_screen.sh") != fakeStart {
		t.Error("originals/ not kept")
	}
	if b, _ := filepath.Glob(filepath.Join(root, tBackups, "*-uninstall/plugin/libCarPlayMenu.so")); len(b) != 1 {
		t.Error("no copy of the removed app")
	}
	if s.installed["hud-advanced"] != "" {
		t.Error("still listed as installed")
	}
	if len(s.appBackups) != 0 {
		t.Errorf("offered for the backup clean-up: %v", s.appBackups)
	}
}

func TestUninstallCPA(t *testing.T) {
	s, a, root, _ := installedCPA(t, "127.0.0.1:0")
	if err := s.uninstallScript(a, false); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	checkGone(t, s, root)
	if exists(root, tSettings) {
		t.Error("settings left")
	}
	if b, _ := filepath.Glob(filepath.Join(root, tBackups, "*-uninstall/settings/hud_shift_rpm")); len(b) != 1 {
		t.Error("no copy of the settings")
	}
	if err := s.purgeBackups(a); err == nil {
		t.Error("the backup clean-up accepted CPA Refine")
	}
	// once more: nothing to do, no error
	if err := s.uninstallScript(a, false); err != nil {
		t.Error(err)
	}
}

func TestUninstallCPAKeepConfigThenReinstall(t *testing.T) {
	s, a, root, ver := installedCPA(t, "127.0.0.1:0")
	if err := s.uninstallScript(a, true); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	checkGone(t, s, root)
	zb, _ := os.ReadFile(newestCPA(t))
	p, _ := openPackage(a, zb)
	if err := s.installScript(a, p); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	if read(root, tSettings+"/hud_shift_rpm") != "6000\n" || s.installed["hud-advanced"] != ver {
		t.Error("settings not taken over by the reinstall")
	}
}

func TestUninstallCPARollsBack(t *testing.T) {
	s, a, root, ver := installedCPA(t, "127.0.0.1:0")
	before := read(root, "bin/start_screen.sh")
	os.WriteFile(filepath.Join(root, "fail_mv"), nil, 0o644) // replacing start_screen.sh fails, after the app was moved away
	err := s.uninstallScript(a, false)
	if err == nil || !strings.Contains(err.Error(), "원래대로 되돌림") {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	if read(root, "bin/start_screen.sh") != before || !exists(root, tPlugin+"/libCarPlayMenu.so") || read(root, tSettings+"/hud_shift_rpm") != "6000\n" ||
		!isLink(root, "opt/conn/bin/carplay/mm-ipod") || !isLink(root, "opt/conn/bin/Connectivity") || s.installed["hud-advanced"] != ver {
		t.Errorf("not as before\n%s", logText(s))
	}
	os.Remove(filepath.Join(root, "fail_mv"))
	if err := s.uninstallScript(a, false); err != nil { // and it can be done again
		t.Fatal(err)
	}
	checkGone(t, s, root)
}

func TestUninstallCPAScriptFromRelease(t *testing.T) {
	s, a, root, ver := installedCPA(t, "127.0.0.1:0")
	f := filepath.Join(root, "fs/sda1/opt/cpa-own/CPA_Refine_v"+ver+"/carplay-advanced.sh")
	b, _ := os.ReadFile(f)
	os.WriteFile(f, append(b, []byte("\n# damaged\n")...), 0o644) // no longer matches SHA256SUMS: must not be run
	if err := s.uninstallScript(a, false); err == nil || !exists(root, tPlugin) {
		t.Fatalf("no intact script and no release: %v", err)
	}
	zb, _ := os.ReadFile(newestCPA(t))
	s.releases = []Release{{Tag: "hud-advanced-v" + ver, Assets: []Asset{{Name: "hud-advanced-v" + ver + ".zip", Size: int64(len(zb)), URL: "http://127.0.0.1:1/none"}}}}
	vs := versionsOf(a, s.releases, s.dev, nil)
	if len(vs) != 1 {
		t.Fatalf("%v", vs)
	}
	os.WriteFile(filepath.Join(dataDir(), "cache", vs[0].cacheName), zb, 0o644) // as if downloaded before
	if err := s.uninstallScript(a, false); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	checkGone(t, s, root)
}

func TestUninstallCPAWaitsForOthers(t *testing.T) {
	s, a, root, _ := installedCPA(t, "127.0.0.1:0")
	inRoot(root, `mkdir /var/opt/carplay-advanced.lock; echo 1 > /var/opt/carplay-advanced.lock/pid`) // pid 1 runs
	if err := s.uninstallScript(a, false); err == nil || !strings.Contains(err.Error(), "진행 중") || !exists(root, tPlugin) {
		t.Fatalf("%v", err)
	}
}

func TestServeFakeHU(t *testing.T) {
	addr := os.Getenv("FAKEHU_LISTEN")
	if addr == "" {
		t.Skip("FAKEHU_LISTEN not set")
	}
	_, _, root, _ := installedCPA(t, addr)
	for dir, v := range map[string]string{"Plugins/TaxiMeter": "1.8.2", "PluginBackups/TaxiMeter-20261223-210500": "1.8.1",
		"PluginBackups/TaxiMeter-20261222-174000": "1.8.0", "PluginBackups/WarmDeck-20261220-113200": "1.0",
		"Plugins/BoostDeck": "", "../../../../../../mnt/umass00100t12/hu-app-backup/MhdMaps-20261224-201200-removed": "1.5.5"} { // for the remove tab's list
		d := filepath.Join(root, "fs/sda1/opt/hmi/data/ID5", dir)
		os.MkdirAll(d, 0o755)
		os.WriteFile(filepath.Join(d, "x.manifest"), []byte("x"), 0o644)
		os.WriteFile(filepath.Join(d, "VERSION"), []byte(v+"\n"), 0o644)
		if strings.Contains(dir, "mnt/") {
			os.WriteFile(filepath.Join(d, usbKeepMark), []byte("ok\n"), 0o644)
		}
	}
	t.Logf("fake head unit on %s, files in %s", addr, root)
	time.Sleep(24 * time.Hour)
}
