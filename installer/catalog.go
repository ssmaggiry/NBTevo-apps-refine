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
	releaseAPI = "https://api.github.com/repos/" + repo + "/releases?per_page=100"
)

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
	Note       string   `json:"note"`
}

type Catalog struct {
	InstallerTagPrefix string `json:"installer_tag_prefix"`
	Apps               []App  `json:"apps"`
}

type Asset struct {
	Name string `json:"name"`
	URL  string `json:"browser_download_url"`
	Size int64  `json:"size"`
}

type Release struct {
	Tag        string  `json:"tag_name"`
	HTMLURL    string  `json:"html_url"`
	Draft      bool    `json:"draft"`
	Prerelease bool    `json:"prerelease"`
	Published  string  `json:"published_at"`
	Assets     []Asset `json:"assets"`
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

func get(url string) ([]byte, error) {
	req, _ := http.NewRequest("GET", url, nil)
	req.Header.Set("User-Agent", "NBTevo-installer/"+Version)
	if strings.Contains(url, "api.github.com") {
		req.Header.Set("Accept", "application/vnd.github+json")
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
	var c Catalog
	b, online, err := fetchCached(catalogURL, "apps.json")
	if err == nil && json.Unmarshal(b, &c) == nil && len(c.Apps) > 0 {
		return c, online
	}
	json.Unmarshal(embeddedCatalog, &c)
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
func verParts(v string) []int {
	v = strings.TrimPrefix(strings.TrimSpace(v), "v")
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
	return false
}

type AppVersion struct {
	Version string `json:"version"`
	Tag     string `json:"tag"`
	Date    string `json:"date"`
	Cached  bool   `json:"cached"`
	asset   Asset
}

// versionsOf lists an app's releases, newest first.
func versionsOf(a App, rels []Release) []AppVersion {
	var out []AppVersion
	for _, r := range rels {
		if r.Draft || !strings.HasPrefix(r.Tag, a.TagPrefix) {
			continue
		}
		v := strings.TrimPrefix(r.Tag, a.TagPrefix)
		if verParts(v) == nil {
			continue
		}
		for _, as := range r.Assets {
			if strings.HasSuffix(strings.ToLower(as.Name), ".zip") {
				av := AppVersion{Version: v, Tag: r.Tag, asset: as}
				if len(r.Published) >= 10 {
					av.Date = r.Published[:10]
				}
				if st, err := os.Stat(cachePath(r.Tag, as.Name)); err == nil && st.Size() == as.Size {
					av.Cached = true
				}
				out = append(out, av)
				break
			}
		}
	}
	sort.Slice(out, func(i, j int) bool { return verLess(out[j].Version, out[i].Version) })
	return out
}

func cachePath(tag, name string) string {
	return filepath.Join(dataDir(), "cache", tag+"__"+filepath.Base(name))
}

func download(av AppVersion, logf func(string, ...any)) ([]byte, error) {
	p := cachePath(av.Tag, av.asset.Name)
	if b, err := os.ReadFile(p); err == nil && int64(len(b)) == av.asset.Size {
		logf("내려받아 둔 %s 사용", av.asset.Name)
		return b, nil
	}
	logf("%s 내려받는 중 (%d KB)", av.asset.Name, av.asset.Size/1024)
	b, err := get(av.asset.URL)
	if err != nil {
		return nil, fmt.Errorf("내려받기 실패: %v (인터넷 연결을 확인하거나 zip 파일을 직접 선택하세요)", err)
	}
	if int64(len(b)) != av.asset.Size {
		return nil, errors.New("내려받은 파일 크기가 맞지 않음")
	}
	os.WriteFile(p, b, 0o644)
	return b, nil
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
			p.Files = append(p.Files, PkgFile{Rel: name, Data: b, Exec: isELF(b)})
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
		p, err := openPackage(c.Apps[i], zb)
		if err == nil {
			return &c.Apps[i], p, nil
		}
		if !strings.Contains(err.Error(), "폴더가 없음") {
			firstErr = err
		}
	}
	if firstErr == nil {
		firstErr = errors.New("목록에 있는 앱의 배포 zip이 아님")
	}
	return nil, nil, firstErr
}
