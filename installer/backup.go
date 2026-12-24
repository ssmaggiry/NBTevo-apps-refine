package main

// Head unit backup (installer 1.4.0): HU Backup Tool v1.1 inside the installer. The head unit side is the tool's own
// hu_side.ksh, unchanged, run over the installer's SSH connection instead of plink. It copies the scope (hub/scope.txt:
// all of /fs/sda1/opt) to the USB stick in the head unit, hu-back/<date_time>/, and compares every copy with the original.
// The PC side (this file) does what the tool's PowerShell did: list, compare two backups, plan a restore, roll a failed
// restore back. The tool's FSC check against a PC copy is left out (that copy is unique to each car).

import (
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strings"
	"time"
)

//go:embed hub/hu_side.ksh
var hubKsh string

//go:embed hub/scope.txt
var hubScopeText string

// The backup tool's labels. The installer asks for none (1.4.0): its own backups are "other", which the tool v1.1 knows too.
var hubLabels = map[string]string{"pure": "직접 백업", "apps_ok": "직접 백업", "other": "직접 백업", "pre_restore": "복원 전 자동", "trash": "휴지통"}

var hubSteps = map[string]string{
	"pre": "1/4 복원 전 자동 백업", "trash": "2/4 백업 이후 생긴 파일을 USB 휴지통으로", "apply": "3/4 백업 상태로 되돌리기",
	"verify": "4/4 검증", "rollback": "자동 되돌리기", "untrash": "휴지통에서 되살리기", "compare": "현재 상태와 비교",
	"inventory": "파일 목록", "scan": "페어링 후보 찾기",
}

type hubScope struct{ full, pair, exclude, protect, inventory, scan []string }

func loadScope() (hubScope, string) {
	var s hubScope
	var out []string
	for _, l := range strings.Split(hubScopeText, "\n") {
		t := strings.TrimSpace(l)
		if t == "" || strings.HasPrefix(t, "#") {
			continue
		}
		k, v, ok := strings.Cut(t, " ")
		if !ok {
			continue
		}
		v = strings.TrimSpace(v)
		if len(v) > 1 {
			v = strings.TrimRight(v, "/")
		}
		m := map[string]*[]string{"full": &s.full, "pair": &s.pair, "exclude": &s.exclude, "protect": &s.protect, "inventory": &s.inventory, "scan": &s.scan}
		if p, ok := m[k]; ok {
			*p = append(*p, v)
			out = append(out, k+" "+v)
		}
	}
	return s, strings.Join(out, "\n")
}

func under(p string, roots []string) bool {
	for _, r := range roots {
		if p == r || strings.HasPrefix(p, r+"/") {
			return true
		}
	}
	return false
}

// ---- running hu_side.ksh ----

type hubResult struct {
	KV     map[string]string
	Blocks map[string][]string
	ST     map[string]string // path -> missing / changed / perm (preview)
	Tags   []string
	Result string
	Errors []string
}

func (r *hubResult) tags(prefix string) []string {
	var o []string
	for _, t := range r.Tags {
		if strings.HasPrefix(t, prefix) {
			o = append(o, t[len(prefix):])
		}
	}
	return o
}

func (r *hubResult) first(prefix string) string {
	if t := r.tags(prefix); len(t) > 0 {
		return t[0]
	}
	return ""
}

func (r *hubResult) err() error {
	if r.Result == "OK" {
		return nil
	}
	if len(r.Errors) > 0 {
		return errors.New(strings.Join(r.Errors, " / "))
	}
	return errors.New("헤드유닛 스크립트가 끝나지 않음")
}

func parseHub(text string) *hubResult {
	r := &hubResult{KV: map[string]string{}, Blocks: map[string][]string{}, ST: map[string]string{}}
	cur := ""
	for _, l := range strings.Split(text, "\n") {
		l = strings.TrimRight(l, "\r")
		if cur != "" {
			if l == "@@END "+cur {
				cur = ""
			} else {
				r.Blocks[cur] = append(r.Blocks[cur], l)
			}
			continue
		}
		switch {
		case strings.HasPrefix(l, "@@BEGIN "):
			cur = l[8:]
			r.Blocks[cur] = []string{}
		case strings.HasPrefix(l, "@@KV "):
			if k, v, ok := strings.Cut(l[5:], "="); ok {
				r.KV[k] = v
			}
		case strings.HasPrefix(l, "@@ST "):
			if p := strings.SplitN(l, " ", 3); len(p) == 3 {
				r.ST[p[2]] = p[1]
			}
		case strings.HasPrefix(l, "@@RESULT "):
			r.Result = strings.TrimSpace(l[9:])
		case strings.HasPrefix(l, "@@"):
			if strings.HasPrefix(l, "@@ERR ") {
				r.Errors = append(r.Errors, l[6:])
			}
			r.Tags = append(r.Tags, l)
		}
	}
	return r
}

func shq(v string) string { return "'" + strings.ReplaceAll(v, "'", `'\''`) + "'" }

func hubScript(action string, args []string, data map[string]string, stamp, vinHash, fw string) string {
	_, scopeText := loadScope()
	var b strings.Builder
	b.WriteString("HUB_ACTION=" + shq(action) + "\n")
	b.WriteString("HUB_STAMP=" + shq(stamp) + "\n")
	if vinHash != "" {
		b.WriteString("HUB_VINHASH=" + shq(vinHash) + "\n")
	}
	if fw != "" {
		b.WriteString("HUB_FW=" + shq(fw) + "\n")
	}
	for i, a := range args {
		fmt.Fprintf(&b, "HUB_ARG%d=%s\n", i+1, shq(a))
	}
	b.WriteString(strings.ReplaceAll(hubKsh, "\r\n", "\n"))
	b.WriteString("\nhub_init\n")
	all := map[string]string{"scope.txt": scopeText}
	for k, v := range data {
		all[k] = v
	}
	keys := make([]string, 0, len(all))
	for k := range all {
		keys = append(keys, k)
	}
	sort.Strings(keys)
	for _, k := range keys {
		if all[k] == "" {
			continue
		}
		b.WriteString(`cat > "$HUB_TMP/` + k + `" <<'HUB_EOF_DATA'` + "\n" + strings.ReplaceAll(all[k], "\r\n", "\n") + "\nHUB_EOF_DATA\n")
	}
	b.WriteString("hub_main\n")
	return b.String()
}

// hubWay finds how a script reaches hu-omap's ksh: straight through stdin (also via "on -f hu-omap"), or, where "on"
// does not pass stdin, written to /tmp on the node SSH landed on and run from hu-omap through /net/<node>.
func (h *HU) probeHub() error {
	if h.hubWay != "" {
		return nil
	}
	out, _ := h.raw(h.on+"/bin/ksh -s", []byte("print HUB_PROBE_$(uname -n)\n"))
	if strings.Contains(out, "HUB_PROBE_") {
		h.hubWay = "stdin"
		return nil
	}
	if h.on != "" {
		h.raw("cat > /tmp/hub_run.ksh", []byte("print HUB_PROBE_$(uname -n)\n"))
		out, _ = h.raw(h.on+"/bin/ksh /net/"+h.node+"/tmp/hub_run.ksh", nil)
		if strings.Contains(out, "HUB_PROBE_") {
			h.hubWay = "net"
			return nil
		}
	}
	return errors.New("헤드유닛(hu-omap)에서 백업 스크립트를 실행하지 못함")
}

func (s *server) hub(action string, args []string, data map[string]string, stamp string) (*hubResult, error) {
	if !s.hu.Connected() {
		return nil, errors.New("먼저 ① 헤드유닛에 연결하세요")
	}
	if err := s.hu.probeHub(); err != nil {
		return nil, err
	}
	if stamp == "" {
		stamp = time.Now().In(kst).Format("20060102_1504")
	}
	s.mu.Lock()
	vh, fw := s.vinHash, s.fw
	s.mu.Unlock()
	body := []byte(hubScript(action, args, data, stamp, vh, fw))
	lastProg := time.Time{}
	line := func(l string) {
		switch {
		case strings.HasPrefix(l, "@@STEP "):
			st := strings.SplitN(l[7:], " ", 2)
			name := hubSteps[st[0]]
			if name == "" {
				name = st[0]
			}
			if len(st) == 2 {
				name += " " + st[1]
			}
			s.info("· %s", name)
		case strings.HasPrefix(l, "@@PROG "):
			if time.Since(lastProg) > 5*time.Second { // a line every few seconds is enough
				lastProg = time.Now()
				s.setProgress(strings.TrimSpace(l[7:]))
			}
		case strings.HasPrefix(l, "@@WARN "):
			s.logf("err", "%s", l[7:])
		case strings.HasPrefix(l, "@@ERR "), strings.HasPrefix(l, "@@FAIL "), strings.HasPrefix(l, "@@VFAIL "):
			s.logf("err", "%s", l[2:])
		case strings.HasPrefix(l, "!! "), strings.HasPrefix(l, "~~ "):
			s.logf("err", "%s", l)
		case strings.HasPrefix(l, "-- "):
			s.info("%s", l)
		}
	}
	var out string
	var err error
	if s.hu.hubWay == "net" {
		if _, err = s.hu.raw("cat > /tmp/hub_run.ksh", body); err != nil {
			return nil, fmt.Errorf("스크립트를 올리지 못함: %v", err)
		}
		out, err = s.hu.rawStream(s.hu.on+"/bin/ksh /net/"+s.hu.node+"/tmp/hub_run.ksh", nil, line)
	} else {
		out, err = s.hu.rawStream(s.hu.on+"/bin/ksh -s", body, line)
	}
	s.setProgress("")
	r := parseHub(out)
	if r.Result == "" {
		r.Result = "FAIL"
		if err != nil {
			r.Errors = append(r.Errors, err.Error())
		}
	}
	return r, nil
}

// ---- what the page shows ----

type hubBackup struct {
	Name     string `json:"name"`
	When     string `json:"when"`
	Label    string `json:"label"`
	Files    string `json:"files"`
	Errors   string `json:"errors"`
	Warnings string `json:"warnings"`
	Complete bool   `json:"complete"`
	Car      string `json:"car"`      // "this", "other", "none" (no VIN in the backup: HU Backup Tool v1.1 or VIN not found)
	Firmware string `json:"firmware"` // HMI version line when it was made, "" = not recorded
	FwOther  bool   `json:"fwOther"`  // not known to be the firmware the head unit has now: not restorable
	vin      string
}

type planView struct {
	Apply    int      `json:"apply"`
	Missing  int      `json:"missing"`
	Changed  int      `json:"changed"`
	Perm     int      `json:"perm"`
	Groups   []string `json:"groups"`
	New      int      `json:"new"`
	NewTop   int      `json:"newTop"`
	NewGroup []string `json:"newGroups"`
	Blocked  int      `json:"blocked"`
}

type backupState struct {
	Read     bool                `json:"read"`    // the stick was read since connecting
	VinTail  string              `json:"vinTail"` // last 7 characters of this car's VIN ("" = not found)
	VinSrc   string              `json:"vinSrc"`
	USB      string              `json:"usb"`
	FreeGB   string              `json:"freeGB"`
	Compare  string              `json:"compare"`
	List     []hubBackup         `json:"list"`
	Trash    []string            `json:"trash"`
	Plan     string              `json:"plan"`  // backup the restore plan is for
	Plans    map[string]planView `json:"plans"` // "full", "pair"
	Recheck  string              `json:"recheck"`
	Progress string              `json:"progress"`
}

type planItem struct {
	t, p, line, code string
}

type restorePlan struct {
	apply   []planItem
	new     []string
	top     []string
	blocked []string
}

type lastRestore struct {
	Backup  string   `json:"backup"`
	Mode    string   `json:"mode"`
	Time    string   `json:"time"`
	Checked bool     `json:"checked"`
	Paths   []string `json:"paths"`
}

func lastRestorePath() string { return filepath.Join(dataDir(), "last_restore.json") }
func reportDir() string       { return filepath.Join(saveRoot(), "HU 백업 보고서") }

func readLastRestore() (lastRestore, bool) {
	var lr lastRestore
	b, err := os.ReadFile(lastRestorePath())
	if err != nil || json.Unmarshal(b, &lr) != nil {
		return lr, false
	}
	return lr, true
}

func (s *server) setProgress(p string) {
	s.mu.Lock()
	s.bk.Progress = p
	s.mu.Unlock()
}

// backupView: call with s.mu held
func (s *server) backupView() backupState {
	v := s.bk
	v.Recheck = ""
	if lr, ok := readLastRestore(); ok && !lr.Checked {
		v.Recheck = lr.Backup
	}
	return v
}

func fmtBackupName(n string) string {
	if len(n) >= 13 && n[8] == '_' {
		return n[0:4] + "-" + n[4:6] + "-" + n[6:8] + " " + n[9:11] + ":" + n[11:13] + n[13:]
	}
	return n
}

func groupSummary(paths []string, max int) []string {
	h := map[string]int{}
	for _, x := range paths {
		parts := strings.Split(strings.TrimPrefix(x, "/"), "/")
		if len(parts) > 4 {
			parts = parts[:4]
		}
		h["/"+strings.Join(parts, "/")]++
	}
	keys := make([]string, 0, len(h))
	for k := range h {
		keys = append(keys, k)
	}
	sort.Slice(keys, func(i, j int) bool {
		if h[keys[i]] != h[keys[j]] {
			return h[keys[i]] > h[keys[j]]
		}
		return keys[i] < keys[j]
	})
	var o []string
	for i, k := range keys {
		if i == max {
			o = append(o, fmt.Sprintf("  ... 외 %d개 폴더", len(keys)-max))
			break
		}
		o = append(o, fmt.Sprintf("  %6d개  %s", h[k], k))
	}
	return o
}

// ---- the car's VIN: a backup is restored only onto the car it was made on ----

// Files that hold the VIN on an NBT Evo (FSC store first; FSCs are bound to the VIN). Read as bytes, searched on the PC.
var vinFiles = []string{
	"/fs/sda1/opt/sys/persistence/early/pers_NBTCarHUSwt",
	"/fs/sda1/opt/sys/persistence/early/pers_NBTCarHUSignature",
	"/fs/sda1/opt/hmi/data/ID5/reg_hu.efs.ffs",
	"/fs/sda1/opt/hmi/data/ID5/reg_hu.efs.ffs.0",
	"/fs/sda1/opt/hmi/data/ID5/reg_hu.efs.ffs.1",
}

// A BMW group VIN: W + 16 VIN characters (no I, O, Q).
var vinRe = regexp.MustCompile(`W[A-HJ-NPR-Z0-9]{16}`)

// findFirmware: the HMI version line, kept in each backup. A backup made with another firmware is not restored: it holds coding and
// settings that belong to that firmware.
func (s *server) findFirmware() {
	out, _ := s.hu.sh("cat /opt/hmi/ID5/data/ro/version.txt 2>/dev/null", nil)
	fw := cleanFirmware(out)
	s.mu.Lock()
	s.fw = fw
	s.mu.Unlock()
	if fw == "" {
		s.logf("err", "헤드유닛의 펌웨어 버전을 읽지 못함 — 백업은 되지만 복원은 할 수 없습니다")
	}
}

func cleanFirmware(text string) string {
	l, _, _ := strings.Cut(strings.TrimSpace(strings.ReplaceAll(text, "\r", "\n")), "\n")
	l = strings.Join(strings.Fields(strings.Map(func(r rune) rune {
		if r < 32 || r > 126 || r == '|' {
			return ' '
		}
		return r
	}, l)), " ")
	return l[:min(len(l), 100)]
}

func vinHashOf(vin string) string {
	h := sha256.Sum256([]byte("nbtevo-hub-vin:" + vin))
	return hex.EncodeToString(h[:])
}

// findVIN: the VIN seen most often in the first file that has one. Only its hash leaves this PC's memory.
func (s *server) findVIN() {
	s.mu.Lock()
	done := s.vinHash != "" || s.bk.VinSrc != ""
	s.mu.Unlock()
	if done {
		return
	}
	for _, f := range vinFiles {
		out, err := s.hu.sh("cat "+f+" 2>/dev/null", nil)
		if err != nil && out == "" {
			continue
		}
		n := map[string]int{}
		best := ""
		for _, v := range vinRe.FindAllString(out, -1) {
			n[v]++
			if best == "" || n[v] > n[best] {
				best = v
			}
		}
		if best != "" {
			s.mu.Lock()
			s.vinHash, s.bk.VinTail, s.bk.VinSrc = vinHashOf(best), best[10:], f
			s.mu.Unlock()
			s.info("차대번호 확인: 끝 7자리 %s (%s)", best[10:], f)
			return
		}
	}
	s.mu.Lock()
	s.bk.VinSrc = "-"
	s.mu.Unlock()
	s.logf("err", "헤드유닛에서 차대번호를 찾지 못함 — 백업은 되지만 이 인스톨러로 복원은 할 수 없습니다")
}

// ---- actions (each runs as a job) ----

func (s *server) backupRead() error {
	if !s.hu.Connected() {
		return errors.New("먼저 ① 헤드유닛에 연결하세요")
	}
	s.findVIN()
	s.findFirmware()
	e, err := s.hub("env", nil, nil, "")
	if err != nil {
		return err
	}
	if err := e.err(); err != nil {
		return err
	}
	free := "?"
	var kb float64
	if _, err := fmt.Sscanf(e.KV["avail_kb"], "%f", &kb); err == nil {
		free = fmt.Sprintf("%.1f", kb/1048576)
	}
	cmpNames := map[string]string{"cmp": "바이트 비교(cmp)", "diff": "바이트 비교(diff)", "hash": "해시(" + e.KV["hash"] + ")", "size": "크기만(약함)"}
	cmp := cmpNames[e.KV["compare"]]
	if cmp == "" {
		cmp = e.KV["compare"]
	}
	for _, t := range e.tags("@@ROOT ") {
		p := strings.SplitN(t, " ", 3)
		if len(p) == 3 && p[1] == "missing" {
			s.info("범위 [%s] 없음(건너뜀): %s", p[0], p[2])
		}
	}
	usb := e.KV["usb"]
	if usb == "" || usb == "none" {
		s.mu.Lock()
		s.bk = backupState{Read: true, USB: "", Compare: cmp, VinTail: s.bk.VinTail, VinSrc: s.bk.VinSrc}
		s.mu.Unlock()
		return errors.New("헤드유닛에서 USB를 찾지 못함 — 헤드유닛에 USB를 꽂고 몇 초 뒤 [USB 다시 읽기]")
	}
	if e.KV["compare"] == "size" {
		s.logf("err", "헤드유닛에 cmp·diff·해시 명령이 없어 파일 크기로만 검증합니다")
	}
	l, err := s.hub("list", nil, nil, "")
	if err != nil {
		return err
	}
	if err := l.err(); err != nil {
		return err
	}
	var list []hubBackup
	for _, b := range l.tags("@@BK ") {
		f := strings.Split(b, "|")
		if len(f) < 6 {
			continue
		}
		x := hubBackup{Name: f[0], When: fmtBackupName(f[0]), Label: f[1], Files: f[2], Errors: f[3], Warnings: f[4], Complete: f[5] == "1", Car: "none"}
		if len(f) > 6 && f[6] != "" {
			x.vin, x.Car = f[6], "other"
			s.mu.Lock()
			if f[6] == s.vinHash {
				x.Car = "this"
			}
			s.mu.Unlock()
		}
		x.FwOther = true
		if len(f) > 7 {
			x.Firmware = strings.TrimSpace(f[7])
			s.mu.Lock()
			x.FwOther = x.Firmware == "" || x.Firmware != s.fw
			s.mu.Unlock()
		}
		list = append(list, x)
	}
	sort.Slice(list, func(i, j int) bool { return list[i].Name > list[j].Name })
	s.mu.Lock()
	s.bk = backupState{Read: true, USB: usb, FreeGB: free, Compare: cmp, List: list, Trash: l.tags("@@TR "), VinTail: s.bk.VinTail, VinSrc: s.bk.VinSrc}
	s.mu.Unlock()
	s.info("USB %s · 빈 공간 %s GB · 백업 %d개 · 검증 방식 %s", usb, free, len(list), cmp)
	return nil
}

func (s *server) backupRun() error {
	_, scopeText := loadScope()
	s.info("백업 시작 · 범위 %s", strings.ReplaceAll(scopeText, "\n", ", "))
	r, err := s.hub("backup", []string{"other"}, nil, "")
	if err != nil {
		return err
	}
	dir := r.first("@@DIR ")
	if need, avail := r.KV["need_kb"], r.KV["avail_kb"]; need != "" {
		s.info("백업 크기 약 %s KB / USB 빈 공간 %s KB", need, avail)
	}
	if err := r.err(); err != nil {
		s.backupRead()
		return err
	}
	kv := r.KV
	lvl := "ok"
	if kv["errors"] != "0" {
		lvl = "err"
	}
	s.logf(lvl, "백업 완료 → USB/hu-back/%s · 파일 %s · 폴더 %s · 링크 %s · 오류 %s · 경고 %s · 건너뜀 %s",
		dir, kv["files"], kv["dirs"], kv["links"], kv["errors"], kv["warnings"], kv["skipped"])
	if kv["warnings"] != "0" {
		s.info("경고(~~)는 복사하는 동안 내용이 바뀐 파일입니다(로그 등)")
	}
	return s.backupRead()
}

func (s *server) readIndex(name string) (map[string]string, error) {
	r, err := s.hub("cat", []string{name + "/index.tsv", "idx"}, nil, "")
	if err != nil {
		return nil, err
	}
	if err := r.err(); err != nil {
		return nil, fmt.Errorf("%s 목록을 읽지 못함: %v", name, err)
	}
	m := map[string]string{}
	for _, l := range r.Blocks["idx"] {
		if f := strings.Split(l, "\t"); len(f) >= 8 {
			m[f[7]] = l
		}
	}
	return m, nil
}

func writeReport(name, text string) (string, error) {
	os.MkdirAll(reportDir(), 0o755)
	p := filepath.Join(reportDir(), name)
	return p, os.WriteFile(p, append([]byte("\xEF\xBB\xBF"), strings.ReplaceAll(text, "\n", "\r\n")...), 0o644)
}

func (s *server) backupCompare(a, b string) error {
	if a > b {
		a, b = b, a
	}
	labelOf := map[string]string{}
	s.mu.Lock()
	for _, x := range s.bk.List {
		labelOf[x.Name] = hubLabels[x.Label]
	}
	s.mu.Unlock()
	s.info("두 백업 비교: %s ↔ %s", fmtBackupName(a), fmtBackupName(b))
	ma, err := s.readIndex(a)
	if err != nil {
		return err
	}
	mb, err := s.readIndex(b)
	if err != nil {
		return err
	}
	var added, removed, changed []string
	for p, lb := range mb {
		la, ok := ma[p]
		if !ok {
			added = append(added, p)
			continue
		}
		fa, fb := strings.Split(la, "\t"), strings.Split(lb, "\t")
		var why []string
		if fa[0] != fb[0] {
			why = append(why, "종류")
		}
		if fa[5] != fb[5] || (fa[0] == "l" && fa[6] != fb[6]) {
			why = append(why, "내용")
		}
		if len(fa[1]) > 1 && len(fb[1]) > 1 && fa[1][1:] != fb[1][1:] {
			why = append(why, "권한")
		}
		if fa[2] != fb[2] || fa[3] != fb[3] {
			why = append(why, "소유자")
		}
		if len(why) > 0 {
			changed = append(changed, fmt.Sprintf("[%s] %s", strings.Join(why, ","), p))
		}
	}
	for p := range ma {
		if _, ok := mb[p]; !ok {
			removed = append(removed, p)
		}
	}
	sort.Strings(added)
	sort.Strings(removed)
	sort.Strings(changed)
	var t strings.Builder
	t.WriteString("두 백업 비교\n")
	fmt.Fprintf(&t, "  이전: %s %s\n  이후: %s %s\n\n", fmtBackupName(a), labelOf[a], fmtBackupName(b), labelOf[b])
	fmt.Fprintf(&t, "요약: 새로 생김 %d · 바뀜 %d · 없어짐 %d\n\n", len(added), len(changed), len(removed))
	t.WriteString("[바뀐 기존 파일] - 앱 설치로 바뀐 시스템 파일은 여기에 나옵니다\n")
	for _, x := range changed {
		t.WriteString("  " + x + "\n")
	}
	t.WriteString("\n[새로 생긴 항목 - 폴더별]\n")
	for _, x := range groupSummary(added, 40) {
		t.WriteString(x + "\n")
	}
	t.WriteString("\n[없어진 항목]\n")
	for _, x := range removed {
		t.WriteString("  " + x + "\n")
	}
	t.WriteString("\n[새로 생긴 항목 - 전체]\n")
	for _, x := range added {
		t.WriteString("  " + x + "\n")
	}
	p, err := writeReport("compare_"+a+"_vs_"+b+".txt", t.String())
	if err != nil {
		return err
	}
	s.logf("ok", "비교 완료: 새로 생김 %d · 바뀜 %d · 없어짐 %d → %s", len(added), len(changed), len(removed), p)
	openBrowser(p)
	return nil
}

// ---- restore ----

var orderT = map[string]int{"d": 0, "f": 1, "l": 2}

func makePlan(r *hubResult, sc hubScope, mode string) *restorePlan {
	roots := sc.full
	if mode == "pair" {
		roots = sc.pair
	}
	pl := &restorePlan{}
	for _, line := range r.Blocks["index"] {
		f := strings.Split(line, "\t")
		if len(f) < 8 {
			continue
		}
		if code, ok := r.ST[f[7]]; ok && under(f[7], roots) {
			pl.apply = append(pl.apply, planItem{t: f[0], p: f[7], line: line, code: code})
		}
	}
	sort.SliceStable(pl.apply, func(i, j int) bool {
		a, b := pl.apply[i], pl.apply[j]
		if orderT[a.t] != orderT[b.t] {
			return orderT[a.t] < orderT[b.t]
		}
		return a.p < b.p
	})
	if mode != "full" {
		return pl
	}
	inB := map[string]bool{}
	for _, x := range r.Blocks["inv_backup"] {
		inB[x] = true
	}
	ns := map[string]bool{}
	for _, x := range r.Blocks["inv_now"] {
		if x != "" && !inB[x] && !under(x, sc.exclude) && !under(x, sc.protect) {
			pl.new = append(pl.new, x)
			ns[x] = true
		}
	}
	keep := append(append([]string{}, sc.exclude...), sc.protect...)
	for _, x := range pl.new {
		top := true
		for q := x; strings.LastIndex(q, "/") > 0; {
			q = q[:strings.LastIndex(q, "/")]
			if ns[q] {
				top = false
				break
			}
		}
		if !top {
			continue
		}
		blocked := false
		for _, k := range keep {
			if strings.HasPrefix(k, x+"/") {
				blocked = true
			}
		}
		if blocked {
			pl.blocked = append(pl.blocked, x)
		} else {
			pl.top = append(pl.top, x)
		}
	}
	return pl
}

func (pl *restorePlan) view() planView {
	v := planView{Apply: len(pl.apply), New: len(pl.new), NewTop: len(pl.top), Blocked: len(pl.blocked)}
	var ps []string
	for _, a := range pl.apply {
		ps = append(ps, a.p)
		switch a.code {
		case "missing":
			v.Missing++
		case "changed":
			v.Changed++
		case "perm":
			v.Perm++
		}
	}
	v.Groups = groupSummary(ps, 12)
	v.NewGroup = groupSummary(pl.new, 12)
	return v
}

func (s *server) restorePreview(name string) error {
	s.mu.Lock()
	var bk *hubBackup
	for i := range s.bk.List {
		if s.bk.List[i].Name == name {
			bk = &s.bk.List[i]
		}
	}
	s.mu.Unlock()
	if bk == nil {
		return errors.New("백업을 찾지 못함 — [USB 다시 읽기]")
	}
	if !bk.Complete {
		return errors.New("미완료 백업은 복원할 수 없음")
	}
	switch bk.Car {
	case "other":
		return errors.New("다른 차의 백업입니다 (차대번호가 다름) — 복원할 수 없습니다")
	case "none":
		return errors.New("차대번호 정보가 없는 백업입니다 (예전 백업 툴로 만든 백업 등) — 이 인스톨러로 새로 백업한 것만 복원할 수 있습니다")
	}
	if bk.FwOther && bk.Firmware == "" {
		return errors.New("펌웨어 버전이 없는 백업입니다 — 새로 백업한 것만 복원할 수 있습니다")
	}
	if bk.FwOther {
		s.mu.Lock()
		fw := s.fw
		s.mu.Unlock()
		if fw == "" {
			return errors.New("헤드유닛의 펌웨어 버전을 읽지 못해 같은지 확인할 수 없음 — 복원할 수 없습니다")
		}
		return fmt.Errorf("다른 펌웨어에서 만든 백업입니다 — 복원할 수 없습니다 (백업: %s, 지금: %s)", bk.Firmware, fw)
	}
	s.info("복원 준비: 지금 상태와 백업 %s 비교 중 (몇 분 걸릴 수 있음)", bk.When)
	r, err := s.hub("preview", []string{name}, nil, "")
	if err != nil {
		return err
	}
	if err := r.err(); err != nil {
		return err
	}
	sc, _ := loadScope()
	full, pair := makePlan(r, sc, "full"), makePlan(r, sc, "pair")
	s.mu.Lock()
	s.plans = map[string]*restorePlan{"full": full, "pair": pair}
	s.bk.Plan = name
	s.bk.Plans = map[string]planView{"full": full.view(), "pair": pair.view()}
	s.mu.Unlock()
	s.logf("ok", "비교 끝: 되돌릴 항목 %d개, 백업 이후 생긴 항목 %d개 — 아래에서 복원 방법을 고르세요", len(full.apply), len(full.new))
	return nil
}

func (s *server) planReport(mode, apps string) (string, error) {
	s.mu.Lock()
	pl, name := s.plans[mode], s.bk.Plan
	s.mu.Unlock()
	if pl == nil {
		return "", errors.New("먼저 [복원 준비]를 하세요")
	}
	var t strings.Builder
	fmt.Fprintf(&t, "복원 계획 - 백업 %s\n", fmtBackupName(name))
	m, a := "전체", "남겨 두기"
	if mode == "pair" {
		m = "페어링만"
	}
	if apps == "delete" {
		a = "삭제(USB 휴지통으로)"
	}
	fmt.Fprintf(&t, "범위: %s  /  백업 이후 생긴 파일: %s\n\n", m, a)
	fmt.Fprintf(&t, "[백업 상태로 되돌릴 항목] %d개  (missing=없어짐, changed=내용 바뀜, perm=권한만 바뀜)\n", len(pl.apply))
	for _, x := range pl.apply {
		fmt.Fprintf(&t, "  %-8s %s\n", x.code, x.p)
	}
	fmt.Fprintf(&t, "\n[백업 이후 생긴 파일·폴더] %d개  (최상위 %d개)\n", len(pl.new), len(pl.top))
	for _, x := range pl.top {
		t.WriteString("  " + x + "\n")
	}
	if len(pl.blocked) > 0 {
		t.WriteString("\n[보호 폴더가 안에 있어 지우지 않는 항목]\n")
		for _, x := range pl.blocked {
			t.WriteString("  " + x + "\n")
		}
	}
	return writeReport("restore_plan_"+time.Now().In(kst).Format("20060102_150405")+".txt", t.String())
}

func (s *server) restoreRun(mode, apps string) error {
	s.mu.Lock()
	pl, name := s.plans[mode], s.bk.Plan
	s.mu.Unlock()
	if pl == nil || name == "" {
		return errors.New("먼저 [복원 준비]를 하세요")
	}
	ok := false
	s.mu.Lock()
	for _, x := range s.bk.List {
		ok = ok || (x.Name == name && x.Car == "this" && x.vin == s.vinHash && s.vinHash != "" && !x.FwOther)
	}
	s.mu.Unlock()
	if !ok {
		return errors.New("이 차, 이 펌웨어의 백업인지 확인하지 못함 — 복원하지 않습니다")
	}
	var trash []string
	if mode == "full" && apps == "delete" {
		trash = pl.top
	}
	if len(pl.apply) == 0 && len(trash) == 0 {
		return errors.New("되돌릴 내용이 없음 — 이미 백업과 같은 상태")
	}
	lines := make([]string, len(pl.apply))
	for i, a := range pl.apply {
		lines[i] = a.line
	}
	stamp := time.Now().In(kst).Format("20060102_1504")
	s.info("복원 시작: 범위 %s, 백업 이후 파일 %s, 되돌릴 항목 %d, 휴지통으로 %d", mode, apps, len(pl.apply), len(trash))
	res, err := s.hub("restore", []string{name, stamp, stamp}, map[string]string{"apply.tsv": strings.Join(lines, "\n"), "trash.txt": strings.Join(trash, "\n")}, stamp)
	if err != nil {
		return err
	}
	if res.Result == "OK" {
		paths := make([]string, len(pl.apply))
		for i, a := range pl.apply {
			paths[i] = a.p
		}
		b, _ := json.MarshalIndent(lastRestore{Backup: name, Mode: mode, Time: time.Now().In(kst).Format(time.RFC3339), Paths: paths}, "", "  ")
		os.WriteFile(lastRestorePath(), b, 0o644)
		s.mu.Lock()
		s.plans, s.bk.Plan, s.bk.Plans = nil, "", nil
		s.mu.Unlock()
		s.logf("ok", "복원·검증 완료. 15초쯤 기다린 뒤(기록 대기) ③ [헤드유닛 재시작]을 누르세요. 다시 켜지면 연결해서 [복원 재확인]")
		s.backupRead()
		return nil
	}
	// failed: put back what was touched, from the automatic pre-restore backup
	s.logf("err", "복원 실패: %v", res.err())
	pre, td := res.first("@@PRE "), res.first("@@TRASHDIR ")
	if pre == "" {
		s.backupRead()
		return errors.New("복원 전 자동 백업 단계에서 멈춤 — 헤드유닛은 바뀌지 않았음")
	}
	aff := append(res.tags("@@APPLIED "), res.tags("@@FAIL ")...)
	s.info("자동 되돌리기 시작 (복원 전 백업 %s)", pre)
	pidx, err := s.readIndex(pre)
	if err != nil {
		return fmt.Errorf("복원 전 백업 목록을 읽지 못해 되돌리지 못함. 재시작하지 마세요. 복원 전 백업: %s", pre)
	}
	var rb, rm []string
	for _, p := range aff {
		if l, ok := pidx[p]; ok {
			rb = append(rb, l)
		} else {
			rm = append(rm, p)
		}
	}
	sort.SliceStable(rb, func(i, j int) bool {
		ti, tj := orderT[rb[i][:1]], orderT[rb[j][:1]]
		if ti != tj {
			return ti < tj
		}
		return strings.Split(rb[i], "\t")[7] < strings.Split(rb[j], "\t")[7]
	})
	r2, err := s.hub("rollback", []string{pre, td}, map[string]string{"apply.tsv": strings.Join(rb, "\n"), "remove.txt": strings.Join(rm, "\n")}, "")
	s.backupRead()
	if err == nil && r2.Result == "OK" {
		return errors.New("복원 중 오류가 나서 복원 전 상태로 되돌렸습니다. 재시작하지 않아도 됩니다 (위의 FAIL·VFAIL 줄 참고)")
	}
	return fmt.Errorf("복원도, 자동 되돌리기도 완전히 끝나지 않았습니다. 재시작하지 마세요. 복원 전 백업: %s", pre)
}

func (s *server) restoreRecheck() error {
	lr, ok := readLastRestore()
	if !ok || lr.Checked {
		return errors.New("재확인할 복원이 없음")
	}
	s.info("직전 복원(%s)이 재시작 뒤에도 그대로인지 확인 중", fmtBackupName(lr.Backup))
	r, err := s.hub("preview", []string{lr.Backup}, nil, "")
	if err != nil {
		return err
	}
	if err := r.err(); err != nil {
		return err
	}
	var still []string
	for _, p := range lr.Paths {
		if c, ok := r.ST[p]; ok {
			still = append(still, "  "+c+" "+p)
		}
	}
	lr.Checked = true
	b, _ := json.MarshalIndent(lr, "", "  ")
	os.WriteFile(lastRestorePath(), b, 0o644)
	if len(still) == 0 {
		s.logf("ok", "재확인: 복원한 파일 %d개가 재시작 뒤에도 모두 그대로입니다", len(lr.Paths))
		return nil
	}
	p, _ := writeReport("restore_recheck_"+time.Now().In(kst).Format("20060102_150405")+".txt", "재시작 뒤 다시 바뀐 파일\n"+strings.Join(still, "\n")+"\n")
	s.logf("err", "재확인: %d개 파일이 재시작 뒤 다시 바뀜 (헤드유닛이 꺼지면서 덮어쓴 것일 수 있음) → %s", len(still), p)
	openBrowser(p)
	return nil
}

func (s *server) emptyTrash() error {
	r, err := s.hub("emptytrash", nil, nil, "")
	if err != nil {
		return err
	}
	if err := r.err(); err != nil {
		return err
	}
	s.logf("ok", "USB 휴지통을 비움")
	return s.backupRead()
}
