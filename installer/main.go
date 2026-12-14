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

var Version = "1.0.0" // the installer's own version (release tag installer-v<version>)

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

	mu        sync.Mutex
	busy      string // name of the running job
	log       []logLine
	needPw    bool
	host      string
	lastPing  time.Time
	catalog   Catalog
	releases  []Release
	online    bool
	relErr    string
	installed map[string]string // app id -> version on the head unit ("" = not installed)
	savedPw   map[string]string // host -> protected password, base64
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
		var c struct{ Passwords map[string]string }
		if json.Unmarshal(b, &c) == nil && c.Passwords != nil {
			s.savedPw = c.Passwords
		}
	}
}

func (s *server) savePw(host, pw string) {
	enc, err := protect([]byte(pw))
	if err != nil {
		return
	}
	s.mu.Lock()
	s.savedPw[host] = base64.StdEncoding.EncodeToString(enc)
	b, _ := json.MarshalIndent(struct{ Passwords map[string]string }{s.savedPw}, "", "  ")
	s.mu.Unlock()
	os.WriteFile(cfgPath(), b, 0o600)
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

func (s *server) refreshReleases() {
	c, online := loadCatalog()
	rels, relOnline, err := loadReleases()
	s.mu.Lock()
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
	s.mu.Lock()
	apps := append([]App(nil), s.catalog.Apps...)
	s.mu.Unlock()
	for _, a := range apps {
		dir := a.PluginsDir + "/" + a.Plugins[0]
		if !s.hu.DirExists(dir) {
			m[a.ID] = ""
			continue
		}
		v := s.hu.ReadVersion(dir)
		if v == "" {
			v = "?"
		}
		m[a.ID] = v
	}
	s.mu.Lock()
	s.installed = m
	s.mu.Unlock()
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

func (s *server) install(a App, p *Package) error {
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
	s.info("3/4 교체: 기존 폴더는 %s 에 보관", bdir)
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
	s.readInstalled()
	s.logf("ok", "%s v%s 설치 완료 — [헤드유닛 재시작]을 눌러야 적용됩니다", a.Name, got)
	return nil
}

func (s *server) uninstall(a App) error {
	h := &s.hu
	ts := time.Now().In(kst).Format("20060102-150405")
	bdir := a.backupDir()
	n := 0
	for _, pl := range a.Plugins {
		cur := a.PluginsDir + "/" + pl
		if !h.DirExists(cur) {
			continue
		}
		bak := bdir + "/" + pl + "-" + ts + "-removed"
		if err := h.ok(`mkdir -p "` + bdir + `" && mv "` + cur + `" "` + bak + `"`); err != nil {
			return fmt.Errorf("%s 제거 실패: %v", pl, err)
		}
		s.info("%s → %s 로 옮김 (필요하면 되살릴 수 있음)", cur, bak)
		n++
	}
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
}

func (s *server) state() map[string]any {
	s.mu.Lock()
	defer s.mu.Unlock()
	var apps []appView
	for _, a := range s.catalog.Apps {
		v := appView{ID: a.ID, Name: a.Name, Note: a.Note, Versions: versionsOf(a, s.releases)}
		if s.installed != nil {
			iv := s.installed[a.ID]
			v.Installed = &iv
		}
		apps = append(apps, v)
	}
	var upd map[string]string
	if p := s.catalog.InstallerTagPrefix; p != "" {
		best := Version
		for _, r := range s.releases {
			if strings.HasPrefix(r.Tag, p) && !r.Draft && !r.Prerelease {
				if v := strings.TrimPrefix(r.Tag, p); verLess(best, v) {
					best = v
					upd = map[string]string{"version": v, "url": r.HTMLURL}
				}
			}
		}
	}
	connected := s.hu.Connected()
	node := ""
	if connected {
		node = s.hu.node
	}
	return map[string]any{
		"version": Version, "busy": s.busy, "log": s.log, "connected": connected, "node": node,
		"via": strings.TrimSpace(s.hu.on), "host": s.host, "needPassword": s.needPw, "apps": apps,
		"online": s.online, "releaseError": s.relErr, "update": upd,
	}
}

func (s *server) routes() http.Handler {
	mux := http.NewServeMux()
	sub, _ := fs.Sub(webFS, "web")
	mux.Handle("/", http.FileServer(http.FS(sub)))

	mux.HandleFunc("/api/state", func(w http.ResponseWriter, r *http.Request) {
		s.mu.Lock()
		s.lastPing = time.Now()
		s.mu.Unlock()
		writeJSON(w, s.state())
	})

	mux.HandleFunc("/api/refresh", func(w http.ResponseWriter, r *http.Request) {
		err := s.start("목록 새로고침", func() error {
			s.refreshReleases()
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
		s.mu.Unlock()
		s.info("연결을 끊음")
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/install", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ App, Version string }
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		err := s.start("설치", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			s.mu.Lock()
			vs := versionsOf(a, s.releases)
			s.mu.Unlock()
			var av *AppVersion
			for i := range vs {
				if vs[i].Version == req.Version {
					av = &vs[i]
				}
			}
			if av == nil {
				return fmt.Errorf("v%s 릴리즈를 찾지 못함", req.Version)
			}
			s.info("── %s v%s 설치 시작 ──", a.Name, av.Version)
			zb, err := download(*av, s.info)
			if err != nil {
				return err
			}
			p, err := openPackage(a, zb)
			if err != nil {
				return err
			}
			s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
			return s.install(a, p)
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
		name := r.URL.Query().Get("name")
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
			s.info("── %s: %s v%s 설치 시작 ──", name, a.Name, p.Version)
			s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
			return s.install(*a, p)
		})
		if err != nil {
			httpErr(w, err)
			return
		}
		writeJSON(w, map[string]bool{"ok": true})
	})

	mux.HandleFunc("/api/uninstall", func(w http.ResponseWriter, r *http.Request) {
		var req struct{ App string }
		json.NewDecoder(r.Body).Decode(&req)
		a, ok := s.appByID(req.App)
		if !ok {
			httpErr(w, errors.New("알 수 없는 앱"))
			return
		}
		err := s.start("제거", func() error {
			if !s.hu.Connected() {
				return errors.New("먼저 헤드유닛에 연결하세요")
			}
			s.info("── %s 제거 ──", a.Name)
			return s.uninstall(a)
		})
		if err != nil {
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

	fmt.Printf("NBTevo Apps Installer v%s\n", Version)
	s := &server{}
	s.loadCfg()
	s.refreshReleases()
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
	http.Serve(ln, s.routes())
}
