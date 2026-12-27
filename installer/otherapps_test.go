//go:build linux

package main

// Apps that are not in apps.json, on the stand-in head unit (fakehu_test.go).

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

var armELF = append([]byte{0x7f, 'E', 'L', 'F', 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 40, 0}, bytes.Repeat([]byte{0, 0xff, 0x0a, 0x0d}, 500)...)

func testManifest(name, id string) []byte {
	return []byte(`<plugin><name>` + name + `</name><file>{pluginDir}/` + name + `</file><id>` + id + `</id><DescFile>{pluginDir}/` + name + `.xml</DescFile></plugin>`)
}

func appFiles(name, id, ver string) map[string][]byte {
	return map[string][]byte{
		name + "/" + name + ".manifest": testManifest(name, id), name + "/" + name + ".xml": []byte("<x/>"),
		name + "/VERSION": []byte(ver + "\n"), name + "/lib" + name + ".so": armELF, name + "/worker-qnx": armELF,
	}
}

func packZip(files map[string][]byte, pre string) []byte {
	sums := ""
	for n, b := range files {
		sums += fmt.Sprintf("%x  %s\n", sha256.Sum256(b), n)
	}
	return packSums(files, pre, sums)
}

func packSums(files map[string][]byte, pre, sums string) []byte {
	var buf bytes.Buffer
	z := zip.NewWriter(&buf)
	for n, b := range files {
		w, _ := z.Create(pre + n)
		w.Write(b)
	}
	w, _ := z.Create(pre + "SHA256SUMS")
	w.Write([]byte(sums))
	w, _ = z.Create(pre + "README_ko.txt")
	w.Write([]byte("x"))
	z.Close()
	return buf.Bytes()
}

func otherUnit(t *testing.T) (*server, string) {
	t.Helper()
	s, root := backupUnit(t)
	s.devToken, s.devRepo = "token", "owner/dev"
	os.WriteFile(filepath.Join(root, tPlugins, "TaxiMeter/TaxiMeter.manifest"), testManifest("TaxiMeter", "150"), 0o644)
	os.WriteFile(filepath.Join(root, "opt/hmi/ID5/data/ro/Plugins/NbtAad/NbtAad.manifest"), testManifest("NbtAad", "90"), 0o644)
	s.readInstalled()
	return s, root
}

func (s *server) installZip(zb []byte, usb bool) error {
	v, err := s.checkZip("x.zip", zb)
	if err != nil {
		return err
	}
	return s.installPicked(v.ID, usb)
}

func TestOpenOther(t *testing.T) {
	for _, pre := range []string{"", "newapp-v1.0.0/"} {
		p, err := openOther(packZip(appFiles("NewApp", "199", "1.0.0_Test"), pre))
		if err != nil || p.Version != "1.0.0_Test" || p.Plugins[0].IDs[0] != "199" || len(p.Files) != 5 {
			t.Fatalf("%q: %+v %v", pre, p, err)
		}
	}
	for want, change := range map[string]func(map[string][]byte){
		"ARM":     func(f map[string][]byte) { f["NewApp/worker-qnx"] = []byte("#!/bin/sh") },
		"lib":     func(f map[string][]byte) { delete(f, "NewApp/libNewApp.so") },
		"xml":     func(f map[string][]byte) { delete(f, "NewApp/NewApp.xml") },
		"VERSION": func(f map[string][]byte) { delete(f, "NewApp/VERSION") },
		"폴더 이름":   func(f map[string][]byte) { f["NewApp/NewApp.manifest"] = testManifest("Other", "199") },
		"파일 이름":   func(f map[string][]byte) { f["NewApp/a b$(x)"] = []byte("x") },
	} {
		f := appFiles("NewApp", "199", "1.0.0")
		change(f)
		if _, err := openOther(packZip(f, "")); err == nil || !strings.Contains(err.Error(), want) {
			t.Errorf("%s: %v", want, err)
		}
	}
	f := appFiles("NewApp", "199", "1.0.0")
	sums := ""
	for n := range f {
		sums += strings.Repeat("0", 64) + "  " + n + "\n"
	}
	if _, err := openOther(packSums(f, "", sums)); err == nil || !strings.Contains(err.Error(), "SHA-256") {
		t.Errorf("damaged zip: %v", err)
	}
	for _, n := range []string{"DduDeck", "CarPlayMenu"} {
		if _, err := openOther(packZip(appFiles(n, "151", "1.0.0"), "")); err == nil || !strings.Contains(err.Error(), "설치하면 안 되는") {
			t.Errorf("%s: %v", n, err)
		}
	}
}

func TestOtherNeedsToken(t *testing.T) {
	s, root := otherUnit(t)
	zb := packZip(appFiles("NewApp", "199", "1.0.0"), "")
	v, err := s.checkZip("x.zip", zb)
	if err != nil || v.Listed || v.Installed != "" || v.Name != "NewApp" {
		t.Fatalf("%+v %v", v, err)
	}
	s.devToken = "" // cleared between the question and the answer
	if err := s.installPicked(v.ID, false); err == nil {
		t.Error("installed without the token")
	}
	if _, err := s.checkZip("x.zip", zb); err == nil || !strings.Contains(err.Error(), "저장소 토큰") {
		t.Errorf("%v", err)
	}
	if exists(root, tPlugins+"/NewApp") {
		t.Error("files written")
	}
	// a listed app needs no token
	f := appFiles("TaxiMeter", "150", "1.9.0")
	v, err = s.checkZip("taxi.zip", packZip(f, ""))
	if err != nil || !v.Listed || v.Installed != "1.8.2" {
		t.Fatalf("%+v %v", v, err)
	}
	if err := s.installPicked("other", false); err == nil {
		t.Error("another zip than the shown one installed")
	}
	if err := s.installZip(packZip(f, ""), false); err != nil || s.installed["taxi-meter"] != "1.9.0" {
		t.Errorf("%v %v", err, s.installed)
	}
}

func TestOtherInstallUpdateRemove(t *testing.T) {
	s, root := otherUnit(t)
	os.MkdirAll(filepath.Join(root, tUSB), 0o755)
	app := filepath.Join(root, tPlugins, "NewApp")
	if err := s.installZip(packZip(appFiles("NewApp", "199", "1.0.0"), ""), true); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	for n, want := range map[string]os.FileMode{"worker-qnx": 0o755, "libNewApp.so": 0o755, "NewApp.xml": 0o644} {
		if st, err := os.Stat(filepath.Join(app, n)); err != nil || st.Mode().Perm() != want {
			t.Errorf("%s: %v %v", n, st, err)
		}
	}
	os.WriteFile(filepath.Join(app, "gateway-ip.txt"), []byte("1"), 0o644)
	if err := s.installZip(packZip(appFiles("NewApp", "199", "1.0.1"), "x/"), true); err != nil {
		t.Fatalf("%v\n%s", err, logText(s))
	}
	if s.installed["dir:NewApp"] != "1.0.1" || !exists(root, tPlugins+"/NewApp/gateway-ip.txt") {
		t.Errorf("%v", s.installed)
	}
	if g := s.group("dir:NewApp"); g == nil || g.Installed != "1.0.1" || len(g.Backups) != 1 || !g.Backups[0].USB || g.Backups[0].Version != "1.0.0" {
		t.Errorf("%+v", g)
	}
	a, ok := s.appByID("dir:NewApp")
	if !ok || len(s.others) != 1 { // once, although data/rw is a link to data/ID5
		t.Fatalf("%v %+v", ok, s.others)
	}
	tok := s.devToken
	s.devToken = ""
	if _, ok := s.appByID("dir:NewApp"); ok {
		t.Error("offered without the token")
	}
	s.devToken = tok
	if err := s.uninstall(a, false, true); err != nil || exists(root, tPlugins+"/NewApp") || !exists(root, tPlugins+"/TaxiMeter/VERSION") {
		t.Errorf("%v", err)
	}
	if usb, _ := filepath.Glob(filepath.Join(root, tUSB, usbKeepDir, "NewApp-*")); len(usb) != 2 || len(s.others) != 0 {
		t.Errorf("%v %+v", usb, s.others)
	}
}

func TestOtherConflicts(t *testing.T) {
	s, root := otherUnit(t)
	for _, c := range [][3]string{{"NewApp", "150", "TaxiMeter"}, {"NewApp", "90", "NbtAad"}, {"NbtAad", "199", "같은 이름"}} {
		if err := s.installZip(packZip(appFiles(c[0], c[1], "1.0.0"), ""), false); err == nil || !strings.Contains(err.Error(), c[2]) {
			t.Errorf("%v: %v", c, err)
		}
		if exists(root, tPlugins+"/"+c[0]) {
			t.Errorf("%v installed", c)
		}
	}
	os.MkdirAll(filepath.Join(root, tPlugins, "NewApp"), 0o755)
	os.WriteFile(filepath.Join(root, tPlugins, "NewApp/Else.manifest"), testManifest("Else", "77"), 0o644)
	if err := s.installZip(packZip(appFiles("NewApp", "199", "1.0.0"), ""), false); err == nil {
		t.Error("another app's folder replaced")
	}
}

// A real release zip of an app that this list does not have.
func TestOtherRealZip(t *testing.T) {
	z, _ := filepath.Glob("../releases/ddu/ddu-v*.zip")
	if len(z) == 0 {
		t.Skip("no DDU zip in releases/")
	}
	zb, _ := os.ReadFile(z[len(z)-1])
	s, root := otherUnit(t)
	var apps []App
	for _, a := range s.catalog.Apps {
		if a.ID != "ddu" {
			apps = append(apps, a)
		}
	}
	s.catalog.Apps = apps
	if err := s.installZip(zb, false); err != nil || s.installed["dir:DDU"] == "" || !exists(root, tPlugins+"/DDU/VERSION") {
		t.Fatalf("%v\n%s", err, logText(s))
	}
}
