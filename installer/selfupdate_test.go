package main

// The self-update end to end with real programs (also on Windows, .github/workflows/installer-test.yml): v1.4.0 and v9.9.9 built
// from this source, a stand-in release server, the update started through the page's API.

import (
	"bytes"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
	"time"

	"archive/zip"
)

func TestSelfUpdate(t *testing.T) {
	mux := http.NewServeMux()
	web := httptest.NewServer(mux)
	defer web.Close()
	tmp := t.TempDir()
	ext := ""
	if runtime.GOOS == "windows" {
		ext = ".exe"
	}
	build := func(ver string) []byte {
		out := filepath.Join(tmp, "build-"+ver+ext)
		c := exec.Command("go", "build", "-mod=vendor", "-o", out, "-ldflags",
			"-X main.Version="+ver+" -X 'main.Label=_build by burrow' -X main.releaseAPI="+web.URL+"/rel.json -X main.releaseDownload="+web.URL+"/", ".")
		if b, err := c.CombinedOutput(); err != nil {
			t.Fatalf("%v\n%s", err, b)
		}
		b, _ := os.ReadFile(out)
		return b
	}
	oldExe, newExe := build("1.4.0"), build("9.9.9")
	broken := append([]byte{}, newExe[:2048]...) // starts like an exe, cannot run

	var asset, rel []byte
	mux.HandleFunc("/i.zip", func(w http.ResponseWriter, _ *http.Request) { w.Write(asset) })
	mux.HandleFunc("/rel.json", func(w http.ResponseWriter, _ *http.Request) { w.Write(rel) })

	for _, c := range []struct {
		name    string
		exe     []byte
		badSum  bool
		want    string // version that answers afterwards
		wantLog string
	}{
		{"update", newExe, false, "9.9.9", ""},
		{"wrong checksum", newExe, true, "1.4.0", "SHA-256과 맞지 않음"},
		{"new version does not start", broken, false, "1.4.0", "되돌림"},
	} {
		t.Run(c.name, func(t *testing.T) {
			var z bytes.Buffer
			zw := zip.NewWriter(&z)
			f, _ := zw.Create("NBTevo-Installer.exe")
			f.Write(c.exe)
			zw.Close()
			asset = z.Bytes()
			sum := fmt.Sprintf("%x", sha256.Sum256(asset))
			if c.badSum {
				sum = strings.Repeat("0", 64)
			}
			rel, _ = json.Marshal([]Release{{Tag: "installer-v9.9.9", Assets: []Asset{{Name: "i.zip", Size: int64(len(asset)), Digest: "sha256:" + sum, URL: web.URL + "/i.zip"}}}})

			dir := t.TempDir()
			exe := filepath.Join(dir, "my installer"+ext) // the user may have renamed it
			os.WriteFile(exe, oldExe, 0o755)
			ln, _ := net.Listen("tcp", "127.0.0.1:0")
			addr := ln.Addr().String()
			ln.Close()
			cmd := exec.Command(exe, "-listen", addr, "-no-browser")
			sub := filepath.Join(dir, "tmp")
			os.Mkdir(sub, 0o755)
			cmd.Env = append(os.Environ(), "TMP="+sub, "TEMP="+sub, "TMPDIR="+sub, "APPDATA="+dir, "XDG_CONFIG_HOME="+dir)
			if err := cmd.Start(); err != nil {
				t.Fatal(err)
			}
			go cmd.Wait()
			call := func(method, what string) (string, error) {
				req, _ := http.NewRequest(method, "http://"+addr+"/api/"+what, strings.NewReader("{}"))
				req.Header.Set("X-Installer", "1")
				r, err := (&http.Client{Timeout: 5 * time.Second}).Do(req)
				if err != nil {
					return "", err
				}
				defer r.Body.Close()
				b, _ := io.ReadAll(r.Body)
				return string(b), nil
			}
			defer func() { call("POST", "quit"); time.Sleep(time.Second) }()
			state := func() (st struct {
				Version, Busy string
				Update        *installerUpdate
			}, all string) {
				all, _ = call("GET", "state")
				json.Unmarshal([]byte(all), &st)
				return
			}
			wait := func(what string, ok func() bool) {
				t.Helper()
				for end := time.Now().Add(60 * time.Second); !ok(); time.Sleep(300 * time.Millisecond) {
					if time.Now().After(end) {
						_, all := state()
						t.Fatalf("%s: timeout\n%s", what, all)
					}
				}
			}
			wait("start", func() bool { st, _ := state(); return st.Version == "1.4.0" })
			if st, all := state(); st.Update == nil || st.Update.Version != "9.9.9" {
				t.Fatalf("no notice: %s", all)
			}
			call("POST", "self-update")
			wait("result", func() bool {
				st, all := state()
				return st.Version == c.want && st.Busy == "" && strings.Contains(all, c.wantLog)
			})
			want := oldExe
			if c.want == "9.9.9" {
				want = newExe
				wait("old file removed", func() bool { _, err := os.Stat(exe + ".old"); return os.IsNotExist(err) })
			}
			if got, _ := os.ReadFile(exe); !bytes.Equal(got, want) {
				t.Error("wrong program file")
			}
			if left, _ := filepath.Glob(filepath.Join(dir, "*.new")); len(left) > 0 {
				t.Error("left:", left)
			}
		})
	}
}
