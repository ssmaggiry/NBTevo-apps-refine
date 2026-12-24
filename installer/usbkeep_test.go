//go:build linux

package main

// Old app folders go to the USB stick in the (stand-in) head unit, or are deleted without one.

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const tUSB = "mnt/umass00100t12"

func withUSB(t *testing.T) (*server, string, string) {
	t.Helper()
	s, root := backupUnit(t)
	os.MkdirAll(filepath.Join(root, tUSB), 0o755)
	d := filepath.Join(root, tPlugins, "BoostDeck")
	os.MkdirAll(filepath.Join(d, "sub/deep"), 0o755)
	os.WriteFile(filepath.Join(d, "x.manifest"), []byte("x"), 0o644)
	os.WriteFile(filepath.Join(d, "lib one.so"), []byte("\x00so\n"), 0o755) // a space, a hidden file, folders in folders
	os.WriteFile(filepath.Join(d, "sub/deep/worker"), []byte("w"), 0o755)
	os.WriteFile(filepath.Join(d, "sub/.conf"), []byte("c"), 0o644)
	s.readInstalled()
	return s, root, d
}

func boost(s *server) App { a, _ := s.appByID("x-boostdeck"); return a }

func TestRemoveToUSBAndBack(t *testing.T) {
	s, root, d := withUSB(t)
	if err := s.uninstall(boost(s), false, true); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	b, _ := filepath.Glob(filepath.Join(root, tUSB, usbKeepDir, "BoostDeck-*-removed"))
	hu, _ := filepath.Glob(filepath.Join(root, tPB, "BoostDeck-*"))
	if len(b) != 1 || len(hu) != 1 || exists(root, tPlugins+"/BoostDeck") { // hu: the old one from backupUnit
		t.Fatalf("usb %v hu %v\n%s", b, hu, logText(s))
	}
	filepath.Walk(b[0], func(p string, i os.FileInfo, _ error) error { // as FAT: no executable files
		if !i.IsDir() {
			os.Chmod(p, 0o666)
		}
		return nil
	})
	var id string
	for _, x := range s.group("x-boostdeck").Backups {
		if x.USB {
			id = x.ID
		}
	}
	if err := s.appBackupJob("restore", "x-boostdeck", id, true); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	for f, mode := range map[string]os.FileMode{"x.manifest": 0o644, "lib one.so": 0o755, "sub/deep/worker": 0o755, "sub/.conf": 0o644} {
		if i, err := os.Stat(filepath.Join(d, f)); err != nil || i.Mode().Perm() != mode {
			t.Errorf("%s: %v %v", f, i, err)
		}
	}
	if exists(root, tPlugins+"/BoostDeck/"+usbKeepMark) || exists(root, tPB+"/.installer-stage") || !exists(b[0], usbKeepMark) {
		t.Error("marker or stage wrong")
	}
}

func TestRemoveWithoutUSB(t *testing.T) {
	s, root, _ := withUSB(t)
	os.RemoveAll(filepath.Join(root, tUSB))
	if err := s.uninstall(boost(s), false, true); err == nil || !exists(root, tPlugins+"/BoostDeck/x.manifest") { // told "to USB", but it is gone
		t.Fatal("removed without the promised backup")
	}
	if err := s.uninstall(boost(s), false, false); err != nil {
		t.Fatal(err)
	}
	if hu, _ := filepath.Glob(filepath.Join(root, tPB, "BoostDeck-*")); len(hu) != 1 || exists(root, tPlugins+"/BoostDeck") {
		t.Errorf("%v", hu)
	}
}

func TestUSBCopyFailsKeepsFolder(t *testing.T) {
	s, root, d := withUSB(t)
	os.Symlink("x.manifest", filepath.Join(d, "link")) // a FAT stick cannot hold it
	if err := s.uninstall(boost(s), false, true); err != nil {
		t.Fatal(err)
	}
	hu, _ := filepath.Glob(filepath.Join(root, tPB, "BoostDeck-*-removed"))
	usb, _ := filepath.Glob(filepath.Join(root, tUSB, usbKeepDir, "*"))
	if len(hu) != 1 || len(usb) != 0 || !strings.Contains(logText(s), "지우지 않고 헤드유닛에 남김") {
		t.Errorf("hu %v usb %v\n%s", hu, usb, logText(s))
	}
}

func TestIncompleteUSBCopyNotRestorable(t *testing.T) {
	s, root, _ := withUSB(t)
	p := filepath.Join(root, tUSB, usbKeepDir, "WarmDeck-20261223-100000")
	os.MkdirAll(p, 0o755)
	os.WriteFile(filepath.Join(p, "x.manifest"), nil, 0o644)
	if s.readInstalled(); s.appBackupJob("restore", "dir:WarmDeck", "usb:20261223-100000", true) == nil {
		t.Error("restored a half copy")
	}
}

func TestInstallPutsOldAway(t *testing.T) {
	for _, usb := range []bool{true, false} {
		s, root, _ := withUSB(t)
		if !usb {
			os.RemoveAll(filepath.Join(root, tUSB))
		}
		a, _ := s.appByID("taxi-meter")
		a.Replaces = []string{"BoostDeck"}
		p := &Package{Version: "1.8.3", Files: []PkgFile{{Rel: "TaxiMeter/VERSION", Data: []byte("1.8.3\n")}, {Rel: "TaxiMeter/x.manifest", Data: []byte("x")}}}
		if err := s.install(a, p, true, usb); err != nil {
			t.Fatalf("%v\n%s", err, logText(s))
		}
		onHU, _ := filepath.Glob(filepath.Join(root, tPB, "*"))
		onUSB, _ := filepath.Glob(filepath.Join(root, tUSB, usbKeepDir, "*"))
		want := map[bool]int{true: 2, false: 0}[usb]
		if len(onHU) != 8 || len(onUSB) != want || s.installed["taxi-meter"] != "1.8.3" || exists(root, tPlugins+"/BoostDeck") {
			t.Errorf("usb %v: %v %v", usb, onHU, onUSB)
		}
	}
}
