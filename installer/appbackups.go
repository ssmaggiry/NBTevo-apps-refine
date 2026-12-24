package main

// Installer 1.4.0: the apps' folders kept in PluginBackups (made by installs, removals and the apps' own USB updates), listed in the
// remove tab: bring one back, delete one, or keep only the newest of an installed app. Every folder there is listed, also of apps that
// are not in apps.json. CPA Refine is not here: its script keeps its own backups in carplay-advanced-backups.
//
// Folder names: <plugin>-<yyyymmdd-hhmmss>[-removed|-replaced|-<n>]. The installer and the taxi meter write Korean time, MHD's USB
// update the head unit's clock (UTC).

import (
	"errors"
	"fmt"
	"path"
	"regexp"
	"sort"
	"strings"
	"time"
)

type appBackup struct {
	ID         string   `json:"id"` // the folder name without "<plugin>-" (the same for every folder of a multi-folder app)
	When       string   `json:"when"`
	Version    string   `json:"version"`
	Why        string   `json:"why"`
	Restorable bool     `json:"restorable"`
	plugins    []string // the app's folders in this backup
	dirs       []string // their full paths in PluginBackups, same order
}

type backupGroup struct {
	ID         string      `json:"id"` // app id, or "dir:<folder>" for an app that is not in apps.json
	Name       string      `json:"name"`
	Installed  string      `json:"installed"` // version, "?" = installed without a version, "" = not installed
	External   bool        `json:"external"`  // this installer cannot install it again
	Unlisted   bool        `json:"unlisted"`
	Plugins    []string    `json:"plugins"`
	Backups    []appBackup `json:"backups"` // newest first
	pluginsDir string
	backupDir  string
}

var backupName = regexp.MustCompile(`^(.+?)-(20\d{6})[-_](\d{4,6})(-removed|-replaced|-\d+)?$`)

// readAppBackups lists every folder in PluginBackups, grouped by app.
func (s *server) readAppBackups(apps []App, installed map[string]string) []backupGroup {
	places := map[string]string{} // backup folder -> plugins folder
	var order []string
	script := map[string]bool{} // folders of script-installed apps: a plain move cannot bring those back
	owner := map[string]*App{}
	for i := range apps {
		a := &apps[i]
		if a.scriptInstall() {
			script[path.Base(a.installedDir())] = true
			continue
		}
		if !a.canRemove() || !safePath(a.backupDir()) || !safePath(a.PluginsDir) {
			continue
		}
		if _, ok := places[a.backupDir()]; !ok {
			places[a.backupDir()] = a.PluginsDir
			order = append(order, a.backupDir())
		}
		for _, pl := range a.Plugins {
			owner[a.backupDir()+"/"+pl] = a
		}
	}
	var out []backupGroup
	for _, bdir := range order {
		text, _ := s.hu.sh(`for d in "`+bdir+`"/*; do if [ -d "$d" ] && [ ! -L "$d" ]; then v=; if [ -f "$d/VERSION" ]; then read v < "$d/VERSION"; fi; `+
			`m=0; for f in "$d"/*.manifest; do if [ -f "$f" ]; then m=1; fi; done; echo "$m|$v|${d##*/}"; fi; done; true`, nil)
		at := map[string]int{} // group id -> index in out
		for _, l := range strings.Split(strings.ReplaceAll(text, "\r", ""), "\n") {
			f := strings.SplitN(l, "|", 3)
			if len(f) != 3 {
				continue
			}
			dir := bdir + "/" + f[2]
			if !safePath(dir) || path.Dir(dir) != bdir {
				continue
			}
			pl, b := f[2], appBackup{ID: f[2], When: "-", Why: "알 수 없음"}
			if m := backupName.FindStringSubmatch(f[2]); m != nil {
				pl = m[1]
				b.ID = strings.TrimPrefix(f[2], pl+"-")
				b.When = fmt.Sprintf("%s-%s-%s %s:%s", m[2][:4], m[2][4:6], m[2][6:], m[3][:2], m[3][2:4])
				b.Why = map[string]string{"-removed": "제거함", "-replaced": "다른 앱이 대신함"}[m[4]]
				if b.Why == "" {
					b.Why = "업데이트 전"
				}
				b.Restorable = f[0] == "1" && !script[pl]
			}
			if v := strings.TrimSpace(f[1]); len(v) <= 20 && safeName.MatchString(v) {
				b.Version = v
			}
			g := backupGroup{ID: "dir:" + pl, Name: pl, External: true, Unlisted: true, Plugins: []string{pl}, pluginsDir: places[bdir], backupDir: bdir}
			a := owner[bdir+"/"+pl]
			if a != nil {
				g.ID, g.Name, g.External, g.Unlisted, g.Plugins, g.Installed = a.ID, a.Name, a.External, false, a.Plugins, installed[a.ID]
			}
			i, ok := at[g.ID]
			if !ok {
				if a == nil && s.hu.DirExists(places[bdir]+"/"+pl) {
					g.Installed = "?"
				}
				i = len(out)
				at[g.ID] = i
				out = append(out, g)
			}
			joined := false
			for j := range out[i].Backups {
				if o := &out[i].Backups[j]; o.ID == b.ID { // another folder of the same app and time
					o.plugins, o.dirs = append(o.plugins, pl), append(o.dirs, dir)
					o.Restorable = o.Restorable && b.Restorable
					joined = true
				}
			}
			if !joined {
				b.plugins, b.dirs = []string{pl}, []string{dir}
				out[i].Backups = append(out[i].Backups, b)
			}
		}
	}
	for i := range out {
		bs := out[i].Backups
		sort.SliceStable(bs, func(x, y int) bool { return bs[x].When+bs[x].ID > bs[y].When+bs[y].ID })
	}
	rank := func(g backupGroup) int { // our apps first, then the known others, then the rest
		switch {
		case g.Unlisted:
			return 2
		case g.External:
			return 1
		}
		return 0
	}
	sort.SliceStable(out, func(x, y int) bool { return rank(out[x]) < rank(out[y]) })
	return out
}

// appBackupJob: do = restore, delete or tidy (delete all but id). The list is read again first; only what is in it is touched.
func (s *server) appBackupJob(do, group, id string) error {
	if !s.hu.Connected() {
		return errors.New("먼저 헤드유닛에 연결하세요")
	}
	s.readInstalled()
	s.mu.Lock()
	groups := s.appBackups
	s.mu.Unlock()
	var g *backupGroup
	var b *appBackup
	for i := range groups {
		if groups[i].ID == group {
			g = &groups[i]
			for j := range g.Backups {
				if g.Backups[j].ID == id {
					b = &g.Backups[j]
				}
			}
		}
	}
	if b == nil {
		return errors.New("고른 백업이 헤드유닛에 없음 — 목록을 다시 확인하세요")
	}
	defer s.readInstalled()
	switch do {
	case "restore":
		return s.restoreAppBackup(g, b)
	case "delete":
		if err := s.deleteAppBackups([]appBackup{*b}); err != nil {
			return err
		}
		s.logf("ok", "%s: 백업을 삭제함 (%s)", g.Name, b.When)
		return nil
	case "tidy":
		if g.External || g.Installed == "" {
			return fmt.Errorf("%s 은(는) 한 번에 정리하지 않음", g.Name)
		}
		if g.Backups[0].ID != id {
			return errors.New("그 사이 더 새로운 백업이 생김 — 목록을 다시 확인하세요")
		}
		if err := s.deleteAppBackups(g.Backups[1:]); err != nil {
			return err
		}
		s.logf("ok", "%s: 최신 백업(%s)만 남기고 %d개를 삭제함", g.Name, b.When, len(g.Backups)-1)
		return nil
	}
	return errors.New("알 수 없는 작업")
}

func (s *server) deleteAppBackups(list []appBackup) error {
	failed := 0
	for _, b := range list {
		for _, d := range b.dirs {
			if err := s.hu.ok(`rm -rf "` + d + `"`); err != nil || s.hu.DirExists(d) {
				s.logf("err", "삭제하지 못함: %s %v", d, err)
				failed++
				continue
			}
			s.info("삭제: %s", d)
		}
	}
	if failed > 0 {
		return errors.New("일부 백업을 삭제하지 못함 (위 기록 참고)")
	}
	return nil
}

// restoreAppBackup moves the backup's folders to Plugins; what is installed there now goes to PluginBackups. Any failure undoes all.
func (s *server) restoreAppBackup(g *backupGroup, b *appBackup) error {
	if !b.Restorable {
		return fmt.Errorf("%s: 이 폴더는 되살릴 수 없음 (앱 폴더가 아니거나 전용 설치가 필요한 앱)", g.Name)
	}
	ts := time.Now().In(kst).Format("20060102-150405")
	type move struct{ from, to string }
	var done []move
	mv := func(from, to string) error {
		if s.hu.DirExists(to) { // mv would put it inside
			return fmt.Errorf("%s 이(가) 이미 있음", to)
		}
		if err := s.hu.ok(`mv "` + from + `" "` + to + `"`); err != nil {
			return err
		}
		done = append(done, move{from, to})
		return nil
	}
	for i, pl := range b.plugins {
		cur := g.pluginsDir + "/" + pl
		var err error
		if s.hu.DirExists(cur) {
			if err = mv(cur, g.backupDir+"/"+pl+"-"+ts); err == nil {
				s.info("지금 설치된 %s → %s/%s-%s", pl, g.backupDir, pl, ts)
			}
		}
		if err == nil {
			err = mv(b.dirs[i], cur)
		}
		if err != nil {
			for j := len(done) - 1; j >= 0; j-- {
				if e := s.hu.ok(`mv "` + done[j].to + `" "` + done[j].from + `"`); e != nil {
					return fmt.Errorf("%s 되살리기 실패: %v; 되돌리지 못함: %s → %s (%v) — 재시작하기 전에 확인하세요", pl, err, done[j].to, done[j].from, e)
				}
			}
			return fmt.Errorf("%s 되살리기 실패 (원래대로 되돌림): %v", pl, err)
		}
		s.info("%s → %s", b.dirs[i], cur)
	}
	v := ""
	if b.Version != "" {
		v = " v" + b.Version
	}
	s.logf("ok", "%s%s 되살림 — [헤드유닛 재시작]을 눌러야 적용됩니다", g.Name, v)
	return nil
}
