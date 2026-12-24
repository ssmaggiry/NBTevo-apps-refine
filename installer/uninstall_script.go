package main

// Installer 1.4.0: removal of the apps installed by their own script (CPA Refine): "carplay-advanced.sh uninstall" on the head unit.
// The script takes only its boot-hook line out of /bin/start_screen.sh, moves the app (and its settings, unless they are kept) to
// /var/opt/carplay-advanced-backups/<time>-uninstall, removes its links and rolls everything back on an error. That folder's
// "originals" is never touched here. The script used is the installed version's own copy on the head unit (checked against its
// SHA256SUMS); without one, the script of a downloaded release.

import (
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"path"
	"strings"
)

const (
	cpaBackups      = "/var/opt/carplay-advanced-backups"
	cpaStartScreen  = "/bin/start_screen.sh"
	cpaHookMark     = "CarPlayMenu boot hook" // carplay-advanced.sh's MARK
	cpaMmIpod       = "/opt/conn/bin/carplay/mm-ipod"
	cpaConnectivity = "/opt/conn/bin/Connectivity"
	cpaRemoveDir    = cpaStage + "/installer-uninstall" // where a downloaded script is put for this run
)

// cpaScriptOnUnit: the folder of the installed version's release copy, "" when there is none or its script is not intact.
func (s *server) cpaScriptOnUnit(ver string) string {
	h := &s.hu
	out, _ := h.sh(`for o in `+cpaStage+`/*; do if [ -f "$o/carplay-advanced.sh" ] && [ -f "$o/SHA256SUMS" ]; then echo "$o"; fi; done`, nil)
	for _, dir := range strings.Split(out, "\n") {
		dir = strings.TrimSpace(dir)
		if dir == "" || !safePath(dir) || path.Dir(dir) != cpaStage || h.ReadVersion(dir+"/plugin") != ver {
			continue
		}
		sums, err1 := h.sh(`cat "`+dir+`/SHA256SUMS"`, nil)
		body, err2 := h.sh(`cat "`+dir+`/carplay-advanced.sh"`, nil)
		if err1 != nil || err2 != nil {
			continue
		}
		got := sha256.Sum256([]byte(body))
		for _, l := range strings.Split(sums, "\n") {
			f := strings.Fields(l)
			if len(f) == 2 && path.Clean(strings.TrimPrefix(f[1], "*")) == "carplay-advanced.sh" && strings.EqualFold(f[0], hex.EncodeToString(got[:])) {
				return dir
			}
		}
		s.info("   %s 의 스크립트가 원본과 달라 쓰지 않음", dir)
	}
	return ""
}

// cpaScriptFromRelease uploads the script of the installed version's release (else the newest verified one).
func (s *server) cpaScriptFromRelease(a App, ver string) (string, error) {
	s.mu.Lock()
	vs := versionsOf(a, s.releases, s.dev, s.repoDirs[a.ID])
	s.mu.Unlock()
	var pick *AppVersion
	for i := range vs {
		if vs[i].Unverified {
			continue
		}
		if vs[i].Version == ver {
			pick = &vs[i]
			break
		}
		if pick == nil {
			pick = &vs[i]
		}
	}
	if pick == nil {
		return "", errors.New("헤드유닛에 제거 스크립트가 없고 내려받을 릴리즈도 없음 — 인터넷에 연결하고 [새로고침] 뒤 다시 하세요")
	}
	s.info("   헤드유닛에 쓸 수 있는 사본이 없어 v%s 배포본의 스크립트를 씀", pick.Version)
	zb, err := s.fetch(*pick)
	if err != nil {
		return "", err
	}
	p, err := openPackage(a, zb)
	if err != nil {
		return "", err
	}
	for _, f := range p.Root {
		if f.Rel == "carplay-advanced.sh" {
			if err := s.hu.ok(`mkdir -p "` + cpaRemoveDir + `"`); err != nil {
				return "", fmt.Errorf("%s 폴더를 만들 수 없음: %v", cpaRemoveDir, err)
			}
			return cpaRemoveDir, s.hu.Upload(cpaRemoveDir+"/carplay-advanced.sh", f.Data, false)
		}
	}
	return "", errors.New("배포본에 carplay-advanced.sh가 없음")
}

func (s *server) uninstallScript(a App, keepConfig bool) error {
	h := &s.hu
	plugin := a.installedDir()
	if !h.DirExists(plugin) {
		s.readInstalled()
		s.logf("ok", "%s: 설치되어 있지 않음", a.Name)
		return nil
	}
	if err := s.cpaFree(); err != nil {
		return err
	}

	s.info("1/4 제거 스크립트 준비")
	ver := s.installedVersion(a)
	dir := ""
	if ver != "" {
		dir = s.cpaScriptOnUnit(ver)
	}
	if dir == "" {
		var err error
		if dir, err = s.cpaScriptFromRelease(a, ver); err != nil {
			h.ok(`rm -rf "` + cpaRemoveDir + `"`)
			return err
		}
	}
	s.info("   %s/carplay-advanced.sh", dir)

	opt, what := "", "설정도 함께 제거"
	if keepConfig {
		opt, what = " --keep-config", "설정은 남김"
	}
	s.info("2/4 제거 스크립트 실행 (carplay-advanced.sh uninstall, %s)", what)
	out, rc, err := s.runCPAScript(cpaPath + `cd "` + dir + `" && sh carplay-advanced.sh uninstall --kind id6 --mode hud --yes` + opt +
		` > ` + cpaRunLog + ` 2>&1; rc=$?; cat ` + cpaRunLog + `; echo __RC__$rc; rm -f ` + cpaRunLog)
	if rc == "" {
		return fmt.Errorf("제거 결과를 받지 못함 (%v) — 헤드유닛을 재시작하지 말고, 다시 [연결]해 CPA가 목록에 남아 있는지 확인하세요", err)
	}
	h.ok(`rm -rf "` + cpaRemoveDir + `"`)
	if rc != "0" || !strings.Contains(out, "SUCCESS") {
		s.readInstalled()
		switch {
		case strings.Contains(out, "ROLLBACK INCOMPLETE"):
			return fmt.Errorf("제거 스크립트가 실패했고 되돌리기도 끝나지 않음 — 헤드유닛을 재시작하지 말고 위 기록을 확인하세요 (백업: %s)", cpaBackups)
		case strings.Contains(out, "Previous files restored"):
			return fmt.Errorf("제거 스크립트 실패 (exit %s) — 스크립트가 원래대로 되돌림. 위 기록을 확인하세요", rc)
		case !h.DirExists(plugin):
			return fmt.Errorf("앱은 제거됐지만 제거 스크립트가 오류로 끝남 (exit %s) — 재시작하기 전에 위 기록을 확인하세요", rc)
		}
		return fmt.Errorf("제거 스크립트 실패 (exit %s) — 앱은 그대로 있음. 위 기록을 확인하세요", rc)
	}

	// The HUD-only uninstall leaves boot.sh's Connectivity link (the voice patch); its target has just been moved away. Links are
	// forgotten at a restart; until then an ended Connectivity could not start again. Only a link is removed, as boot.sh does.
	s.info("3/4 정리: 안심주행 링크, 설치할 때 올린 배포 폴더")
	h.ok(`if [ -L ` + cpaConnectivity + ` ]; then rm -f ` + cpaConnectivity + `; fi`)
	gone, _ := h.sh(`for o in `+cpaStage+`/*; do if [ -d "$o" ] && [ -f "$o/carplay-advanced.sh" ]; then rm -rf "$o" && echo "${o##*/}"; fi; done; `+
		`rmdir `+cpaStage+` 2>/dev/null; true`, nil)
	for _, g := range strings.Fields(gone) {
		s.info("   삭제: %s/%s", cpaStage, g)
	}

	s.info("4/4 확인: 남은 것이 없는지")
	left, err := h.sh(`[ -d "`+plugin+`" ] && echo "LEFT `+plugin+`"; `+
		`[ -s `+cpaStartScreen+` ] || echo "LEFT `+cpaStartScreen+`(empty)"; `+
		`grep "`+cpaHookMark+`" `+cpaStartScreen+` >/dev/null 2>&1 && echo "LEFT `+cpaStartScreen+`"; `+
		`for l in `+cpaMmIpod+` `+cpaConnectivity+`; do [ -L $l ] && echo "LEFT $l"; done; `+
		map[bool]string{true: "", false: `[ -d ` + cpaSettings + ` ] && echo "LEFT ` + cpaSettings + `"; `}[keepConfig]+
		`echo __CHECKED__`, nil)
	s.readInstalled()
	if !strings.Contains(left, "__CHECKED__") {
		return fmt.Errorf("제거는 끝났지만 확인하지 못함: %v", err)
	}
	var rest []string
	for _, l := range strings.Split(left, "\n") {
		if strings.HasPrefix(l, "LEFT ") {
			rest = append(rest, strings.TrimSpace(strings.TrimPrefix(l, "LEFT ")))
		}
	}
	if len(rest) > 0 {
		return fmt.Errorf("제거 뒤에도 남은 것이 있음: %s — 재시작하기 전에 위 기록을 확인하세요", strings.Join(rest, ", "))
	}
	if keepConfig {
		s.info("   설정은 남겨 둠: %s", cpaSettings)
	}
	s.info("   지운 앱의 사본과 원본 파일 백업: %s (다시 설치하면 이번 사본은 정리됨)", cpaBackups)
	s.logf("ok", "%s 제거 완료 — [헤드유닛 재시작]을 눌러야 메뉴와 HUD에서 사라집니다", a.Name)
	return nil
}
