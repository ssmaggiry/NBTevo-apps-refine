//go:build linux

package main

// PluginBackups on the stand-in head unit (fakehu_test.go).

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const (
	tPlugins = "fs/sda1/opt/hmi/data/ID5/Plugins"
	tPB      = "fs/sda1/opt/hmi/data/ID5/PluginBackups"
)

func backupUnit(t *testing.T) (*server, string) {
	t.Helper()
	t.Setenv("XDG_CONFIG_HOME", t.TempDir())
	root := newFakeRoot(t)
	at := serveFakeHU(t, root, "127.0.0.1:0")
	s := &server{}
	s.catalog, _ = parseCatalog(embeddedCatalog)
	if _, err := s.hu.Connect(at, []string{defaultPassword}, s.info); err != nil {
		t.Fatal(err)
	}
	put := func(dir, name, version string) {
		p := filepath.Join(root, dir)
		os.MkdirAll(p, 0o755)
		os.WriteFile(filepath.Join(p, name+".manifest"), []byte("x"), 0o644)
		if version != "" {
			os.WriteFile(filepath.Join(p, "VERSION"), []byte(version+"\n"), 0o644)
		}
	}
	put(tPlugins+"/TaxiMeter", "TaxiMeter", "1.8.2")
	put(tPB+"/TaxiMeter-20261222-174000", "TaxiMeter", "1.8.0")
	put(tPB+"/TaxiMeter-20261223-210500", "TaxiMeter", "1.8.1")
	put(tPB+"/TaxiMeter-20261221-100000-1", "TaxiMeter", "1.7.9")
	put(tPB+"/MhdMaps-20261224-201200-removed", "MhdMaps", "1.5.4")
	put(tPB+"/BoostDeck-20261224-201500-replaced", "BoostDeck", "")
	put(tPB+"/WarmDeck-20261220-113200", "WarmDeck", "")
	put(tPB+"/CarPlayMenu-20261220-113200", "CarPlayMenu", "")
	os.MkdirAll(filepath.Join(root, tPB, "ID5_backup_1212"), 0o755)
	os.MkdirAll(filepath.Join(root, tPB, ".installer-stage"), 0o755)
	s.readInstalled()
	return s, root
}

func (s *server) group(id string) *backupGroup {
	for i := range s.appBackups {
		if s.appBackups[i].ID == id {
			return &s.appBackups[i]
		}
	}
	return nil
}

func TestAppBackupList(t *testing.T) {
	s, _ := backupUnit(t)
	var ids []string
	for _, g := range s.appBackups {
		ids = append(ids, g.ID)
	}
	if got := strings.Join(ids, " "); got != "mhd-suite-refine taxi-meter x-boostdeck dir:CarPlayMenu dir:ID5_backup_1212 dir:WarmDeck" {
		t.Error(got)
	}
	x := s.group("taxi-meter")
	if x.Installed != "1.8.2" || len(x.Backups) != 3 || x.Backups[0].Version != "1.8.1" || x.Backups[0].When != "2026-12-23 21:05" || !x.Backups[0].Restorable || x.Backups[2].Version != "1.7.9" {
		t.Errorf("%+v", x)
	}
	if m := s.group("mhd-suite-refine"); m.Installed != "" || m.Backups[0].Why != "제거함" {
		t.Errorf("%+v", m)
	}
	if w := s.group("dir:WarmDeck"); !w.Unlisted || !w.External || !w.Backups[0].Restorable {
		t.Errorf("%+v", w)
	}
	for _, id := range []string{"dir:CarPlayMenu", "dir:ID5_backup_1212"} {
		if g := s.group(id); g.Backups[0].Restorable || s.appBackupJob("restore", id, g.Backups[0].ID, false) == nil {
			t.Errorf("%s must not be restorable", id)
		}
	}
}

func TestAppBackupRestore(t *testing.T) {
	s, root := backupUnit(t)
	if err := s.appBackupJob("restore", "taxi-meter", "20261222-174000", false); err != nil { // over an installed version
		t.Fatal(err)
	}
	g := s.group("taxi-meter")
	if g.Installed != "1.8.0" || len(g.Backups) != 2 || g.Backups[0].Version != "1.8.1" { // no USB stick: 1.8.2 is not kept (usbkeep_test.go: with one)
		t.Errorf("%+v", g)
	}
	for _, c := range [][2]string{{"x-boostdeck", "BoostDeck"}, {"dir:WarmDeck", "WarmDeck"}, {"mhd-suite-refine", "MhdMaps"}} {
		if err := s.appBackupJob("restore", c[0], s.group(c[0]).Backups[0].ID, false); err != nil || !exists(root, tPlugins+"/"+c[1]+"/"+c[1]+".manifest") {
			t.Errorf("%s: %v", c[0], err)
		}
		if s.group(c[0]) != nil {
			t.Errorf("%s still listed", c[0])
		}
	}
}

func TestAppBackupRestoreUndo(t *testing.T) {
	s, root := backupUnit(t)
	os.WriteFile(filepath.Join(root, "fail_restore"), nil, 0o644) // the second move (backup -> Plugins) fails
	err := s.appBackupJob("restore", "taxi-meter", "20261222-174000", false)
	if err == nil || !strings.Contains(err.Error(), "원래대로 되돌림") {
		t.Fatal(err)
	}
	if g := s.group("taxi-meter"); g.Installed != "1.8.2" || len(g.Backups) != 3 {
		t.Errorf("%+v", g)
	}
}

func TestAppBackupDeleteAndTidy(t *testing.T) {
	s, root := backupUnit(t)
	for _, bad := range [][3]string{
		{"tidy", "x-boostdeck", "20261224-201500-replaced"},     // never in one go
		{"tidy", "mhd-suite-refine", "20261224-201200-removed"}, // not installed
		{"tidy", "taxi-meter", "20261222-174000"},               // not the newest
		{"delete", "taxi-meter", "../../Plugins/TaxiMeter"},
		{"delete", "dir:..", ".."},
		{"wipe", "taxi-meter", "20261222-174000"},
	} {
		if s.appBackupJob(bad[0], bad[1], bad[2], false) == nil {
			t.Errorf("accepted %v", bad)
		}
	}
	if len(s.appBackups) != 6 || len(s.group("taxi-meter").Backups) != 3 {
		t.Fatal("something was deleted")
	}
	if err := s.appBackupJob("tidy", "taxi-meter", "20261223-210500", false); err != nil {
		t.Fatal(err)
	}
	if g := s.group("taxi-meter"); len(g.Backups) != 1 || g.Backups[0].Version != "1.8.1" || g.Installed != "1.8.2" {
		t.Errorf("%+v", g)
	}
	for _, id := range []string{"x-boostdeck", "dir:WarmDeck", "dir:ID5_backup_1212"} {
		if err := s.appBackupJob("delete", id, s.group(id).Backups[0].ID, false); err != nil || s.group(id) != nil {
			t.Errorf("%s: %v", id, err)
		}
	}
	a, _ := s.appByID("mhd-suite-refine")
	if err := s.purgeBackups(a); err != nil || s.group("mhd-suite-refine") != nil {
		t.Error(err)
	}
	if !exists(root, tPlugins+"/TaxiMeter/VERSION") || !exists(root, tPB+"/CarPlayMenu-20261220-113200") {
		t.Error("deleted too much")
	}
}
