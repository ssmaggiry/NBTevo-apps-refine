package main

// [헤드유닛 재시작]. Installer 1.4.1 and earlier only sent OnOffDSICommander appreset and never looked at the answer. In the car
// (2026-12-27, NBTEvo_ID5_2403) it failed: "ldd:FATAL: Could not load library libsys_dsi_servicebroker.cpp-ne.so.4", because an SSH
// shell has no LD_LIBRARY_PATH. Now the tool gets the head unit's library folders, the answer is shown, and success is reported only
// once the unit stops answering. If it stays up, libcpreboot.so (sync + sysmgr_reboot) restarts it, with or without CPA installed.

import (
	_ "embed"
	"errors"
	"strings"
	"time"
)

// CPA Refine's libcpreboot.so (source/cpa-refine/src/reboot.c), the same file as in cpa-refine-v1.4.8.zip. License and notice:
// source/cpa-refine/LICENSE and NOTICE.
//
//go:embed reboot/libcpreboot.so
var rebootLib []byte

const (
	rebootDir = "/var/opt/hmi/data/ID5/PluginBackups"
	rebootTmp = rebootDir + "/.installer-reboot.so"
)

// timings (the tests make them short)
var (
	rebootWait  = 20 * time.Second // how long a restart may take to begin, as in CPA's restart_unit
	rebootPoll  = 2 * time.Second
	rebootReply = 5 * time.Second
	rebootRun   = 15 * time.Second
)

// shWithin is sh with a time limit: under a restart the connection may just stop answering.
func (h *HU) shWithin(d time.Duration, script string) (string, error) {
	type res struct {
		out string
		err error
	}
	ch := make(chan res, 1)
	go func() { o, e := h.sh(script, nil); ch <- res{o, e} }()
	select {
	case r := <-ch:
		return r.out, r.err
	case <-time.After(d):
		return "", errors.New("응답 없음")
	}
}

// wentDown watches hu-omap for d: true once two answers in a row are missing.
func (h *HU) wentDown(d time.Duration) bool {
	miss := 0
	for end := time.Now().Add(d); ; time.Sleep(rebootPoll) {
		if out, _ := h.shWithin(rebootReply, "echo __UP__"); strings.Contains(out, "__UP__") {
			miss = 0
		} else if miss++; miss == 2 {
			return true
		}
		if miss == 0 && time.Now().After(end) {
			return false
		}
	}
}

// Reboot returns nil only when the head unit really went down.
func (h *HU) Reboot(logf func(string, ...any)) error {
	answer := func(out string, err error) {
		if msg := strings.Join(strings.Fields(out), " "); msg != "" {
			logf("   응답: %s", msg)
		} else if err != nil {
			logf("   응답: %v", err)
		}
	}
	out, err := h.sh(`if command -v sync >/dev/null 2>&1; then sync; fi; `+
		`for f in /opt/core/bin/OnOffDSICommander /opt/car/bin/OnOffDSICommander; do if [ -f "$f" ]; then echo "__TOOL__ $f"; exit 0; fi; done; `+
		`if [ -f /net/hu-jacinto/opt/car/bin/OnOffDSICommander ]; then echo "__TOOL__ on -f hu-jacinto /opt/car/bin/OnOffDSICommander"; fi; exit 0`, nil)
	if err != nil {
		return err
	}
	if _, tool, ok := strings.Cut(out, "__TOOL__ "); ok {
		tool = strings.TrimSpace(tool)
		logf("재시작 명령: %s appreset", tool)
		answer(h.shWithin(rebootRun, `lp=/opt/sys/lib:/lib:/usr/lib:/boot/lib; for d in /opt/*/lib; do if [ -d "$d" ]; then lp="$lp:$d"; fi; done; `+
			`LD_LIBRARY_PATH="$lp" `+tool+` appreset 2>&1; echo "rc=$?"`))
		logf("정말 재시작되는지 확인 중 (최대 %d초)", int(rebootWait.Seconds()))
		if h.wentDown(rebootWait) {
			h.Close()
			return nil
		}
		logf("헤드유닛이 아직 켜져 있음")
	} else {
		logf("재시작 도구(OnOffDSICommander)가 없음")
	}
	logf("두 번째 방법으로 재시작 (libcpreboot.so)")
	if err := h.ok(`[ -d "` + rebootDir + `" ] || mkdir "` + rebootDir + `"`); err != nil {
		logf("   %v", err)
	} else if err := h.Upload(rebootTmp, rebootLib, true); err != nil {
		logf("   %v", err)
	} else {
		answer(h.shWithin(rebootRun, `LD_PRELOAD="`+rebootTmp+`" /bin/cat </dev/null 2>&1`))
		if h.wentDown(rebootWait) {
			h.Close()
			return nil
		}
		h.ok(`rm -f "` + rebootTmp + `"`)
	}
	return errors.New("헤드유닛이 재시작되지 않음 — 볼륨 노브를 길게 눌러 재시작하세요 (설치·제거한 것은 그대로 적용됩니다)")
}
