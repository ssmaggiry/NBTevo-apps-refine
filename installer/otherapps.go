package main

// Installer 1.5.0: apps that are not in apps.json (a new app before its release), installed from their release zip and removed again.
// Only on a PC where the development repository's token is set (devOn): other users keep to the listed apps. Nothing about a single
// app is built in: the name, folder and connector ids come from the package's own manifest. (Until 1.4.2 this was a separate
// program, new-app-installer in the development repository.)

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"path"
	"regexp"
	"sort"
	"strings"
)

const (
	otherPluginsDir = "/var/opt/hmi/data/ID5/Plugins"
	maxZip          = 200 << 20
	maxImageZip     = 1024000 // the HMI shows no pictures at all from a larger *_ALL_Images.zip
)

// Every folder the HMI loads plugins from: a connector id or name must be free in all of them. On the car data/rw is a link to
// data/ID5 (the same folder), so scanPlugins skips a folder it has already read.
var scanDirs = []string{otherPluginsDir, "/var/opt/hmi/data/rw/Plugins", "/opt/hmi/ID5/data/ro/Plugins"}

// Packages that must not go into the car, by plugin folder.
var blocked = map[string]string{
	"DduDeck":     "설정 메뉴 버그가 있는 예전 DDU 파일입니다. 새 DDU zip을 받아서 고르세요",
	"CarPlayMenu": "HUD Advanced는 전용 설치 스크립트가 필요합니다. HUD Advanced 배포 zip을 그대로 고르세요",
}

var errNotListed = errors.New("목록에 있는 앱의 배포 zip이 아님")

type plugin struct {
	Name string
	IDs  []string // connector ids
}

type foundPlugin struct {
	plugin
	Dir, Version string
}

var (
	reComment = regexp.MustCompile(`(?s)<!--.*?-->`)
	reName    = regexp.MustCompile(`<name>\s*([^<\s]+)\s*</name>`)
	reFile    = regexp.MustCompile(`<file>\s*\{pluginDir\}/([^<\s]+)\s*</file>`)
	reDesc    = regexp.MustCompile(`<(?:DescFile|ImageDBFile)>\s*\{pluginDir\}/([^<\s]+)\s*</`)
	reID      = regexp.MustCompile(`<id>\s*([0-9]+)\s*</id>`)
)

func parseManifest(b []byte) (p plugin, file string, needs []string) {
	t := reComment.ReplaceAllString(string(b), "")
	if m := reName.FindStringSubmatch(t); m != nil {
		p.Name = m[1]
	}
	if m := reFile.FindStringSubmatch(t); m != nil {
		file = m[1]
	}
	for _, m := range reDesc.FindAllStringSubmatch(t, -1) {
		needs = append(needs, m[1])
	}
	for _, m := range reID.FindAllStringSubmatch(t, -1) {
		p.IDs = append(p.IDs, m[1])
	}
	return
}

// isARM: 32-bit little-endian ARM, what the head unit runs.
func isARM(b []byte) bool {
	return isELF(b) && len(b) > 20 && b[4] == 1 && b[5] == 1 && b[18] == 40 && b[19] == 0
}

func readZip(zb []byte) (map[string][]byte, error) {
	zr, err := zip.NewReader(bytes.NewReader(zb), int64(len(zb)))
	if err != nil {
		return nil, fmt.Errorf("zip 파일이 아님: %v", err)
	}
	all := map[string][]byte{}
	total := 0
	for _, f := range zr.File {
		if f.FileInfo().IsDir() {
			continue
		}
		name := strings.TrimPrefix(path.Clean(strings.ReplaceAll(f.Name, "\\", "/")), "/")
		if strings.Contains(name, "..") {
			return nil, fmt.Errorf("잘못된 경로: %s", f.Name)
		}
		if _, dup := all[name]; dup {
			return nil, fmt.Errorf("같은 파일이 두 번 들어 있음: %s", name)
		}
		rc, err := f.Open()
		if err != nil {
			return nil, err
		}
		b, err := io.ReadAll(io.LimitReader(rc, int64(maxZip-total)+1))
		rc.Close()
		if err != nil {
			return nil, err
		}
		if total += len(b); total > maxZip {
			return nil, errors.New("압축을 푼 크기가 너무 큼")
		}
		all[name] = b
	}
	return all, nil
}

// otherPackage is an unlisted app's zip, checked.
type otherPackage struct {
	Package
	Plugins []plugin
	Warn    []string
}

func openOther(zb []byte) (*otherPackage, error) {
	all, err := readZip(zb)
	if err != nil {
		return nil, err
	}
	// The release folder is the one holding SHA256SUMS: the top of the zip, or one folder down (a zip of the unpacked folder).
	base, found := "", false
	for name := range all {
		if path.Base(name) == "SHA256SUMS" && strings.Count(name, "/") <= 1 {
			if found {
				return nil, errors.New("SHA256SUMS가 여러 개 있음 — 앱 하나의 배포 zip을 고르세요")
			}
			base, found = strings.TrimSuffix(name, "SHA256SUMS"), true
		}
	}
	if !found {
		return nil, errors.New("zip 안에 SHA256SUMS가 없음 — 앱 배포 zip이 맞는지 확인하세요")
	}
	sums := map[string]string{}
	for _, line := range strings.Split(string(all[base+"SHA256SUMS"]), "\n") {
		if fs := strings.Fields(line); len(fs) == 2 {
			sums[path.Clean(strings.TrimPrefix(fs[1], "*"))] = strings.ToLower(fs[0])
		}
	}
	files := map[string][]byte{}
	dirs := map[string]bool{}
	for name, b := range all {
		if !strings.HasPrefix(name, base) {
			continue
		}
		rel := strings.TrimPrefix(name, base)
		files[rel] = b
		if ps := strings.Split(rel, "/"); len(ps) == 2 && strings.HasSuffix(ps[1], ".manifest") {
			dirs[ps[0]] = true
		}
	}
	for rel := range sums {
		if _, ok := files[rel]; !ok {
			return nil, fmt.Errorf("zip에 빠진 파일이 있음: %s", rel)
		}
	}
	if len(dirs) == 0 {
		return nil, errors.New("zip 안에 앱 폴더(<앱>/<앱>.manifest)가 없음")
	}
	p := &otherPackage{}
	var names []string
	for d := range dirs {
		names = append(names, d)
	}
	sort.Strings(names)
	for _, d := range names {
		if err := p.addPlugin(d, files, sums); err != nil {
			return nil, err
		}
	}
	p.Version = strings.TrimSpace(string(files[names[0]+"/VERSION"]))
	sort.Slice(p.Files, func(i, j int) bool { return p.Files[i].Rel < p.Files[j].Rel })
	return p, nil
}

func (p *otherPackage) addPlugin(d string, files map[string][]byte, sums map[string]string) error {
	if why := blocked[d]; why != "" {
		return fmt.Errorf("설치하면 안 되는 파일: %s", why)
	}
	manifests := 0
	var mf []byte
	for rel, b := range files {
		if !strings.HasPrefix(rel, d+"/") {
			continue
		}
		for _, part := range strings.Split(rel, "/") {
			if !safeName.MatchString(part) {
				return fmt.Errorf("허용되지 않는 파일 이름: %s", rel)
			}
		}
		want, ok := sums[rel]
		if !ok {
			return fmt.Errorf("SHA256SUMS에 없는 파일: %s", rel)
		}
		if got := sha256.Sum256(b); hex.EncodeToString(got[:]) != want {
			return fmt.Errorf("SHA-256이 맞지 않음: %s (파일이 손상됨)", rel)
		}
		bn := path.Base(rel)
		program := strings.HasSuffix(bn, ".so") || strings.HasSuffix(bn, "-qnx") || isELF(b)
		if program && !isARM(b) {
			return fmt.Errorf("헤드유닛용(ARM) 실행 파일이 아님: %s", rel)
		}
		if strings.HasSuffix(bn, "_ALL_Images.zip") && len(b) > maxImageZip {
			p.Warn = append(p.Warn, fmt.Sprintf("%s가 %d바이트라 한도(%d)를 넘음: 차에서 그림이 전부 안 나올 수 있음", bn, len(b), maxImageZip))
		}
		if strings.HasSuffix(bn, ".manifest") {
			manifests++
			mf = b
		}
		p.Files = append(p.Files, PkgFile{Rel: rel, Data: b, Exec: program || isScript(bn)})
	}
	if manifests != 1 {
		return fmt.Errorf("%s/ 안에 manifest가 %d개 있음 (하나여야 함)", d, manifests)
	}
	pl, file, needs := parseManifest(mf)
	if pl.Name != d {
		return fmt.Errorf("manifest의 앱 이름(%s)과 폴더 이름(%s)이 다름", pl.Name, d)
	}
	if len(pl.IDs) == 0 {
		return fmt.Errorf("%s: manifest에 앱 번호(커넥터 ID)가 없음", d)
	}
	if _, lib := files[d+"/lib"+file+".so"]; file == "" || !lib {
		return fmt.Errorf("%s: manifest가 가리키는 lib%s.so가 없음", d, file)
	}
	for _, n := range needs {
		if _, ok := files[d+"/"+n]; !ok {
			return fmt.Errorf("%s: manifest가 가리키는 %s가 없음", d, n)
		}
	}
	if v := strings.TrimSpace(string(files[d+"/VERSION"])); v == "" || len(v) > 20 {
		return fmt.Errorf("%s/VERSION이 없거나 잘못됨", d)
	}
	p.Plugins = append(p.Plugins, pl)
	return nil
}

// app: the package as an App, so that install (main.go) can take it like a listed one.
func (p *otherPackage) app() App {
	a := App{PluginsDir: otherPluginsDir, KeepExtra: true} // files the package does not have move along, as the apps' own USB update does
	for _, pl := range p.Plugins {
		a.Plugins = append(a.Plugins, pl.Name)
	}
	a.Name = strings.Join(a.Plugins, " + ")
	a.ID = "dir:" + a.Plugins[0]
	return a
}

// scanPlugins reads the manifest and VERSION of every plugin on the head unit.
func (h *HU) scanPlugins() ([]foundPlugin, error) {
	script := ""
	for i, d := range scanDirs {
		script += `dup=; here=$(cd "` + d + `" 2>/dev/null && pwd -P); `
		for _, e := range scanDirs[:i] {
			script += `if [ "` + d + `" -ef "` + e + `" ] 2>/dev/null; then dup=1; fi; ` +
				`if [ -n "$here" ] && [ "$here" = "$(cd "` + e + `" 2>/dev/null && pwd -P)" ]; then dup=1; fi; `
		}
		script += `[ -n "$dup" ] || for m in "` + d + `"/*/*.manifest; do if [ -f "$m" ]; then echo; echo "@@FILE $m"; cat "$m"; echo; echo "@@VER"; cat "${m%/*}/VERSION" 2>/dev/null; fi; done; `
	}
	out, err := h.sh(script+`echo; echo "@@END"`, nil)
	if err != nil {
		return nil, fmt.Errorf("설치된 앱을 읽지 못함: %v", err)
	}
	out = strings.ReplaceAll(out, "\r", "")
	i := strings.LastIndex(out, "\n@@END")
	if i < 0 {
		return nil, errors.New("설치된 앱 목록을 끝까지 읽지 못함")
	}
	var list []foundPlugin
	for _, part := range strings.Split(out[:i], "\n@@FILE ")[1:] {
		file, rest, _ := strings.Cut(part, "\n")
		body, ver, _ := strings.Cut(rest, "\n@@VER")
		f := foundPlugin{Dir: path.Dir(file), Version: strings.TrimSpace(ver)}
		f.plugin, _, _ = parseManifest([]byte(body))
		if f.Version == "" || len(f.Version) > 20 {
			f.Version = "?"
		}
		list = append(list, f)
	}
	return list, nil
}

// conflicts: another app that already has the package's folder, name or connector id.
func (p *otherPackage) conflicts(list []foundPlugin) []string {
	var out []string
	for _, pl := range p.Plugins {
		dst := otherPluginsDir + "/" + pl.Name
		for _, f := range list {
			if f.Dir == dst {
				if f.Name != pl.Name {
					out = append(out, fmt.Sprintf("%s 폴더를 다른 앱(%s)이 쓰고 있음", dst, f.Name))
				}
				continue // the same app: an update
			}
			if f.Name == pl.Name {
				out = append(out, "같은 이름의 앱이 다른 곳에 있음: "+f.Dir)
			}
			for _, a := range pl.IDs {
				for _, b := range f.IDs {
					if a == b {
						out = append(out, fmt.Sprintf("앱 번호 %s번을 %s이(가) 이미 쓰고 있음 (%s)", a, f.Name, f.Dir))
					}
				}
			}
		}
	}
	return out
}

// otherApps: the apps in the Plugins folder that apps.json does not have, for the remove tab.
func otherApps(listed []App, list []foundPlugin) (apps []App, installed map[string]string) {
	known := map[string]bool{}
	for _, a := range listed {
		known[path.Base(a.installedDir())] = true
		for _, pl := range a.Plugins {
			known[pl] = true
		}
	}
	installed = map[string]string{}
	for _, f := range list {
		n := path.Base(f.Dir)
		if known[n] || path.Dir(f.Dir) != otherPluginsDir || !safePath(f.Dir) || blocked[n] != "" && n != "DduDeck" {
			continue
		}
		id := "dir:" + n // the same id as its backups' group (appbackups.go)
		if _, dup := installed[id]; dup {
			continue
		}
		installed[id] = f.Version
		apps = append(apps, App{ID: id, Name: n, PluginsDir: otherPluginsDir, Plugins: []string{n}, External: true})
	}
	return
}

// devOn: the development repository is set up on this PC. Call with s.mu held.
func (s *server) devOn() bool { return s.devToken != "" && s.devRepo != "" }

// pickedZip: a zip chosen on the page and checked. The page asks with what is in it, then installs exactly this one.
type pickedZip struct {
	id    string
	file  string
	app   App
	pkg   *Package
	other *otherPackage // nil: a listed app
}

type zipView struct {
	ID        string   `json:"id"`
	Name      string   `json:"name"`
	Version   string   `json:"version"`
	Listed    bool     `json:"listed"`
	Script    bool     `json:"scriptInstall"`
	Installed string   `json:"installed"` // version on the head unit, "?" = without a version, "" = not there
	Numbers   []string `json:"numbers"`   // connector ids, unlisted apps only
	Warn      []string `json:"warn"`
}

func (s *server) checkZip(file string, zb []byte) (*zipView, error) {
	s.mu.Lock()
	c, dev := s.catalog, s.devOn()
	s.picked = nil
	s.mu.Unlock()
	z := &pickedZip{file: file}
	a, p, err := matchApp(c, zb)
	switch {
	case err == nil:
		if a.UsbOnly && !a.scriptInstall() {
			return nil, fmt.Errorf("%s 은(는) 인스톨러로 설치하지 않음 — 압축을 풀어 USB에 넣고 차에서 설치하세요", a.Name)
		}
		z.app, z.pkg = *a, p
	case !errors.Is(err, errNotListed):
		return nil, err
	case !dev:
		return nil, fmt.Errorf("%w (목록에 없는 앱은 [저장소 토큰]을 넣은 PC에서만 설치할 수 있음)", err)
	default:
		if z.other, err = openOther(zb); err != nil {
			return nil, err
		}
		z.app, z.pkg = z.other.app(), &z.other.Package
	}
	sum := sha256.Sum256(zb)
	z.id = hex.EncodeToString(sum[:])
	v := &zipView{ID: z.id, Name: z.app.Name, Version: z.pkg.Version, Listed: z.other == nil, Script: z.app.scriptInstall()}
	if z.other != nil {
		list, err := s.noConflict(z.other)
		if err != nil {
			return nil, err
		}
		for _, pl := range z.other.Plugins {
			v.Numbers = append(v.Numbers, pl.IDs...)
			for _, f := range list {
				if v.Installed == "" && f.Dir == otherPluginsDir+"/"+pl.Name {
					v.Installed = f.Version
				}
			}
		}
		v.Warn = z.other.Warn
	} else if s.hu.DirExists(z.app.installedDir()) {
		if v.Installed = s.installedVersion(z.app); v.Installed == "" {
			v.Installed = "?"
		}
	}
	s.mu.Lock()
	s.picked = z
	s.mu.Unlock()
	return v, nil
}

func (s *server) noConflict(p *otherPackage) ([]foundPlugin, error) {
	list, err := s.hu.scanPlugins()
	if err != nil {
		return nil, err
	}
	if c := p.conflicts(list); len(c) > 0 {
		return nil, errors.New("다른 앱과 겹쳐서 설치하지 않음: " + strings.Join(c, " / "))
	}
	return list, nil
}

func (s *server) installPicked(id string, wantUSB bool) error {
	s.mu.Lock()
	z := s.picked
	s.picked = nil
	dev := s.devOn()
	s.mu.Unlock()
	if z == nil || z.id != id {
		return errors.New("zip 파일을 다시 고르세요")
	}
	s.info("── %s: %s v%s 설치 시작 ──", z.file, z.app.Name, z.pkg.Version)
	s.info("zip 검사 통과 (SHA-256, ARM 실행 파일, manifest)")
	if z.other != nil {
		if !dev {
			return errors.New("목록에 없는 앱은 [저장소 토큰]을 넣은 PC에서만 설치할 수 있음")
		}
		if _, err := s.noConflict(z.other); err != nil {
			return err
		}
		s.info("목록에 없는 앱: 이름과 앱 번호가 다른 앱과 겹치지 않음")
	}
	if z.app.scriptInstall() {
		return s.installScript(z.app, z.pkg)
	}
	return s.install(z.app, z.pkg, false, wantUSB)
}
