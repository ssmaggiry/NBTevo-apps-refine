package main

// Host test of the backup tab: hu_side.ksh under mksh (the head unit has QNX's pdksh) on a fake
// /fs/sda1/opt and USB stick, driven the way backup.go drives it. Skipped when mksh is not installed (apt install mksh).

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

func runKsh(t *testing.T, usb, action string, args []string, data map[string]string, vh string) *hubResult {
	t.Helper()
	// mksh first: like QNX's pdksh, "typeset" in a name() function is local (ksh93 makes it global)
	sh, err := exec.LookPath("mksh")
	if err != nil {
		t.Skip("no mksh")
	}
	body := "HUB_USB=" + shq(usb) + "\n" + hubScript(action, args, data, "20261221_2300", vh, "NBTevo_ID5_2403_Release Build 1")
	cmd := exec.Command(sh, "-s")
	cmd.Stdin = strings.NewReader(body)
	out, _ := cmd.CombinedOutput()
	if os.Getenv("HUBDEBUG") != "" {
		t.Log(string(out))
	}
	r := parseHub(string(out))
	if r.Result != "OK" {
		t.Fatalf("%s: %v\n%s", action, r.err(), out)
	}
	return r
}

func TestBackupRestoreRoundTrip(t *testing.T) {
	root := t.TempDir()
	opt, usb := filepath.Join(root, "opt"), filepath.Join(root, "usb")
	os.MkdirAll(filepath.Join(opt, "conn"), 0o755)
	os.MkdirAll(filepath.Join(opt, "sys"), 0o755)
	os.MkdirAll(usb, 0o755)
	os.WriteFile(filepath.Join(opt, "conn", "macaddr.txt"), []byte("001122334455"), 0o644)
	os.WriteFile(filepath.Join(opt, "sys", "swt"), []byte("xx WBA00000000000001 yy"), 0o600)

	sc0, _ := loadScope()
	for _, p := range []string{"/fs/sda1/opt/hmi/data/ID5/Plugins/CarPlayMenu/boot.sh", "/fs/sda1/opt/hmi/data/ID5/carplaymenu", "/fs/sda1/opt/cpa-own/x", "/fs/sda1/opt/carplay-advanced-backups/originals"} {
		if !under(p, sc0.exclude) {
			t.Errorf("%s is in the backup", p)
		}
	}
	os.MkdirAll(filepath.Join(opt, "cpa"), 0o755) // excluded: neither copied, restored nor removed
	os.WriteFile(filepath.Join(opt, "cpa", "a"), []byte("1"), 0o644)
	old := hubScopeText
	hubScopeText = "full " + opt + "\npair " + opt + "/conn\ninventory " + opt + "\nscan " + opt + "\nexclude " + opt + "/cpa\n"
	defer func() { hubScopeText = old }()

	vh := vinHashOf("WBA00000000000001")
	b := runKsh(t, usb, "backup", []string{"apps_ok"}, nil, vh)
	if b.KV["errors"] != "0" || b.KV["files"] != "2" {
		t.Fatalf("backup kv %v", b.KV)
	}
	l := runKsh(t, usb, "list", nil, nil, vh)
	bk := l.tags("@@BK ")
	if len(bk) != 1 || !strings.HasSuffix(bk[0], "|"+vh+"|NBTevo_ID5_2403_Release Build 1") {
		t.Fatalf("list %v", bk)
	}
	name := strings.SplitN(bk[0], "|", 2)[0]

	// after the backup: a file changes, an app folder appears
	os.WriteFile(filepath.Join(opt, "conn", "macaddr.txt"), []byte("changed"), 0o644)
	os.MkdirAll(filepath.Join(opt, "newapp"), 0o755)
	os.WriteFile(filepath.Join(opt, "newapp", "x"), []byte("x"), 0o644)

	os.WriteFile(filepath.Join(opt, "cpa", "a"), []byte("2"), 0o644)
	os.WriteFile(filepath.Join(opt, "cpa", "b"), []byte("new"), 0o644)

	pv := runKsh(t, usb, "preview", []string{name}, nil, vh)
	sc, _ := loadScope()
	pl := makePlan(pv, sc, "full")
	if len(pl.apply) != 1 || pl.apply[0].code != "changed" || len(pl.top) != 1 || pl.top[0] != filepath.Join(opt, "newapp") {
		t.Fatalf("plan %+v", pl)
	}
	var lines []string
	for _, a := range pl.apply {
		lines = append(lines, a.line)
	}
	runKsh(t, usb, "restore", []string{name, "20261221_2301", "20261221_2301"},
		map[string]string{"apply.tsv": strings.Join(lines, "\n"), "trash.txt": strings.Join(pl.top, "\n")}, vh)
	if b, _ := os.ReadFile(filepath.Join(opt, "conn", "macaddr.txt")); string(b) != "001122334455" {
		t.Fatalf("not restored: %q", b)
	}
	if _, err := os.Stat(filepath.Join(opt, "newapp")); !os.IsNotExist(err) {
		t.Fatal("new folder not moved to the trash")
	}
	if _, err := os.Stat(filepath.Join(usb, "hu-back", "_trash")); err != nil {
		t.Fatal("no trash on the stick")
	}
	a, _ := os.ReadFile(filepath.Join(opt, "cpa", "a"))
	if b, _ := os.ReadFile(filepath.Join(opt, "cpa", "b")); string(a) != "2" || string(b) != "new" {
		t.Fatal("an excluded folder was changed")
	}
}

func TestVinFromBytes(t *testing.T) {
	m := vinRe.FindAllString("\x00\x01WBA12345678901234\x00WBA12345678901234 WOI00000000000000", -1)
	if len(m) != 2 || m[0] != "WBA12345678901234" {
		t.Fatalf("%v", m)
	}
}

func TestOtherFirmwareNotRestored(t *testing.T) {
	if f := cleanFirmware("NBTevo_ID5_2403_Release  ID5|2403 Build 1\r\nmore\n"); f != "NBTevo_ID5_2403_Release ID5 2403 Build 1" {
		t.Errorf("%q", f)
	}
	s := &server{vinHash: "h", fw: "B"}
	s.bk.List = []hubBackup{{Name: "x", Complete: true, Car: "this", vin: "h", Firmware: "A", FwOther: true}}
	if err := s.restorePreview("x"); err == nil || !strings.Contains(err.Error(), "다른 펌웨어") {
		t.Error(err)
	}
	s.bk.List[0].Firmware = "" // not recorded
	if err := s.restorePreview("x"); err == nil || !strings.Contains(err.Error(), "펌웨어 버전이 없는") {
		t.Error(err)
	}
	s.bk.Plan, s.plans = "x", map[string]*restorePlan{"full": {}}
	if err := s.restoreRun("full", "keep"); err == nil || !strings.Contains(err.Error(), "이 펌웨어") {
		t.Error(err)
	}
}
