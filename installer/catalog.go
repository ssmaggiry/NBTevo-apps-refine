package main

// Apps and versions: apps.json (which apps, where they go) and the GitHub Releases of the public repository
// (tag "<app>-v<version>"). Both are read at every start, so a new release needs no new installer.

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"time"
)

const (
	repo       = "ssmaggiry/NBTevo-apps-refine"
	catalogURL = "https://raw.githubusercontent.com/" + repo + "/main/apps.json"
)

var releaseAPI = "https://api.github.com/repos/" + repo + "/releases?per_page=100" // a var for the update test (-ldflags -X)

//go:embed apps.json
var embeddedCatalog []byte

type App struct {
	ID         string   `json:"id"`
	Name       string   `json:"name"`
	TagPrefix  string   `json:"tag_prefix"`  // "taxi-meter-v"
	PluginsDir string   `json:"plugins_dir"` // /var/opt/hmi/data/ID5/Plugins
	BackupDir  string   `json:"backup_dir"`  // default: next to plugins_dir, PluginBackups
	Plugins    []string `json:"plugins"`     // folders in the zip = folders in plugins_dir
	KeepExtra  bool     `json:"keep_extra"`  // copy installed files the package does not have (e.g. MHD's iDriveDeck workers)
	UsbRoot    bool     `json:"usb_root"`    // USB: unpack at the top of the stick (old "<plugin>_update/" packages), not in a folder
	DevOnly    bool     `json:"dev_only"`    // listed only when the development repository is set up
	Note       string   `json:"note"`

	// installer 1.1.0 and later (entries with these live in "more_apps", which 1.0.0 does not read)
	InstalledDir string   `json:"installed_dir"` // folder checked on the head unit (default plugins_dir/plugins[0])
	UsbOnly      bool     `json:"usb_only"`      // no SSH install or removal: save to PC/USB, install from the car's menu
	UsbName      string   `json:"usb_name"`      // folder name when saved, {version} replaced (default: the zip's name)
	UsbHint      string   `json:"usb_hint"`      // shown after saving to USB
	External     bool     `json:"external"`      // not ours (e.g. iDriveDeck): listed only when installed, no versions
	Removable    *bool    `json:"removable"`     // false: listed only, no [제거] (default true)
	Warn         string   `json:"warn"`          // shown before removal, followed by "그래도 삭제하시겠습니까?"
	Replaces     []string `json:"replaces"`      // plugin folders this app takes over (offered to tidy on install, restore on removal)

	// installer 1.2.0 and later: "carplay-advanced" = installed over SSH by the app's own install script (CPA Refine), as the car's
	// "USB에서 업데이트 설치" does; usb_only stays set for older installers (they keep the USB-only way). The commands are fixed in
	// this program (install_script.go), never taken from apps.json.
	SSHInstall string `json:"ssh_install"`

	// installer 1.3.0 and later: what the app does (one line each), a small footnote, a special notice (only when there is
	// something to know), and screen pictures (paths in this repository, "previews/<name>.png")
	About    []string `json:"about"`
	Footnote string   `json:"footnote"`
	Special  string   `json:"special"`
	Previews []string `json:"previews"`
}

func (a *App) scriptInstall() bool { return a.SSHInstall == "carplay-advanced" }

func (a *App) installedDir() string {
	if a.InstalledDir != "" {
		return a.InstalledDir
	}
	return a.PluginsDir + "/" + a.Plugins[0]
}

// 1.4.1: script-installed apps (CPA Refine) too, by their own script (uninstall_script.go); usb_only stays set for older installers
func (a *App) canRemove() bool {
	return (!a.UsbOnly || a.scriptInstall()) && (a.Removable == nil || *a.Removable)
}

type Catalog struct {
	InstallerTagPrefix string `json:"installer_tag_prefix"`
	Apps               []App  `json:"apps"`
	MoreApps           []App  `json:"more_apps"` // need installer 1.1.0+ (1.0.0 ignores this key)

	UsbData []UsbData `json:"usb_data"` // 1.7.0: not apps, files an app reads from a USB stick (usbdata.go)
}

func parseCatalog(b []byte) (Catalog, error) {
	var c Catalog
	if err := json.Unmarshal(b, &c); err != nil {
		return c, err
	}
	c.Apps = append(c.Apps, c.MoreApps...)
	c.MoreApps = nil
	var ok []App
	for _, a := range c.Apps {
		if a.ID == "" || len(a.Plugins) == 0 || (a.PluginsDir == "" && a.InstalledDir == "") {
			continue
		}
		ok = append(ok, a)
	}
	c.Apps = ok
	var data []UsbData
	for _, d := range c.UsbData {
		if safeName.MatchString(d.ID) && d.TagPrefix != "" {
			data = append(data, d)
		}
	}
	c.UsbData = data
	return c, nil
}

type Asset struct {
	Name   string `json:"name"`
	URL    string `json:"browser_download_url"`
	Size   int64  `json:"size"`
	Digest string `json:"digest"` // "sha256:<hex>", from GitHub
}

type Release struct {
	Tag        string  `json:"tag_name"`
	HTMLURL    string  `json:"html_url"`
	Draft      bool    `json:"draft"`
	Prerelease bool    `json:"prerelease"`
	Published  string  `json:"published_at"`
	Assets     []Asset `json:"assets"`
	Body       string  `json:"body"`
}

func (a *App) backupDir() string {
	if a.BackupDir != "" {
		return a.BackupDir
	}
	return path.Dir(a.PluginsDir) + "/PluginBackups"
}

func dataDir() string {
	d, err := os.UserConfigDir()
	if err != nil {
		d = "."
	}
	d = filepath.Join(d, "NBTevoInstaller")
	os.MkdirAll(filepath.Join(d, "cache"), 0o755)
	return d
}

var httpc = &http.Client{Timeout: 60 * time.Second}

func get(url string) ([]byte, error) { return getAuth(url, "", "") }

// getAuth: token for the private repository (sent to api.github.com only; a redirect to storage drops it), accept for raw files.
func getAuth(url, token, accept string) ([]byte, error) {
	req, _ := http.NewRequest("GET", url, nil)
	req.Header.Set("User-Agent", "NBTevo-installer/"+Version)
	if strings.Contains(url, "api.github.com") {
		req.Header.Set("Accept", "application/vnd.github+json")
		if token != "" {
			req.Header.Set("Authorization", "Bearer "+token)
		}
	}
	if accept != "" {
		req.Header.Set("Accept", accept)
	}
	resp, err := httpc.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 {
		return nil, fmt.Errorf("HTTP %d", resp.StatusCode)
	}
	return io.ReadAll(resp.Body)
}

// fetchCached gets url; on success it keeps a copy, on failure it uses the last copy (offline use).
func fetchCached(url, name string) ([]byte, bool, error) {
	p := filepath.Join(dataDir(), "cache", name)
	b, err := get(url)
	if err == nil {
		os.WriteFile(p, b, 0o644)
		return b, true, nil
	}
	if c, e := os.ReadFile(p); e == nil {
		return c, false, nil
	}
	return nil, false, err
}

func loadCatalog() (Catalog, bool) {
	if f := os.Getenv("NBTI_CATALOG_FILE"); f != "" { // tests: use a local apps.json
		b, _ := os.ReadFile(f)
		c, _ := parseCatalog(b)
		return c, true
	}
	b, online, err := fetchCached(catalogURL, "apps.json")
	if err == nil {
		if c, err := parseCatalog(b); err == nil && len(c.Apps) > 0 {
			return c, online
		}
	}
	c, _ := parseCatalog(embeddedCatalog)
	return c, false
}

func loadReleases() ([]Release, bool, error) {
	b, online, err := fetchCached(releaseAPI, "releases.json")
	if err != nil {
		return nil, false, err
	}
	var r []Release
	if err := json.Unmarshal(b, &r); err != nil {
		return nil, false, err
	}
	return r, online, nil
}

// version helpers
// isTest: "1.2.10_Test", a version that is still being tried in a car.
func isTest(v string) bool { return strings.HasSuffix(strings.TrimSpace(v), "_Test") }

// verParts reads the numbers; a test version's are those of the version it becomes.
func verParts(v string) []int {
	v = strings.TrimSuffix(strings.TrimPrefix(strings.TrimSpace(v), "v"), "_Test")
	var out []int
	for _, p := range strings.Split(v, ".") {
		n, err := strconv.Atoi(p)
		if err != nil {
			return nil
		}
		out = append(out, n)
	}
	return out
}

func verLess(a, b string) bool {
	pa, pb := verParts(a), verParts(b)
	for i := 0; i < len(pa) || i < len(pb); i++ {
		x, y := 0, 0
		if i < len(pa) {
			x = pa[i]
		}
		if i < len(pb) {
			y = pb[i]
		}
		if x != y {
			return x < y
		}
	}
	return isTest(a) && !isTest(b) // 1.2.10_Test comes before 1.2.10
}

// Package = one app's files from a release zip, checked.
type PkgFile struct {
	Rel  string // "TaxiMeter/libTaxiMeter.so"
	Data []byte
	Exec bool
}

type Package struct {
	Version string
	Files   []PkgFile
	Root    []PkgFile // ssh_install apps: every file of the release folder (plugin/ included), each checked against SHA256SUMS
}

// isScript: a shell script in a package (the car's own installer app carries hu-backup.ksh); it gets mode 755 as programs do.
func isScript(name string) bool {
	return strings.HasSuffix(name, ".ksh") || strings.HasSuffix(name, ".sh")
}

func isELF(b []byte) bool { return len(b) > 4 && string(b[:4]) == "\x7fELF" }

// openPackage reads <plugin>/... at the top of the zip (an old "<plugin>_update/" copy is ignored) and checks every
// file against a SHA256SUMS in the zip.
func openPackage(a App, zb []byte) (*Package, error) {
	zr, err := zip.NewReader(bytes.NewReader(zb), int64(len(zb)))
	if err != nil {
		return nil, fmt.Errorf("zip 파일이 아님: %v", err)
	}
	all := map[string][]byte{}
	for _, f := range zr.File {
		if f.FileInfo().IsDir() {
			continue
		}
		name := strings.TrimPrefix(path.Clean(strings.ReplaceAll(f.Name, "\\", "/")), "/")
		if strings.Contains(name, "..") {
			return nil, fmt.Errorf("잘못된 경로: %s", f.Name)
		}
		rc, err := f.Open()
		if err != nil {
			return nil, err
		}
		b, err := io.ReadAll(rc)
		rc.Close()
		if err != nil {
			return nil, err
		}
		all[name] = b
	}
	// The zip may hold one extra top folder (a zip of the unpacked folder): strip it when the plugins are under it.
	if _, ok := hasPlugin(all, a.Plugins[0], ""); !ok {
		for name := range all {
			if i := strings.Index(name, "/"); i > 0 {
				if _, ok := hasPlugin(all, a.Plugins[0], name[:i+1]); ok {
					stripped := map[string][]byte{}
					pre := name[:i+1]
					for n, b := range all {
						if strings.HasPrefix(n, pre) {
							stripped[strings.TrimPrefix(n, pre)] = b
						}
					}
					all = stripped
					break
				}
			}
		}
	}
	// checksums: every SHA256SUMS in the zip, paths taken relative to its folder
	sums := map[string]string{}
	for name, b := range all {
		if path.Base(name) != "SHA256SUMS" {
			continue
		}
		for _, line := range strings.Split(string(b), "\n") {
			fs := strings.Fields(line)
			if len(fs) != 2 {
				continue
			}
			// paths are relative to the SHA256SUMS: "MhdMaps_update/SHA256SUMS" lists "MhdMaps/x", the same files as the top "MhdMaps/x"
			rel := strings.TrimPrefix(fs[1], "*")
			sums[path.Clean(rel)] = strings.ToLower(fs[0])
		}
	}
	p := &Package{}
	for _, pl := range a.Plugins {
		if !safeName.MatchString(pl) {
			return nil, fmt.Errorf("잘못된 플러그인 이름: %s", pl)
		}
		n, ok := hasPlugin(all, pl, "")
		if !ok || n == 0 {
			return nil, fmt.Errorf("zip 안에 %s/ 폴더가 없음 — 이 앱의 배포 파일이 맞는지 확인하세요", pl)
		}
		hasManifest := false
		for name, b := range all {
			if !strings.HasPrefix(name, pl+"/") {
				continue
			}
			for _, part := range strings.Split(name, "/") {
				if !safeName.MatchString(part) {
					return nil, fmt.Errorf("허용되지 않는 파일 이름: %s", name)
				}
			}
			if want, ok := sums[name]; ok {
				got := sha256.Sum256(b)
				if hex.EncodeToString(got[:]) != want {
					return nil, fmt.Errorf("SHA-256이 맞지 않음: %s (파일이 손상됨)", name)
				}
			} else if len(sums) > 0 {
				return nil, fmt.Errorf("SHA256SUMS에 없는 파일: %s", name)
			}
			if strings.HasSuffix(name, ".manifest") {
				hasManifest = true
			}
			if (strings.HasSuffix(name, ".so") || !strings.Contains(path.Base(name), ".")) && path.Base(name) != "VERSION" && !isELF(b) {
				return nil, fmt.Errorf("ARM 실행 파일이 아님: %s", name)
			}
			p.Files = append(p.Files, PkgFile{Rel: name, Data: b, Exec: isELF(b) || isScript(name)})
		}
		if !hasManifest {
			return nil, fmt.Errorf("%s/ 안에 manifest가 없음", pl)
		}
	}
	if len(sums) == 0 {
		return nil, errors.New("zip 안에 SHA256SUMS가 없음")
	}
	if v, ok := all[a.Plugins[0]+"/VERSION"]; ok {
		p.Version = strings.TrimSpace(string(v))
	}
	if a.scriptInstall() {
		if _, ok := all["carplay-advanced.sh"]; !ok {
			return nil, errors.New("zip 안에 carplay-advanced.sh가 없음 — HUD Advanced 배포 파일이 맞는지 확인하세요")
		}
		for name, b := range all {
			for _, part := range strings.Split(name, "/") {
				if !safeName.MatchString(part) {
					return nil, fmt.Errorf("허용되지 않는 파일 이름: %s", name)
				}
			}
			if name != "SHA256SUMS" {
				want, ok := sums[name]
				if !ok {
					return nil, fmt.Errorf("SHA256SUMS에 없는 파일: %s", name)
				}
				got := sha256.Sum256(b)
				if hex.EncodeToString(got[:]) != want {
					return nil, fmt.Errorf("SHA-256이 맞지 않음: %s (파일이 손상됨)", name)
				}
			}
			p.Root = append(p.Root, PkgFile{Rel: name, Data: b, Exec: isELF(b) || isScript(name)})
		}
		sort.Slice(p.Root, func(i, j int) bool { return p.Root[i].Rel < p.Root[j].Rel })
	}
	sort.Slice(p.Files, func(i, j int) bool { return p.Files[i].Rel < p.Files[j].Rel })
	return p, nil
}

func hasPlugin(all map[string][]byte, pl, pre string) (int, bool) {
	n := 0
	for name := range all {
		if strings.HasPrefix(name, pre+pl+"/") {
			n++
		}
	}
	return n, n > 0
}

// matchApp finds the app a zip belongs to (for a zip the user picks).
func matchApp(c Catalog, zb []byte) (*App, *Package, error) {
	var firstErr error
	for i := range c.Apps {
		if c.Apps[i].External {
			continue
		}
		p, err := openPackage(c.Apps[i], zb)
		if err == nil {
			return &c.Apps[i], p, nil
		}
		if !strings.Contains(err.Error(), "폴더가 없음") {
			firstErr = err
		}
	}
	if firstErr == nil {
		firstErr = errNotListed
	}
	return nil, nil, firstErr
}
