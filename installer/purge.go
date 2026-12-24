package main

// Removal clean-up (installer 1.4.0). [제거] moves an app's folders to PluginBackups so they can come back; once the app
// is confirmed gone from the head unit, its backups there (<plugin>-<date>..., made by removal, installs and the apps'
// own USB updates) can be deleted from the remove tab. Only the app's own plugin folders are touched, never the
// "replaces" folders (BoostDeck, ShiftDeck ...) that removal can bring back. CPA Refine is never cleaned here: its backups are
// in carplay-advanced-backups, managed by its own script, and "originals" there is needed by later installs and removals.

import (
	"errors"
	"fmt"
	"path"
	"strings"
)

// backupsOf lists PluginBackups/<plugin>-2* for every plugin folder of the app.
func (s *server) backupsOf(a App) []string {
	bdir := a.backupDir()
	var out []string
	for _, pl := range a.Plugins {
		if !safeName.MatchString(pl) {
			continue
		}
		o, _ := s.hu.sh(`ls -d "`+bdir+`/`+pl+`-"2* 2>/dev/null`, nil)
		for _, l := range strings.Split(o, "\n") {
			l = strings.TrimSpace(l)
			if l != "" && safePath(l) && path.Dir(l) == bdir && strings.HasPrefix(path.Base(l), pl+"-2") {
				out = append(out, l)
			}
		}
	}
	return out
}

// readLeftovers: backups of the removable apps that are not installed now.
func (s *server) readLeftovers(apps []App, installed map[string]string) map[string][]string {
	m := map[string][]string{}
	for _, a := range apps {
		if a.External || a.scriptInstall() || !a.canRemove() || installed[a.ID] != "" {
			continue
		}
		if b := s.backupsOf(a); len(b) > 0 {
			for i := range b {
				b[i] = path.Base(b[i])
			}
			m[a.ID] = b
		}
	}
	return m
}

func (s *server) purgeBackups(a App) error {
	if a.External || a.scriptInstall() || !a.canRemove() {
		return fmt.Errorf("%s 은(는) 인스톨러에서 정리할 수 없음", a.Name)
	}
	// 1. the app must really be gone
	for _, pl := range a.Plugins {
		if s.hu.DirExists(a.PluginsDir + "/" + pl) {
			s.readInstalled()
			return fmt.Errorf("%s 이(가) 아직 헤드유닛에 있음 (%s/%s) — 먼저 제거하세요", a.Name, a.PluginsDir, pl)
		}
	}
	s.info("%s: 헤드유닛에서 제거된 것을 확인함", a.Name)
	// 2. delete its backups, one by one
	list := s.backupsOf(a)
	if len(list) == 0 {
		s.readInstalled()
		s.logf("ok", "%s: 지울 백업이 없음", a.Name)
		return nil
	}
	failed := 0
	for _, b := range list {
		if err := s.hu.ok(`rm -rf "` + b + `"`); err != nil || s.hu.DirExists(b) {
			s.logf("err", "지우지 못함: %s %v", b, err)
			failed++
			continue
		}
		s.info("지움: %s", b)
	}
	s.readInstalled()
	if failed > 0 {
		return errors.New("일부 백업을 지우지 못함 (위 기록 참고)")
	}
	s.logf("ok", "%s: 백업 %d개를 지움", a.Name, len(list))
	return nil
}
