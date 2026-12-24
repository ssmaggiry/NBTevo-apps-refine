package main

// NBTevo Apps Installer: a local web page (http://127.0.0.1:<port>) opened in the browser, this program does the work.

import (
	"embed"
	"encoding/base64"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"io/fs"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

var Version = "1.4.0" // the installer's own version (release tag installer-v<version>)

// Label follows the version on the screen only ("1.4.0_Test"); tags, file names and every version comparison use Version alone.
// "sh build.sh release" sets the release label.
var Label = "_Test"

//go:embed web
var webFS embed.FS

var kst = time.FixedZone("KST", 9*3600)

type logLine struct {
	T   string `json:"t"`
	Msg string `json:"msg"`
	Lvl string `json:"lvl"` // "", "ok", "err"
}

type server struct {
	hu HU

	web  *http.Server // the page (selfupdate.go hands its address over)
	addr string

	mu         sync.Mutex
	busy       string // name of the running job
	log        []logLine
	needPw     bool
	host       string
	lastPing   time.Time
	catalog    Catalog
	releases   []Release
	online     bool
	relErr     string
	installed  map[string]string   // app id -> version on the head unit ("" = not installed)
	present    map[string][]string // app id -> its "replaces" folders that are on the head unit
	savedPw    map[string]string   // host -> protected password, base64
	devToken   string              // private repository token (in memory; on disk only protected)
	devRepo    string
	devSaved   string // protected token, base64
	dev        devListing
	repoDirs   map[string][]devFile // app id -> releases/<app>/ files of the public repository
	drives     []Drive
	bk         backupState             // 1.4.0: head unit backup tab
	plans      map[string]*restorePlan // restore plans for s.bk.Plan ("full", "pair")
	appBackups []backupGroup           // 1.4.0: PluginBackups (appbackups.go)
	huUSB      string                  // the USB stick in the head unit when it was last read, "" = none
	vinHash    string                  // hash of the connected car's VIN (backup.go), "" = unknown
}

type config struct {
	Passwords map[string]string
	DevToken  string `json:",omitempty"` // protected (DPAPI), base64
	DevRepo   string `json:",omitempty"`
}

func (s *server) logf(lvl, format string, a ...any) {
	msg := fmt.Sprintf(format, a...)
	fmt.Println(msg)
	s.mu.Lock()
	s.log = append(s.log, logLine{T: time.Now().In(kst).Format("15:04:05"), Msg: msg, Lvl: lvl})
	if len(s.log) > 500 {
		s.log = s.log[len(s.log)-500:]
	}
	s.mu.Unlock()
}
func (s *server) info(f string, a ...any) { s.logf("", f, a...) }

// ---- saved passwords ----

func cfgPath() string { return filepath.Join(dataDir(), "config.json") }

func (s *server) loadCfg() {
	s.savedPw = map[string]string{}
	b, err := os.ReadFile(cfgPath())
	if err == nil {
		var c config
		if json.Unmarshal(b, &c) == nil {
			if c.Passwords != nil {
				s.savedPw = c.Passwords
			}
			s.devRepo, s.devSaved = c.DevRepo, c.DevToken
			if raw, err := base64.StdEncoding.DecodeString(c.DevToken); err == nil && len(raw) > 0 {
				if t, err := unprotect(raw); err == nil {
					s.devToken = string(t)
				}
			}
		}
	}
}

// writeCfg: call with s.mu held
func (s *server) writeCfg() {
	b, _ := json.MarshalIndent(config{Passwords: s.savedPw, DevToken: s.devSaved, DevRepo: s.devRepo}, "", "  ")
	os.WriteFile(cfgPath(), b, 0o600)
}

func (s *server) savePw(host, pw string) {
	enc, err := protect([]byte(pw))
	if err != nil {
		return
	}
	s.mu.Lock()
	s.savedPw[host] = base64.StdEncoding.EncodeToString(enc)
	s.writeCfg()
	s.mu.Unlock()
}

func (s *server) savedFor(host string) string {
	s.mu.Lock()
	e := s.savedPw[host]
	s.mu.Unlock()
	raw, err := base64.StdEncoding.DecodeString(e)
	if err != nil || len(raw) == 0 {
		return ""
	}
	pw, err := unprotect(raw)
	if err != nil {
		return ""
	}
	return string(pw)
}

// ---- jobs: one at a time, in the background; the page polls /api/state ----

func (s *server) start(name string, fn func() error) error {
	s.mu.Lock()
	if s.busy != "" {
		s.mu.Unlock()
		return fmt.Errorf("다른 작업(%s)이 진행 중입니다", s.busy)
	}
	s.busy = name
	s.mu.Unlock()
	go func() {
		defer func() {
			if r := recover(); r != nil {
				s.logf("err", "내부 오류: %v", r)
			}
			s.mu.Lock()
			s.busy = ""
			s.mu.Unlock()
		}()
		if err := fn(); err != nil {
			s.logf("err", "%s 실패: %v", name, err)
		}
	}()
	return nil
}

func (s *server) refreshReleases(force bool) {
	c, online := loadCatalog()
	rels, relOnline, err := loadReleases()
	s.mu.Lock()
	tok, repoName := s.devToken, s.devRepo
	s.mu.Unlock()
	dev := loadDev(repoName, tok)
	repoDirs := loadRepoFolders(c.Apps, force)
	drives := usbDrives()
	s.mu.Lock()
	s.dev, s.drives, s.repoDirs = dev, drives, repoDirs
	s.catalog = c
	if err == nil {
		s.releases = rels
		s.relErr = ""
	} else if s.releases == nil {
		s.relErr = err.Error()
	}
	_ = online
	s.online = relOnline
	s.mu.Unlock()
}

func (s *server) readInstalled() {
	m := map[string]string{}
	pr := map[string][]string{}
	s.mu.Lock()
	apps := append([]App(nil), s.catalog.Apps...)
	s.mu.Unlock()
	for _, a := range apps {
		for _, r := range a.Replaces {
			if safeName.MatchString(r) && s.hu.DirExists(a.PluginsDir+"/"+r) {
				pr[a.ID] = append(pr[a.ID], r)
			}
		}
		dir := a.installedDir()
		if !s.hu.DirExists(dir) {
			m[a.ID] = ""
			continue
		}
		v := s.installedVersion(a)
		if v == "" {
			v = "?"
		}
		m[a.ID] = v
	}
	usb, _ := s.findUSB()
	bk := s.readAppBackups(apps, m, usb)
	s.mu.Lock()
	s.installed, s.present, s.appBackups, s.huUSB = m, pr, bk, usb
	s.mu.Unlock()
}

func (s *server) findVersion(a App, key string) (AppVersion, error) {
	s.mu.Lock()
	vs := versionsOf(a, s.releases, s.dev, s.repoDirs[a.ID])
	s.mu.Unlock()
	for _, v := range vs {
		if v.Key == key {
			return v, nil
		}
	}
	return AppVersion{}, errors.New("고른 버전을 목록에서 찾지 못함 — [새로고침] 후 다시 고르세요")
}

func (s *server) fetch(av AppVersion) ([]byte, error) {
	s.mu.Lock()
	tok := s.devToken
	s.mu.Unlock()
	return download(av, tok, s.info)
}

func (s *server) appByID(id string) (App, bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	for _, a := range s.catalog.Apps {
		if a.ID == id {
			return a, true
		}
	}
	return App{}, false
}

// ---- install / uninstall ----

// wantUSB: the user was told that the old folder goes to the USB stick in the head unit (usbkeep.go)
func (s *server) install(a App, p *Package, tidy, wantUSB bool) error {
	h := &s.hu
	ts := time.Now().In(kst).Format("20060102-150405")
	bdir := a.backupDir()
	stage := bdir + "/.installer-stage"
	for _, d := range []string{a.PluginsDir, bdir} {
		if !safePath(d) {
			return fmt.Errorf("허용되지 않는 경로: %s", d)
		}
	}
	if !h.DirExists(a.PluginsDir) {
		return fmt.Errorf("헤드유닛에 %s 폴더가 없음 — 이 앱을 설치할 수 있는 헤드유닛인지 확인하세요", a.PluginsDir)
	}
	if err := s.checkUSB(wantUSB); err != nil {
		return err
	}
	s.info("1/4 준비: 임시 폴더 %s", stage)
	if err := h.ok(`mkdir -p "` + bdir + `" && rm -rf "` + stage + `" && mkdir -p "` + stage + `"`); err != nil {
		return fmt.Errorf("임시 폴더를 만들 수 없음: %v", err)
	}
	s.info("2/4 파일 올리기 (%d개, 올린 뒤 한 번 더 읽어 비교)", len(p.Files))
	made := map[string]bool{}
	for _, f := range p.Files {
		dst := stage + "/" + f.Rel
		dir := dst[:strings.LastIndex(dst, "/")]
		if !made[dir] {
			if err := h.ok(`mkdir -p "` + dir + `"`); err != nil {
				return err
			}
			made[dir] = true
		}
		if err := h.Upload(dst, f.Data, f.Exec); err != nil {
			h.ok(`rm -rf "` + stage + `"`)
			return err
		}
		s.info("   %s (%d KB)", f.Rel, (len(f.Data)+1023)/1024)
	}
	if a.KeepExtra {
		for _, pl := range a.Plugins {
			cur := a.PluginsDir + "/" + pl
			if h.DirExists(cur) {
				h.ok(`cd "` + cur + `" && for f in *; do if [ -f "$f" ] && [ ! -e "` + stage + `/` + pl + `/$f" ]; then cp -p "$f" "` + stage + `/` + pl + `/"; fi; done; true`)
			}
		}
	}
	s.info("3/4 교체: 끝날 때까지 기존 폴더는 %s 에 둠", bdir)
	type done struct{ pl, bak string }
	var swapped []done
	undo := func() {
		for i := len(swapped) - 1; i >= 0; i-- {
			d := swapped[i]
			cur := a.PluginsDir + "/" + d.pl
			if d.bak != "" {
				h.ok(`rm -rf "` + cur + `" && mv "` + d.bak + `" "` + cur + `"`)
			} else {
				h.ok(`rm -rf "` + cur + `"`)
			}
		}
	}
	for _, pl := range a.Plugins {
		cur := a.PluginsDir + "/" + pl
		bak := ""
		if h.DirExists(cur) {
			bak = bdir + "/" + pl + "-" + ts
		}
		script := `if mv "` + stage + `/` + pl + `" "` + cur + `"; then echo __OK__; else echo __FAIL__; fi`
		if bak != "" {
			script = `mv "` + cur + `" "` + bak + `" || { echo __FAIL__; exit 0; }; if mv "` + stage + `/` + pl + `" "` + cur + `"; then echo __OK__; else mv "` + bak + `" "` + cur + `"; echo __FAIL__; fi`
		}
		out, err := h.sh(script, nil)
		if !strings.Contains(out, "__OK__") {
			undo()
			h.ok(`rm -rf "` + stage + `"`)
			return fmt.Errorf("%s 폴더 교체 실패 (원래대로 되돌림) %v", pl, err)
		}
		swapped = append(swapped, done{pl, bak})
		if bak != "" {
			s.info("   이전 %s → %s", pl, bak)
		}
	}
	h.ok(`rm -rf "` + stage + `"`)
	got := h.ReadVersion(a.PluginsDir + "/" + a.Plugins[0])
	s.info("4/4 확인: 설치된 버전 %s", got)
	if p.Version != "" && got != p.Version {
		return fmt.Errorf("설치 후 버전이 %q로 읽힘 (기대: %s)", got, p.Version)
	}
	var old []string
	for _, d := range swapped {
		if d.bak != "" {
			old = append(old, d.bak)
		}
	}
	if tidy {
		for _, r := range a.Replaces {
			cur := a.PluginsDir + "/" + r
			if !safeName.MatchString(r) || !h.DirExists(cur) {
				continue
			}
			bak := bdir + "/" + r + "-" + ts + "-replaced"
			if err := h.ok(`mv "` + cur + `" "` + bak + `"`); err != nil {
				s.logf("err", "%s 정리 실패 (그대로 둠): %v", r, err)
				continue
			}
			s.info("%s 정리: %s → %s", r, cur, bak)
			old = append(old, bak)
		}
	}
	s.putAway(old, wantUSB)
	s.readInstalled()
	s.logf("ok", "%s v%s 설치 완료 — [헤드유닛 재시작]을 눌러야 적용됩니다", a.Name, got)
	return nil
}

func (s *server) uninstall(a App, restore, wantUSB bool) error {
	h := &s.hu
	if !a.canRemove() {
		return fmt.Errorf("%s 은(는) 인스톨러에서 제거할 수 없음", a.Name)
	}
	ts := time.Now().In(kst).Format("20060102-150405")
	bdir := a.backupDir()
	if err := s.checkUSB(wantUSB); err != nil {
		return err
	}
	var old []string
	for _, pl := range a.Plugins {
		cur := a.PluginsDir + "/" + pl
		if !h.DirExists(cur) {
			continue
		}
		bak := bdir + "/" + pl + "-" + ts + "-removed"
		if err := h.ok(`mkdir -p "` + bdir + `" && mv "` + cur + `" "` + bak + `"`); err != nil {
			s.readInstalled()
			return fmt.Errorf("%s 제거 실패: %v", pl, err)
		}
		s.info("제거: %s", cur)
		old = append(old, bak)
	}
	n := len(old)
	if restore && n > 0 {
		s.readInstalled() // the backups, on the head unit and on the stick
		for _, r := range a.Replaces {
			cur := a.PluginsDir + "/" + r
			if !safeName.MatchString(r) || h.DirExists(cur) {
				continue
			}
			g, b := s.newestBackup(r)
			if b == nil {
				s.logf("err", "%s: 보관된 폴더가 없어 되살리지 못함", r)
				continue
			}
			if err := s.restoreAppBackup(g, b, wantUSB); err != nil {
				s.logf("err", "%v", err)
			}
		}
	}
	s.putAway(old, wantUSB)
	s.readInstalled()
	if n == 0 {
		s.logf("ok", "%s: 설치되어 있지 않음", a.Name)
		return nil
	}
	s.logf("ok", "%s 제거 완료 — [헤드유닛 재시작]을 눌러야 메뉴에서 사라집니다", a.Name)
	return nil
}

// ---- HTTP ----

func writeJSON(w http.ResponseWriter, v any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.Header().Set("Cache-Control", "no-store")
	json.NewEncoder(w).Encode(v)
}

func httpErr(w http.ResponseWriter, err error) {
	w.WriteHeader(400)
	writeJSON(w, map[string]string{"error": err.Error()})
}

type appView struct {
	ID        string       `json:"id"`
	Name      string       `json:"name"`
	Note      string       `json:"note"`
	Installed *string      `json:"installed"` // null = unknown (not connected)
	Versions  []AppVersion `json:"versions"`
	External  bool         `json:"external"`
	UsbOnly   bool         `json:"usbOnly"`
	Script    bool         `json:"scriptInstall"` // 1.2.0: installed over SSH by the app's own script (CPA Refine)
	Removable bool         `json:"removable"`
	Warn      string       `json:"warn"`
	Replaces  []string     `json:"replaces"` // its "replaces" folders on the head unit now
	Plugins   []string     `json:"plugins"`
	All       []string     `json:"allReplaces"`
	About     []string     `json:"about"`    // 1.3.0
	Footnote  string       `json:"footnote"` // 1.3.0
	Special   string       `json:"special"`  // 1.3.0
	Previews  []string     `json:"previews"` // 1.3.0: local URLs (/preview/<app>/<n>)
}

func (s *server) state() map[string]any {
	s.mu.Lock()
	defer s.mu.Unlock()
	var apps []appView
	devOn := s.devToken != "" && s.devRepo != ""
	for _, a := range s.catalog.Apps {
		if a.DevOnly && !devOn {
			continue
		}
		v := appView{ID: a.ID, Name: a.Name, Note: a.Note, Versions: versionsOf(a, s.releases, s.dev, s.repoDirs[a.ID]),
			External: a.External, UsbOnly: a.UsbOnly, Script: a.scriptInstall(), Removable: a.canRemove(), Warn: a.Warn,
			Replaces: s.present[a.ID], Plugins: a.Plugins, All: a.Replaces,
			About: a.About, Footnote: a.Footnote, Special: a.Special, Previews: previewURLs(a)}
		if s.installed != nil {
			iv := s.installed[a.ID]
			v.Installed = &iv
		}
		apps = append(apps, v)
	}
	connected := s.hu.Connected()
	node := ""
	if connected {
		node = s.hu.node
	}
	return map[string]any{
		"version": Version, "label": Label, "busy": s.busy, "log": s.log, "connected": connected, "node": node,
		"via": strings.TrimSpace(s.hu.on), "host": s.host, "needPassword": s.needPw, "apps": apps, "appBackups": s.appBackups, "huUsb": s.huUSB != "",
		"online": s.online, "releaseError": s.relErr, "update": s.newerInstaller(),
		"dev":    map[string]any{"on": devOn, "repo": s.devRepo, "err": s.dev.Err, "files": len(s.dev.Files), "builds": len(s.dev.Artifacts)},
		"drives": s.drives, "saveRoot": saveRoot(), "backup": s.backupView(),
	}
}

func (s *server) routes() http.Handler {
	mux := http.NewServeMux()
	sub, _ := fs.Sub(webFS, "web")
	files := http.FileServer(http.FS(sub))
	mux.HandleFunc("/", func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Cache-Control", "no-store") // the next version's page must not come from the browser's cache
		files.ServeHTTP(w, r)
	})
	mux.HandleFunc("/preview/", s.servePreview) // <img> cannot send X-Installer; read-only, pictures listed in apps.json only

	mux.HandleFunc("/api/state", func(w http.ResponseWriter, r *http.Request) {
		s.mu.Lock()
		s.lastPing = time.Now()
		s.mu.Unlock()
		writeJSON(w, s.state())
	})

	mux.HandleFunc("/api/refresh", func(w http.ResponseWriter, r *http.Request) {
		err := s.start("목록 새로고침", func() error {
			s.refreshReleases(true)
			if s.hu.Connected() {
				s.readInstalled()
			}
			s.info("앱 목록을 새로 읽음")
			return nil
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/connect", func(w http.ResponseWriter, r *http.Request) {
		var req struct {
			Host     string `json:"host"`
			Password string `json:"password"`
		}
		json.NewDecoder(r.Body).Decode(&req)
		host := strings.TrimSpace(req.Host)
		if host == "" {
			host = "169.254.199.99"
		}
		err := s.start("연결", func() error {
			s.mu.Lock()
			s.host, s.installed = host, nil
			s.bk, s.plans, s.vinHash, s.appBackups = backupState{}, nil, "", nil
			s.mu.Unlock()
			var pws []string
			if req.Password != "" {
				pws = []string{req.Password}
				s.info("%s 에 입력한 비밀번호로 연결 중…", host)
			} else {
				if sp := s.savedFor(host); sp != "" && sp != defaultPassword {
					pws = append(pws, sp)
				}
				pws = append(pws, defaultPassword)
				s.info("%s 에 연결 중… (비밀번호 자동 입력)", host)
			}
			used, err := s.hu.Connect(host, pws, s.info)
			if err == errAuth {
				s.mu.Lock()
				s.needPw = true
				s.mu.Unlock()
				return errors.New("비밀번호가 맞지 않음 — 비밀번호를 직접 입력하세요")
			}
			if err != nil {
				var ne net.Error
				if errors.As(err, &ne) || strings.Contains(err.Error(), "refused") || strings.Contains(err.Error(), "unreachable") {
					return fmt.Errorf("%v\n→ ENET 케이블 연결, 시동(점화) ON, Bavarian SSH로 SSH를 열었는지 확인하세요", err)
				}
				return err
			}
			s.mu.Lock()
			s.needPw = false
			s.mu.Unlock()
			if used != defaultPassword {
				s.savePw(host, used)
			}
			if s.hu.on != "" {
				s.info("접속 위치: %s → 앱이 있는 hu-omap 쪽으로 명령을 보냄 (on -f hu-omap)", s.hu.node)
			} else {
				s.info("접속 위치: %s (앱이 있는 쪽, 그대로 사용)", s.hu.node)
			}
			s.readInstalled()
			s.logf("ok", "헤드유닛 연결됨")
			return nil
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/disconnect", func(w http.ResponseWriter, r *http.Request) {
		s.hu.Close()
		s.mu.Lock()
		s.installed = nil
		s.bk, s.plans, s.vinHash, s.appBackups = backupState{}, nil, "", nil
		s.mu.Unlock()
		s.info("연결을 끊음")
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/install", func(w http.ResponseWriter, r *http.Request) {
		var req struct {
			App, Key  string
			Tidy, USB bool
		}
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		if (a.UsbOnly && !a.scriptInstall()) || a.External {
			httpErr(w, fmt.Errorf("%s 은(는) 인스톨러로 설치하지 않음 — [USB에 저장] 후 차에서 설치하세요", a.Name))
			return
		}
		err := s.start("설치", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			av, err := s.findVersion(a, req.Key)
			if err != nil {
				return err
			}
			s.info("── %s v%s (%s) 설치 시작 ──", a.Name, av.Version, av.Label)
			zb, err := s.fetch(av)
			if err != nil {
				return err
			}
			p, err := openPackage(a, zb)
			if err != nil {
				return err
			}
			s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
			if a.scriptInstall() {
				return s.installScript(a, p)
			}
			return s.install(a, p, req.Tidy, req.USB)
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/install-zip", func(w http.ResponseWriter, r *http.Request) {
		zb, err := io.ReadAll(io.LimitReader(r.Body, 200<<20))
		if err != nil {
			httpErr(w, err)
			return
		}
		name, wantUSB := r.URL.Query().Get("name"), r.URL.Query().Get("usb") == "1"
		err = s.start("zip 설치", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			s.mu.Lock()
			c := s.catalog
			s.mu.Unlock()
			a, p, err := matchApp(c, zb)
			if err != nil {
				return fmt.Errorf("%s: %v", name, err)
			}
			if a.UsbOnly && !a.scriptInstall() {
				return fmt.Errorf("%s: %s 은(는) 인스톨러로 설치하지 않음 — 압축을 풀어 USB에 넣고 차에서 설치하세요", name, a.Name)
			}
			s.info("── %s: %s v%s 설치 시작 ──", name, a.Name, p.Version)
			s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
			if a.scriptInstall() {
				return s.installScript(*a, p)
			}
			return s.install(*a, p, false, wantUSB)
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/save", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ App, Key, Target, Drive string }
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		name := map[bool]string{true: "USB에 저장", false: "PC에 저장"}[req.Target == "usb"]
		err := s.start(name, func() error {
			av, err := s.findVersion(a, req.Key)
			if err != nil {
				return err
			}
			root, flat := saveRoot(), false
			if req.Target == "usb" {
				s.mu.Lock()
				var d *Drive
				for i := range s.drives {
					if s.drives[i].Root == req.Drive {
						d = &s.drives[i]
					}
				}
				s.mu.Unlock()
				if d == nil {
					return errNoUSB
				}
				root, flat = d.Root, a.UsbRoot
				if !d.OK {
					s.logf("err", "주의: %s 는 %s 형식 — 차는 FAT32·exFAT만 읽습니다", d.Root, d.FS)
				}
			}
			s.info("── %s v%s (%s) %s ──", a.Name, av.Version, av.Label, name)
			zb, err := s.fetch(av)
			if err != nil {
				return err
			}
			p, err := openPackage(a, zb)
			if err != nil {
				return err
			}
			s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
			folder := av.FileName
			if a.UsbName != "" {
				folder = strings.ReplaceAll(a.UsbName, "{version}", av.Version)
			}
			dir, err := saveVersion(a, folder, zb, root, flat)
			if err != nil {
				return err
			}
			s.info("%d개 파일을 쓰고 다시 읽어 비교함", len(p.Files))
			if req.Target == "usb" {
				where := "USB 맨 위"
				if !flat {
					where = "USB의 " + folder + " 폴더"
				}
				s.logf("ok", "%s에 저장 완료 (%s) — USB를 안전하게 제거한 뒤 차에 꽂고, 앱의 OPTIONS > 설정 > USB에서 업데이트 설치", where, dir)
				if a.UsbHint != "" {
					s.logf("ok", "%s", a.UsbHint)
				}
			} else {
				s.logf("ok", "저장 완료: %s — 이 폴더를 그대로 USB에 복사하면 USB 업데이트용입니다", dir)
				openBrowser(dir)
			}
			return nil
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/drives", func(w http.ResponseWriter, r *http.Request) {
		d := usbDrives()
		s.mu.Lock()
		s.drives = d
		s.mu.Unlock()
		writeJSON(w, map[string]any{"drives": d})
	})

	mux.HandleFunc("/api/dev", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ Token, Repo string }
		json.NewDecoder(r.Body).Decode(&req)
		err := s.start("개발 저장소 설정", func() error {
			tok, repoName := strings.TrimSpace(req.Token), strings.Trim(strings.TrimSpace(req.Repo), "/")
			repoName = strings.TrimPrefix(repoName, "https://github.com/")
			if tok == "" {
				s.mu.Lock()
				tok = s.devToken
				s.mu.Unlock()
			}
			if tok == "" {
				return errors.New("토큰을 입력하세요")
			}
			if repoName == "" {
				s.info("토큰으로 개발 저장소를 찾는 중…")
				found, err := findDevRepo(tok)
				if err != nil {
					return err
				}
				repoName = found
			}
			d := loadDev(repoName, tok)
			if d.Files == nil && d.Err != "" {
				return errors.New(d.Err)
			}
			enc, perr := protect([]byte(tok))
			s.mu.Lock()
			s.devToken, s.devRepo, s.dev = tok, repoName, d
			if perr == nil {
				s.devSaved = base64.StdEncoding.EncodeToString(enc)
			}
			s.writeCfg()
			s.mu.Unlock()
			if d.Err != "" {
				s.logf("err", "%s", d.Err)
			}
			s.logf("ok", "개발 저장소 %s 연결됨 — 확인된 zip %d개, 빌드 %d개", repoName, len(d.Files), len(d.Artifacts))
			return nil
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/dev-clear", func(w http.ResponseWriter, r *http.Request) {
		s.mu.Lock()
		s.devToken, s.devRepo, s.devSaved, s.dev = "", "", "", devListing{}
		s.writeCfg()
		s.mu.Unlock()
		s.info("개발 저장소 토큰을 이 PC에서 지움")
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/openfolder", func(w http.ResponseWriter, r *http.Request) {
		os.MkdirAll(saveRoot(), 0o755)
		openBrowser(saveRoot())
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/uninstall", func(w http.ResponseWriter, r *http.Request) {
		var req struct {
			App        string
			Restore    bool
			USB        bool
			KeepConfig bool // CPA Refine: leave its settings folder
		}
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		if !a.canRemove() {
			httpErr(w, fmt.Errorf("%s 은(는) 인스톨러에서 제거할 수 없음", a.Name))
			return
		}
		err := s.start("제거", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			s.info("── %s 제거 ──", a.Name)
			if a.scriptInstall() {
				return s.uninstallScript(a, req.KeepConfig)
			}
			return s.uninstall(a, req.Restore, req.USB)
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	// asked by the page right before a question that says where the old folder goes
	mux.HandleFunc("/api/hu-usb", func(w http.ResponseWriter, r *http.Request) {
		if !s.hu.Connected() {
			httpErr(w, errors.New("먼저 헤드유닛에 연결하세요"))
			return
		}
		usb, err := s.findUSB()
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"usb": usb != ""})
	})

	mux.HandleFunc("/api/app-backup", func(w http.ResponseWriter, r *http.Request) {
		var req struct {
			Do, App, ID string
			USB         bool
		}
		json.NewDecoder(r.Body).Decode(&req)
		name := map[string]string{"restore": "백업 되살리기", "delete": "백업 삭제", "tidy": "백업 정리", "refresh": "백업 다시 읽기"}[req.Do]
		if name == "" {
			httpErr(w, errors.New("알 수 없는 작업"))
			return
		}
		if err := s.start(name, func() error { return s.appBackupJob(req.Do, req.App, req.ID, req.USB) }); err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/purge", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ App string }
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		if err := s.start("백업 지우기", func() error { return s.purgeBackups(a) }); err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/reboot", func(w http.ResponseWriter, r *http.Request) {
		err := s.start("재시작", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			s.info("헤드유닛 재시작 명령 보냄 (OnOffDSICommander appreset)")
			if err := s.hu.Reboot(); err != nil {
				return err
			}
			s.mu.Lock()
			s.installed = nil
			s.mu.Unlock()
			s.logf("ok", "재시작 중 — 연결이 끊깁니다. 다시 쓰려면 Bavarian SSH로 SSH를 다시 연 뒤 [연결]")
			return nil
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/open", func(w http.ResponseWriter, r *http.Request) {
		u := r.URL.Query().Get("url")
		if strings.HasPrefix(u, "https://github.com/"+repo) {
			openBrowser(u)
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	// 1.4.0: head unit backup (backup.go). Every action is a job; results come back in /api/state "backup".
	mux.HandleFunc("/api/backup", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ Do, Label, A, B, Name, Mode, Apps, Confirm string }
		json.NewDecoder(r.Body).Decode(&req)
		s.mu.Lock()
		devOn := s.devToken != "" && s.devRepo != ""
		s.mu.Unlock()
		restoreOnly := map[string]bool{"preview": true, "restore": true, "plan": true}
		if restoreOnly[req.Do] && !devOn {
			httpErr(w, errors.New("복원은 아직 개발 저장소를 켠 경우에만 쓸 수 있음"))
			return
		}
		if (req.Do == "restore" || req.Do == "emptytrash") && req.Confirm != "yes" {
			httpErr(w, errors.New("yes 를 입력해야 진행합니다"))
			return
		}
		if req.Do == "plan" {
			p, err := s.planReport(req.Mode, req.Apps)
			if err != nil {
				httpErr(w, err)
				return
			}
			openBrowser(p)
			writeJSON(w, map[string]string{"path": p})
			return
		}
		jobs := map[string]struct {
			name string
			fn   func() error
		}{
			"read":       {"USB 백업 목록 읽기", s.backupRead},
			"backup":     {"헤드유닛 백업", func() error { return s.backupRun(req.Label) }},
			"compare":    {"두 백업 비교", func() error { return s.backupCompare(req.A, req.B) }},
			"preview":    {"복원 준비", func() error { return s.restorePreview(req.Name) }},
			"restore":    {"복원", func() error { return s.restoreRun(req.Mode, req.Apps) }},
			"recheck":    {"복원 재확인", s.restoreRecheck},
			"emptytrash": {"USB 휴지통 비우기", s.emptyTrash},
		}
		j, ok := jobs[req.Do]
		if !ok {
			httpErr(w, errors.New("알 수 없는 작업"))
			return
		}
		if err := s.start(j.name, j.fn); err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/self-update", func(w http.ResponseWriter, r *http.Request) {
		if err := s.start("인스톨러 업데이트", s.selfUpdate); err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/quit", func(w http.ResponseWriter, r *http.Request) {
		writeJSON(w, map[string]bool{"ok": true})
		go func() { time.Sleep(300 * time.Millisecond); s.hu.Close(); os.Exit(0) }()
	})

	// only this page may call the API (no other site in the browser)
	return http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if strings.HasPrefix(r.URL.Path, "/api/") {
			if r.Header.Get("X-Installer") != "1" {
				w.WriteHeader(403)
				return
			}
		}
		mux.ServeHTTP(w, r)
	})
}

func main() {
	addr := flag.String("listen", "127.0.0.1:0", "address of the local page")
	noBrowser := flag.Bool("no-browser", false, "do not open the browser")
	flag.Parse()

	fmt.Printf("NBTevo Apps Installer v%s%s\n", Version, Label)
	s := &server{}
	go cleanOldExe()
	s.loadCfg()
	s.refreshReleases(false)
	if s.online {
		s.info("앱 목록과 릴리즈를 GitHub에서 읽음")
	} else {
		s.info("인터넷에 연결되지 않아 마지막으로 받아 둔 목록을 씀 (zip 파일을 직접 선택해 설치할 수도 있음)")
	}

	ln, err := net.Listen("tcp", *addr)
	if err != nil {
		fmt.Println("시작할 수 없음:", err)
		time.Sleep(10 * time.Second)
		os.Exit(1)
	}
	url := "http://" + ln.Addr().String() + "/"
	fmt.Println("브라우저에서 열기:", url)
	fmt.Println("이 창을 닫거나 페이지의 [종료]를 누르면 끝납니다.")
	if !*noBrowser {
		openBrowser(url)
	}
	// quit a while after the page is closed (no polling), unless a job is running
	go func() {
		for range time.Tick(10 * time.Second) {
			s.mu.Lock()
			idle := !s.lastPing.IsZero() && time.Since(s.lastPing) > 3*time.Minute && s.busy == ""
			s.mu.Unlock()
			if idle {
				fmt.Println("페이지가 닫혀 종료합니다.")
				s.hu.Close()
				os.Exit(0)
			}
		}
	}()
	s.serve(ln)
	select {}
}
