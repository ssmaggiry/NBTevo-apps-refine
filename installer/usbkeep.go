package main

// Installer 1.4.0: where an app's previous folder goes after an install, a removal or a restore. With a USB stick in the head unit it
// is copied to <stick>/hu-app-backup/, every file compared, and only then deleted from the head unit; without a stick it is deleted.
// Until the job has succeeded the folder stays in PluginBackups, so that a failure can still be undone.
//
// The stick is FAT32/exFAT: no executable bits. .nbti-backup in each copy lists the executable files; it is written last, so a copy
// without it is incomplete.

import (
	"errors"
	"fmt"
	"path"
	"strings"
)

const (
	usbKeepDir  = "hu-app-backup"
	usbKeepMark = ".nbti-backup"
)

// ksh: same <a> <b> compares two files with what the head unit has; an unknown result counts as different.
const kshSame = `same() { if whence cmp >/dev/null; then cmp "$1" "$2" >/dev/null 2>&1; elif whence diff >/dev/null; then diff "$1" "$2" >/dev/null 2>&1; ` +
	`elif whence cksum >/dev/null; then x=$(cksum < "$1") && y=$(cksum < "$2") && [ -n "$x" ] && [ "$x" = "$y" ]; else return 1; fi; }; `

// findUSB: the writable stick in the head unit ("" = none), found as the backup tool does (hub/hu_side.ksh find_usb).
func (s *server) findUSB() (string, error) {
	out, err := s.hu.sh(`for u in /mnt/umass*; do if [ -d "$u" ] && ( : > "$u/.hub_wtest" ) 2>/dev/null; then rm -f "$u/.hub_wtest"; echo "__USB__$u"; break; fi; done; echo __END__`, nil)
	if !strings.Contains(out, "__END__") {
		return "", fmt.Errorf("헤드유닛의 USB를 확인하지 못함: %v", err)
	}
	for _, l := range strings.Split(strings.ReplaceAll(out, "\r", ""), "\n") {
		if u, ok := strings.CutPrefix(l, "__USB__"); ok && safePath(u) {
			return u, nil
		}
	}
	return "", nil
}

// checkUSB runs before a job: when the user was told that the old folder goes to the stick, the stick must be there.
func (s *server) checkUSB(want bool) error {
	usb, err := s.findUSB()
	if err != nil {
		return err
	}
	if want && usb == "" {
		return errors.New("헤드유닛의 USB가 빠짐 — 아무것도 바꾸지 않음. USB를 다시 꽂거나, USB 없이 하려면 한 번 더 누르세요")
	}
	return nil
}

// copyToUSB copies one app folder to the stick and compares every file. The original is not touched.
func (s *server) copyToUSB(usb, src string) (string, error) {
	dst := usb + "/" + usbKeepDir + "/" + path.Base(src)
	if !safePath(src) || !safePath(dst) {
		return "", fmt.Errorf("허용되지 않는 경로: %s", src)
	}
	out, err := s.hu.sh(`s="`+src+`"; d="`+dst+`"; X=ok; `+kshSame+
		`w() { for f in "$1"/* "$1"/.[!.]*; do r="${f#$s/}"; `+
		`if [ -L "$f" ]; then echo "__BAD__$r (link)"; return 1; `+
		`elif [ -d "$f" ]; then mkdir "$d/$r" || return 1; w "$f" || return 1; `+
		`elif [ -f "$f" ]; then cp "$f" "$d/$r" || { echo "__BAD__$r (copy)"; return 1; }; same "$f" "$d/$r" || { echo "__BAD__$r (compare)"; return 1; }; `+
		`if [ -x "$f" ]; then X="$X
$r"; fi; `+
		`elif [ -e "$f" ]; then echo "__BAD__$r (type)"; return 1; fi; done; return 0; }; `+
		`rm -rf "$d"; if mkdir -p "$d" && w "$s" && echo "$X" > "$d/`+usbKeepMark+`" && [ -s "$d/`+usbKeepMark+`" ]; then `+
		`if whence sync >/dev/null; then sync; fi; echo __OK__; else rm -rf "$d"; echo __FAIL__; fi`, nil)
	if !strings.Contains(out, "__OK__") {
		why := strings.TrimSpace(strings.NewReplacer("__BAD__", "", "__FAIL__", "").Replace(out))
		if why == "" && err != nil {
			why = err.Error()
		}
		return "", fmt.Errorf("USB 복사 실패: %s", why)
	}
	return dst, nil
}

// copyFromUSB copies a folder from the stick to dst on the head unit, compares it and sets the modes again.
func (s *server) copyFromUSB(src, dst string) error {
	out, err := s.hu.sh(`s="`+src+`"; d="`+dst+`"; `+kshSame+
		`w() { for f in "$1"/* "$1"/.[!.]*; do r="${f#$s/}"; `+
		`if [ "$r" = "`+usbKeepMark+`" ]; then :; `+
		`elif [ -d "$f" ]; then mkdir "$d/$r" && chmod 755 "$d/$r" || return 1; w "$f" || return 1; `+
		`elif [ -f "$f" ]; then cp "$f" "$d/$r" && chmod 644 "$d/$r" && same "$f" "$d/$r" || { echo "$r"; return 1; }; fi; done; return 0; }; `+
		`m() { read -r l || return 1; [ "$l" = ok ] || return 1; while read -r l; do chmod 755 "$d/$l" || return 1; done; return 0; }; `+
		`rm -rf "$d"; if mkdir -p "$d" && chmod 755 "$d" && w "$s" && m < "$s/`+usbKeepMark+`"; then echo __OK__; else rm -rf "$d"; echo __FAIL__; fi`, nil)
	if !strings.Contains(out, "__OK__") {
		return fmt.Errorf("USB에서 복사 실패: %s %v", strings.TrimSpace(strings.ReplaceAll(out, "__FAIL__", "")), err)
	}
	return nil
}

// putAway ends a successful job: the old folders in PluginBackups go to the stick, or are deleted when there is none.
// want = the user was told "to the stick": then nothing is deleted without a good copy. Problems only leave the folder where it is.
func (s *server) putAway(dirs []string, want bool) {
	if len(dirs) == 0 {
		return
	}
	usb, err := s.findUSB()
	if err != nil || (usb == "" && want) {
		for _, d := range dirs {
			s.logf("err", "USB를 찾지 못해 이전 폴더를 지우지 않고 헤드유닛에 남김: %s", d)
		}
		return
	}
	for _, d := range dirs {
		if usb != "" {
			dst, err := s.copyToUSB(usb, d)
			if err != nil {
				s.logf("err", "%v — 이전 폴더를 지우지 않고 헤드유닛에 남김: %s", err, d)
				continue
			}
			s.info("이전 폴더를 USB에 백업함 (파일 비교 완료): %s", dst)
		}
		if err := s.hu.ok(`rm -rf "` + d + `"`); err != nil || s.hu.DirExists(d) {
			s.logf("err", "헤드유닛에서 지우지 못함: %s %v", d, err)
			continue
		}
		if usb == "" {
			s.info("USB가 없어 이전 폴더를 완전히 삭제함: %s", path.Base(d))
		}
	}
}
