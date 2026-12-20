package main

// Installer 1.2.0: apps installed over SSH by their own install script ("ssh_install": "carplay-advanced", CPA Refine).
// The same steps as the car's "USB에서 업데이트 설치" (cpa-refine plugin/usb.sh update): the release folder copied to
// /fs/sda1/opt/cpa-own/<folder>, then "sh carplay-advanced.sh install --payload <folder>/plugin --kind id6 --mode hud --yes" there
// (the script keeps its own backup and rolls back on an error), earlier copies removed and boot.sh's safe mode left after a good
// install. Unlike the menu it also does a first install (no CPA on the car yet). Every command is fixed here; apps.json only says
// which kind of install an app wants.

import (
	"fmt"
	"strings"
)

const (
	cpaStage    = "/fs/sda1/opt/cpa-own"             // where usb.sh keeps the installed release folder
	cpaSettings = "/var/opt/hmi/data/rw/carplaymenu" // CPA's settings folder (safe mode and the boot count live here)
	cpaLock     = "/var/opt/carplay-advanced.lock"   // carplay-advanced.sh's own lock (a folder with "pid")
	cpaUsbLock  = "/dev/shmem/carplaymenu-usb.lock"  // usb.sh's lock (a file with the pid)
	cpaRunLog   = "/dev/shmem/cpa-installer-run.log" // this run's output, appended to the settings' update log afterwards
	cpaPath     = "PATH=/bin:/usr/bin:/sbin:/usr/sbin:/proc/boot:$PATH; export PATH; TZ=KST-9; export TZ; unset LD_PRELOAD; "
)

func (s *server) installScript(a App, p *Package) error {
	h := &s.hu
	ver := p.Version
	if ver == "" || !safeName.MatchString(ver) {
		return fmt.Errorf("plugin/VERSION을 읽을 수 없음 (%q)", ver)
	}
	if len(p.Root) == 0 {
		return fmt.Errorf("배포 폴더의 파일이 없음")
	}
	name := "CPA_Refine_v" + ver
	dir := cpaStage + "/" + name
	if !safePath(dir) {
		return fmt.Errorf("허용되지 않는 경로: %s", dir)
	}
	if !h.DirExists("/fs/sda1/opt") {
		return fmt.Errorf("헤드유닛의 /fs/sda1/opt가 보이지 않음 — hu-omap에 연결됐는지 확인하세요")
	}

	// another install (the car's menu, or a script left running) is never interrupted; a dead run's lock is removed, as usb.sh does
	out, _ := h.sh(`if [ -d `+cpaLock+` ]; then p=$(cat `+cpaLock+`/pid 2>/dev/null); `+
		`if [ -n "$p" ] && kill -0 "$p" 2>/dev/null; then echo __BUSY__ $p; else rm -rf `+cpaLock+` && echo __STALE__ $p; fi; fi; `+
		`if [ -f `+cpaUsbLock+` ]; then p=$(cat `+cpaUsbLock+` 2>/dev/null); `+
		`if [ -n "$p" ] && kill -0 "$p" 2>/dev/null; then echo __USB__ $p; fi; fi`, nil)
	if strings.Contains(out, "__BUSY__") {
		return fmt.Errorf("헤드유닛에서 다른 CPA 설치가 진행 중 — 끝난 뒤 다시 하세요")
	}
	if strings.Contains(out, "__USB__") {
		return fmt.Errorf("차의 메뉴에서 USB 작업(업데이트·로그 복사)이 진행 중 — 끝난 뒤 다시 하세요")
	}
	if strings.Contains(out, "__STALE__") {
		s.info("끝나지 않은 이전 설치의 잠금 파일을 지움 (실행 중인 프로세스 없음)")
	}

	s.info("1/4 파일 올리기: %s (%d개, 올린 뒤 한 번 더 읽어 비교)", dir, len(p.Root))
	if err := h.ok(`mkdir -p ` + cpaStage + ` && rm -rf "` + dir + `" && mkdir -p "` + dir + `"`); err != nil {
		return fmt.Errorf("%s 폴더를 만들 수 없음: %v", dir, err)
	}
	made := map[string]bool{dir: true}
	for _, f := range p.Root {
		dst := dir + "/" + f.Rel
		d := dst[:strings.LastIndex(dst, "/")]
		if !made[d] {
			if err := h.ok(`mkdir -p "` + d + `"`); err != nil {
				return err
			}
			made[d] = true
		}
		if err := h.Upload(dst, f.Data, f.Exec); err != nil {
			h.ok(`rm -rf "` + dir + `"`)
			return err
		}
		s.info("   %s (%d KB)", f.Rel, (len(f.Data)+1023)/1024)
	}

	s.info("2/4 설치 스크립트 실행 (carplay-advanced.sh install --mode hud, 1분 정도 걸릴 수 있음)")
	run := cpaPath + `cd "` + dir + `" && { echo "=== $(date 2>/dev/null) ` + name + ` (NBTevo installer)"; ` +
		`sh carplay-advanced.sh install --payload "` + dir + `/plugin" --kind id6 --mode hud --yes; } > ` + cpaRunLog + ` 2>&1; rc=$?; ` +
		`cat ` + cpaRunLog + `; echo __RC__$rc; ` +
		`mkdir -p ` + cpaSettings + `/logs 2>/dev/null; cat ` + cpaRunLog + ` >> ` + cpaSettings + `/logs/carplaymenu-update.log 2>/dev/null; ` +
		`rm -f ` + cpaRunLog
	out, err := h.sh(run, nil)
	rc := ""
	var lines []string
	for _, l := range strings.Split(strings.ReplaceAll(out, "\r", ""), "\n") {
		if strings.HasPrefix(l, "__RC__") {
			rc = strings.TrimPrefix(l, "__RC__")
			continue
		}
		if strings.TrimSpace(l) != "" {
			lines = append(lines, l)
		}
	}
	for _, l := range lines {
		s.info("   │ %s", l)
	}
	if rc != "0" || !strings.Contains(out, "SUCCESS") {
		if err != nil && rc == "" {
			return fmt.Errorf("설치 스크립트를 실행하지 못함: %v", err)
		}
		return fmt.Errorf("설치 스크립트 실패 (exit %s) — 스크립트가 이전 상태로 되돌렸습니다. 위 로그를 확인하세요", rc)
	}

	s.info("3/4 정리: 이전 버전 사본 삭제, 부팅 루프 방지의 안전 모드 해제")
	gone, _ := h.sh(`for o in `+cpaStage+`/*; do if [ -d "$o" ] && [ -f "$o/carplay-advanced.sh" ] && [ "$o" != "`+dir+`" ]; then `+
		`rm -rf "$o" && echo "${o##*/}"; fi; done; rm -f `+cpaSettings+`/safe_mode `+cpaSettings+`/boot_strikes `+cpaSettings+`/boot_pending; true`, nil)
	for _, g := range strings.Fields(gone) {
		s.info("   이전 사본 삭제: %s", g)
	}

	got := h.ReadVersion(a.installedDir())
	s.info("4/4 확인: 설치된 버전 %s", got)
	if got != ver {
		return fmt.Errorf("설치 후 버전이 %q로 읽힘 (기대: %s)", got, ver)
	}
	s.readInstalled()
	s.logf("ok", "%s v%s 설치 완료 — [헤드유닛 재시작]을 눌러야 메뉴와 HUD에 적용됩니다", a.Name, got)
	return nil
}
