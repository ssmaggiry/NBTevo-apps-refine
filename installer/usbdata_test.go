package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"testing"
)

func dataZip(files ...string) ([]byte, string) { // name, content, name, content...
	var b bytes.Buffer
	z := zip.NewWriter(&b)
	for i := 0; i < len(files); i += 2 {
		w, _ := z.Create(files[i])
		w.Write([]byte(files[i+1]))
	}
	z.Close()
	return b.Bytes(), fmt.Sprintf("sha256:%x", sha256.Sum256(b.Bytes()))
}

func TestSaveUsbData(t *testing.T) {
	t.Setenv("XDG_CONFIG_HOME", t.TempDir())
	t.Setenv("AppData", t.TempDir())
	sum := func(s string) string { return fmt.Sprintf("%x", sha256.Sum256([]byte(s))) }
	good := []string{"Map_2/cameras.bin", "CAM", "Map_2/VERSION", "2\n", "Map_2/SHA256SUMS", sum("CAM") + "  cameras.bin\n" + sum("2\n") + "  VERSION\n", "안내.txt", "source"}
	with := func(i int, v string) []string { c := append([]string{}, good...); c[i] = v; return c }
	for _, c := range []struct {
		name   string
		files  []string
		digest string // "" = the right one
		ok     bool
	}{
		{"good", good, "", true},
		{"changed on the way", good, "sha256:00", false},
		{"no digest", good, "-", false},
		{"a file not as listed", with(1, "cam"), "", false},
		{"a file not listed", append(with(0, "Map_2/cameras.bin"), "Map_2/more.bin", "x"), "", false},
		{"a program beside the folder", with(6, "setup.exe"), "", false},
		{"a second folder", with(6, "Other/a.txt"), "", false},
		{"out of the stick", with(6, "../a.txt"), "", false},
	} {
		zb, dg := dataZip(c.files...)
		if c.digest != "" {
			dg = c.digest
		}
		web := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, _ *http.Request) { w.Write(zb) }))
		usb := t.TempDir()
		os.MkdirAll(filepath.Join(usb, "Map_2"), 0o755)
		os.WriteFile(filepath.Join(usb, "Map_2", "old.bin"), []byte("old"), 0o644)
		os.WriteFile(filepath.Join(usb, "song.mp3"), []byte("mine"), 0o644)
		rel := func(tag, url string, pre bool) Release {
			return Release{Tag: tag, Prerelease: pre, Assets: []Asset{{Name: "Map.zip", URL: url, Size: int64(len(zb)), Digest: dg}}}
		}
		s := &server{drives: []Drive{{Root: usb, OK: true}}, releases: []Release{rel("map-v1", "bad", false), rel("map-v2", web.URL, false), rel("map-v3", "bad", true), rel("other-v9", "bad", false)}}
		s.catalog.UsbData = []UsbData{{ID: "map", Name: "Map", TagPrefix: "map-v"}}
		if v := s.usbDataViews(); len(v) != 1 || v[0].Version != "2" {
			t.Fatalf("views %v", v)
		}
		os.Remove(cachePath("map-v2__Map.zip"))
		err := s.saveUsbData("map", usb)
		web.Close()
		has := func(n string) bool { _, e := os.Stat(filepath.Join(usb, n)); return e == nil }
		if (err == nil) != c.ok || !has("song.mp3") || has("Map_2/cameras.bin") != c.ok || has("Map_2/old.bin") == c.ok || has("안내.txt") != c.ok {
			t.Errorf("%s: %v", c.name, err)
		}
		if err := s.saveUsbData("map", "elsewhere"); err != errNoUSB {
			t.Errorf("not a stick: %v", err)
		}
	}
}
