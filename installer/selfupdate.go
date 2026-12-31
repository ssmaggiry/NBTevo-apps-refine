package main

// Installer 1.4.1: the installer updates itself. A newer "installer-v<version>" Release of the public repository shows a notice; [지금
// 업데이트] downloads its asset (a zip with the exe, or the exe), checks size and SHA-256 against GitHub's own record, swaps the file
// (Windows lets a running exe be renamed, not overwritten) and starts the new one on the same address. The old program ends only
// after the new one has answered; otherwise the old file comes back and goes on.

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"time"
)

// where the asset of a release must come from (a var for the update test: -ldflags -X)
var releaseDownload = "https://github.com/" + repo + "/releases/download/"

type installerUpdate struct {
	Version string `json:"version"`
	URL     string `json:"url"`   // release page
	Notes   string `json:"notes"` // release text
	asset   Asset
}

// newerInstaller: the highest installer release above this version, nil if none. Call with s.mu held.
func (s *server) newerInstaller() *installerUpdate {
	p := s.catalog.InstallerTagPrefix
	if p == "" {
		return nil
	}
	var u *installerUpdate
	best := Version
	for _, r := range s.releases {
		v := strings.TrimPrefix(r.Tag, p)
		if !strings.HasPrefix(r.Tag, p) || r.Draft || r.Prerelease || isTest(v) || verParts(v) == nil || !verLess(best, v) {
			continue
		}
		best = v
		u = &installerUpdate{Version: v, URL: r.HTMLURL, Notes: strings.TrimSpace(r.Body)}
		for _, a := range r.Assets {
			n := strings.ToLower(a.Name)
			if strings.HasSuffix(n, ".zip") || strings.HasSuffix(n, ".exe") {
				u.asset = a
				break
			}
		}
	}
	return u
}

// installerExe checks a downloaded asset and returns the exe in it.
func installerExe(a Asset, b []byte) ([]byte, error) {
	want, ok := strings.CutPrefix(a.Digest, "sha256:")
	if !ok || len(want) != 64 {
		return nil, errors.New("GitHub에 이 파일의 SHA-256이 없어 확인할 수 없음")
	}
	sum := sha256.Sum256(b)
	if int64(len(b)) != a.Size || !strings.EqualFold(want, hex.EncodeToString(sum[:])) {
		return nil, errors.New("내려받은 파일이 GitHub의 SHA-256과 맞지 않음")
	}
	if strings.HasSuffix(strings.ToLower(a.Name), ".zip") {
		zr, err := zip.NewReader(bytes.NewReader(b), int64(len(b)))
		if err != nil {
			return nil, err
		}
		b = nil
		for _, f := range zr.File {
			if strings.EqualFold(filepath.Base(f.Name), "NBTevo-Installer.exe") {
				rc, err := f.Open()
				if err != nil {
					return nil, err
				}
				b, err = io.ReadAll(io.LimitReader(rc, 200<<20))
				rc.Close()
				if err != nil {
					return nil, err
				}
			}
		}
	}
	magic := "MZ"
	if runtime.GOOS != "windows" {
		magic = "\x7fELF"
	}
	if !bytes.HasPrefix(b, []byte(magic)) {
		return nil, errors.New("릴리즈 파일 안에 NBTevo-Installer.exe가 없음")
	}
	return b, nil
}

// swapExe puts data in place of exe; the running file is kept as exe.old. undo brings it back.
func swapExe(exe string, data []byte) (undo func() error, err error) {
	next, old := exe+".new", exe+".old"
	if err := os.WriteFile(next, data, 0o755); err != nil {
		return nil, fmt.Errorf("이 폴더에 쓸 수 없음: %v", err)
	}
	if back, err := os.ReadFile(next); err != nil || !bytes.Equal(back, data) {
		os.Remove(next)
		return nil, errors.New("저장한 파일이 내려받은 것과 다름 (백신이 막았는지 확인하세요)")
	}
	os.Remove(old)
	if err := os.Rename(exe, old); err != nil {
		os.Remove(next)
		return nil, fmt.Errorf("실행 중인 파일의 이름을 바꿀 수 없음: %v", err)
	}
	undo = func() error {
		os.Remove(exe)
		return os.Rename(old, exe)
	}
	if err := os.Rename(next, exe); err != nil {
		os.Remove(next)
		if e := undo(); e != nil {
			return nil, fmt.Errorf("%v; 이전 파일은 %s 에 있음", err, old)
		}
		return nil, err
	}
	return undo, nil
}

// cleanOldExe removes the previous version's file once that program has ended.
func cleanOldExe() {
	exe, err := os.Executable()
	if err != nil {
		return
	}
	for i := 0; i < 60; i++ {
		if err := os.Remove(exe + ".old"); err == nil || os.IsNotExist(err) {
			return
		}
		time.Sleep(2 * time.Second)
	}
}

func (s *server) selfUpdate() error {
	s.mu.Lock()
	u := s.newerInstaller()
	s.mu.Unlock()
	if u == nil {
		return errors.New("새 버전이 없음")
	}
	if u.asset.URL == "" || !strings.HasPrefix(u.asset.URL, releaseDownload) {
		return errors.New("릴리즈에 받을 파일이 없음 — [릴리즈 페이지]에서 직접 받으세요")
	}
	exe, err := os.Executable()
	if err != nil {
		return err
	}
	if strings.HasPrefix(strings.ToLower(exe), strings.ToLower(filepath.Clean(os.TempDir()))+string(filepath.Separator)) {
		return errors.New("압축을 풀지 않고 zip 안에서 바로 실행한 것 같음 — 압축을 푼 폴더에서 실행한 뒤 다시 하세요")
	}
	s.info("── 인스톨러 v%s → v%s ──", Version, u.Version)
	s.info("1/3 내려받는 중: %s (%d KB)", u.asset.Name, u.asset.Size/1024)
	b, err := get(u.asset.URL)
	if err != nil {
		return fmt.Errorf("내려받기 실패: %v", err)
	}
	data, err := installerExe(u.asset, b)
	if err != nil {
		return err
	}
	s.info("2/3 SHA-256 확인됨, 파일 교체: %s", exe)
	undo, err := swapExe(exe, data)
	if err != nil {
		return err
	}
	s.info("3/3 새 버전으로 다시 시작 (화면은 저절로 바뀝니다)")
	time.Sleep(1500 * time.Millisecond) // the page reads the log once more
	if err := s.handover(exe, u.Version); err != nil {
		if e := undo(); e != nil {
			return fmt.Errorf("새 버전이 시작되지 않음 (%v), 이전 파일을 되돌리지 못함: %s.old (%v)", err, exe, e)
		}
		return fmt.Errorf("새 버전이 시작되지 않아 v%s로 되돌림: %v", Version, err)
	}
	s.hu.Close()
	os.Exit(0)
	return nil
}

// handover frees the page's address, starts exe on it and waits for its answer. On an error this program serves the page again.
func (s *server) handover(exe, version string) error {
	s.web.Close()
	cmd := exec.Command(exe, "-listen", s.addr, "-no-browser") // these two flags must stay in every later version
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	err := cmd.Start()
	if err == nil {
		ended := make(chan error, 1)
		go func() { ended <- cmd.Wait() }()
		if err = waitVersion(s.addr, version, ended, 2*time.Minute); err == nil {
			return nil
		}
		cmd.Process.Kill()
		select {
		case <-ended:
		case <-time.After(5 * time.Second):
		}
	}
	var ln net.Listener
	var lerr error
	for i := 0; i < 20; i++ {
		if ln, lerr = net.Listen("tcp", s.addr); lerr == nil {
			s.serve(ln)
			return err
		}
		time.Sleep(500 * time.Millisecond)
	}
	return fmt.Errorf("%v; %v", err, lerr)
}

func waitVersion(addr, version string, ended <-chan error, limit time.Duration) error {
	c := &http.Client{Timeout: 3 * time.Second}
	for end := time.Now().Add(limit); time.Now().Before(end); {
		select {
		case e := <-ended:
			ended = nil
			return fmt.Errorf("바로 끝남 (%v)", e)
		case <-time.After(500 * time.Millisecond):
		}
		req, _ := http.NewRequest("GET", "http://"+addr+"/api/state", nil)
		req.Header.Set("X-Installer", "1")
		resp, err := c.Do(req)
		if err != nil {
			continue
		}
		var st struct {
			Version string `json:"version"`
		}
		json.NewDecoder(resp.Body).Decode(&st)
		resp.Body.Close()
		if st.Version == version {
			return nil
		}
		return fmt.Errorf("버전이 %q로 나옴", st.Version)
	}
	return errors.New("응답이 없음")
}

// serve runs the page on ln in the background.
func (s *server) serve(ln net.Listener) {
	s.web = &http.Server{Handler: s.routes()}
	s.addr = ln.Addr().String()
	go s.web.Serve(ln)
}
