package main

// Where versions come from:
//   release  public GitHub Releases (tag "<app>-v<version>")
//   dev      the private development repository's releases/ folder ("<app>-v<version>.zip", checked builds)
//   build    the private repository's GitHub Actions artifacts ("<app>-v<version>[-suffix]", not checked yet)
// The private ones need a read-only token the user enters once.

import (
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

type AppVersion struct {
	Key        string `json:"key"` // unique: "release:1.7.2", "dev:1.7.2", "build:<artifact id>"
	Version    string `json:"version"`
	Source     string `json:"source"` // release | dev | build
	Label      string `json:"label"`  // shown next to the version
	Date       string `json:"date"`
	Cached     bool   `json:"cached"`
	Unverified bool   `json:"unverified"`
	Test       bool   `json:"test"`     // still being tried in a car (markStates): listed, but never the one picked first
	FileName   string `json:"fileName"` // folder name when saved: "taxi-meter-v1.7.2"
	note       string // the "-<표시>" part of the file name ("공개용"), "" for a plain package
	url        string
	accept     string
	size       int64 // 0 = unknown
	auth       bool
	cacheName  string
}

// ---- private repository listing ----

type devFile struct {
	Name string `json:"name"`
	Size int64  `json:"size"`
	SHA  string `json:"sha"`
	URL  string `json:"url"` // contents API url
	Type string `json:"type"`
	Dir  string `json:"-"` // app folder under releases/ ("" = the releases/ folder itself)
}

type artifact struct {
	ID      int64  `json:"id"`
	Name    string `json:"name"`
	Size    int64  `json:"size_in_bytes"`
	Expired bool   `json:"expired"`
	Created string `json:"created_at"`
	URL     string `json:"archive_download_url"`
	Run     struct {
		ID      int64  `json:"id"`
		HeadSHA string `json:"head_sha"`
	} `json:"workflow_run"`
}

type devListing struct {
	Repo      string
	Files     []devFile
	Artifacts []artifact
	Err       string
}

func loadDev(repoName, token string) devListing {
	d := devListing{Repo: repoName}
	if repoName == "" || token == "" {
		return d
	}
	b, err := getAuth("https://api.github.com/repos/"+repoName+"/contents/releases", token, "")
	if err != nil {
		d.Err = "개발 저장소를 읽지 못함: " + err.Error() + " (토큰·저장소 이름·권한 확인)"
		return d
	}
	json.Unmarshal(b, &d.Files)
	// releases/<app>/ subfolders: one folder per app, zips inside
	for _, f := range append([]devFile(nil), d.Files...) {
		if f.Type != "dir" || !safeName.MatchString(f.Name) {
			continue
		}
		sb, err := getAuth("https://api.github.com/repos/"+repoName+"/contents/releases/"+f.Name, token, "")
		if err != nil {
			continue
		}
		var sub []devFile
		if json.Unmarshal(sb, &sub) != nil {
			continue
		}
		for _, sf := range sub {
			sf.Dir = f.Name
			d.Files = append(d.Files, sf)
		}
	}
	b, err = getAuth("https://api.github.com/repos/"+repoName+"/actions/artifacts?per_page=100", token, "")
	if err == nil {
		var r struct{ Artifacts []artifact }
		json.Unmarshal(b, &r)
		d.Artifacts = r.Artifacts
	} else {
		d.Err = "빌드 목록(Actions)을 읽지 못함: " + err.Error() + " (토큰에 Actions 읽기 권한이 있는지 확인)"
	}
	return d
}

// folderListTTL: how long a releases/<app>/ listing is reused before GitHub is asked again. Public GitHub API calls without
// a login share a limit of 60 an hour per IP address, so an ordinary start must not ask every time.
const folderListTTL = 24 * time.Hour

// loadRepoFolders lists releases/<app>/ of the public repository (public, so no token). A listing is kept on disk and
// reused for folderListTTL; force (the refresh button) asks GitHub again. A missing folder is remembered as empty.
// When GitHub cannot be reached, the last copy is used and the TTL restarts, so it is not retried on every start.
func loadRepoFolders(apps []App, force bool) map[string][]devFile {
	out := map[string][]devFile{}
	for _, a := range apps {
		if a.External || a.TagPrefix == "" || !safeName.MatchString(a.ID) {
			continue
		}
		p := cachePath("folder-" + a.ID + ".json")
		if !force {
			if st, err := os.Stat(p); err == nil && time.Since(st.ModTime()) < folderListTTL {
				if b, err := os.ReadFile(p); err == nil {
					var fs []devFile
					if json.Unmarshal(b, &fs) == nil {
						out[a.ID] = fs
						continue
					}
				}
			}
		}
		b, err := get("https://api.github.com/repos/" + repo + "/contents/releases/" + a.ID)
		now := time.Now()
		switch {
		case err == nil:
		case strings.Contains(err.Error(), "HTTP 404"): // no releases/<app>/ folder yet
			b = []byte("[]")
		default: // offline or limit reached: keep the last copy, retry after the TTL
			c, e := os.ReadFile(p)
			if e != nil {
				continue
			}
			b = c
			os.Chtimes(p, now, now)
		}
		if err == nil || strings.Contains(err.Error(), "HTTP 404") {
			os.MkdirAll(filepath.Dir(p), 0o755)
			os.WriteFile(p, b, 0o644)
		}
		var fs []devFile
		if json.Unmarshal(b, &fs) == nil {
			out[a.ID] = fs
		}
	}
	return out
}

// findDevRepo guesses the private repository a fine-grained token was made for (the one with a releases/ folder).
func findDevRepo(token string) (string, error) {
	b, err := getAuth("https://api.github.com/user/repos?per_page=100&visibility=private", token, "")
	if err != nil {
		return "", fmt.Errorf("토큰이 맞지 않음: %v", err)
	}
	var repos []struct {
		FullName string `json:"full_name"`
	}
	json.Unmarshal(b, &repos)
	var found []string
	for _, r := range repos {
		if _, err := getAuth("https://api.github.com/repos/"+r.FullName+"/contents/releases", token, ""); err == nil {
			found = append(found, r.FullName)
		}
	}
	if len(found) == 1 {
		return found[0], nil
	}
	if len(found) == 0 {
		return "", errors.New("토큰으로 releases 폴더가 있는 비공개 저장소를 찾지 못함 — 저장소 이름을 직접 입력하세요")
	}
	return "", fmt.Errorf("저장소가 여러 개(%s) — 저장소 이름을 직접 입력하세요", strings.Join(found, ", "))
}

// ---- one list per app ----

// "1.5.3-공개용" -> ("1.5.3", "공개용"): the part after "-" tells two zips of one version apart; the list shows it as a note.
func versionNote(v string) (string, string) {
	if i := strings.Index(v, "-"); i > 0 {
		return v[:i], v[i+1:]
	}
	return v, ""
}

func noteLabel(note string) string {
	if note == "" {
		return ""
	}
	return " · " + note
}

var leadVer = regexp.MustCompile(`^(\d+(?:\.\d+)*(?:_Test)?)(?:-(.+))?$`)

func cachePath(name string) string {
	return filepath.Join(dataDir(), "cache", filepath.Base(name))
}

func versionsOf(a App, rels []Release, dev devListing, folder []devFile) []AppVersion {
	var out []AppVersion
	if a.External || a.TagPrefix == "" {
		return nil
	}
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
				base := strings.TrimSuffix(as.Name, ".zip")
				note := ""
				if strings.HasPrefix(base, a.TagPrefix) { // the tag carries no "-<표시>", the asset's name does
					if nv, nn := versionNote(strings.TrimPrefix(base, a.TagPrefix)); nv == v {
						note = nn
					}
				}
				av := AppVersion{Key: "release:" + v, Version: v, Source: "release", Label: "공개 릴리즈" + noteLabel(note),
					note: note, FileName: base, url: as.URL, size: as.Size, cacheName: r.Tag + "__" + as.Name}
				if len(r.Published) >= 10 {
					av.Date = r.Published[:10]
				}
				out = append(out, av)
				break
			}
		}
	}
	for _, f := range dev.Files {
		if f.Type != "file" || (f.Dir != "" && f.Dir != a.ID) || !strings.HasPrefix(f.Name, a.TagPrefix) || !strings.HasSuffix(f.Name, ".zip") {
			continue
		}
		v := strings.TrimSuffix(strings.TrimPrefix(f.Name, a.TagPrefix), ".zip")
		ver, note := versionNote(v)
		if verParts(ver) == nil {
			continue
		}
		out = append(out, AppVersion{Key: "dev:" + v, Version: ver, Source: "dev", Label: "개발 저장소" + noteLabel(note), note: note,
			FileName: strings.TrimSuffix(f.Name, ".zip"), url: f.URL, accept: "application/vnd.github.raw", size: f.Size,
			auth: true, cacheName: "dev__" + f.SHA[:min(12, len(f.SHA))] + "__" + f.Name})
	}
	for _, f := range folder { // the public repository's releases/<app>/
		if f.Type != "file" || !strings.HasPrefix(f.Name, a.TagPrefix) || !strings.HasSuffix(f.Name, ".zip") {
			continue
		}
		v := strings.TrimSuffix(strings.TrimPrefix(f.Name, a.TagPrefix), ".zip")
		ver, note := versionNote(v)
		if verParts(ver) == nil {
			continue
		}
		out = append(out, AppVersion{Key: "repo:" + v, Version: ver, Source: "repo", Label: "공개 레포" + noteLabel(note), note: note,
			FileName: strings.TrimSuffix(f.Name, ".zip"), url: f.URL, accept: "application/vnd.github.raw", size: f.Size,
			cacheName: "repo__" + f.SHA[:min(12, len(f.SHA))] + "__" + f.Name})
	}
	nb := 0
	arts := append([]artifact(nil), dev.Artifacts...)
	sort.Slice(arts, func(i, j int) bool { return arts[i].Created > arts[j].Created })
	for _, ar := range arts {
		if ar.Expired || !strings.HasPrefix(ar.Name, a.TagPrefix) || nb >= 1 { // only the newest build per app
			continue
		}
		m := leadVer.FindStringSubmatch(strings.TrimPrefix(ar.Name, a.TagPrefix))
		if m == nil {
			continue
		}
		label := "빌드"
		if sha := ar.Run.HeadSHA; len(sha) >= 7 {
			label += " " + sha[:7]
		}
		if m[2] != "" && len(m[2]) < 20 { // "-SSH", "-USB"; a long suffix is the commit again
			label += " " + m[2]
		}
		av := AppVersion{Key: fmt.Sprintf("build:%d", ar.ID), Version: m[1], Source: "build", Label: label + " · 미검증",
			Unverified: true, FileName: ar.Name, url: ar.URL, size: ar.Size, auth: true,
			cacheName: fmt.Sprintf("build%d__%s.zip", ar.ID, ar.Name)}
		if len(ar.Created) >= 16 {
			av.Date = strings.Replace(ar.Created[:16], "T", " ", 1) + " UTC"
		}
		out = append(out, av)
		nb++
	}
	// The same package can sit in a public release, in the public repository's releases/<app>/ and in the development
	// repository, under different file names: GitHub drops non-ASCII from a release asset's name, so the release copy
	// of "...-공개용.zip" arrives as "....zip". Group by version and byte size instead of by name, keep the most public
	// copy, and give it the "-<표시>" that only the other copies' names carried. Builds are left alone.
	srcRank := map[string]int{"release": 0, "repo": 1, "dev": 2}
	key := func(v AppVersion) string {
		if v.size > 0 {
			return fmt.Sprintf("%s\x00%d", v.Version, v.size)
		}
		return v.Version + "\x00" + v.note
	}
	best, noteOf := map[string]int{}, map[string]string{}
	for _, v := range out {
		r, ok := srcRank[v.Source]
		if !ok {
			continue
		}
		k := key(v)
		if b, seen := best[k]; !seen || r < b {
			best[k] = r
		}
		if noteOf[k] == "" {
			noteOf[k] = v.note
		}
	}
	kept, taken := out[:0], map[string]bool{}
	for _, v := range out {
		if r, ok := srcRank[v.Source]; ok {
			k := key(v)
			if r != best[k] || taken[k] {
				continue
			}
			taken[k] = true
			if v.note == "" && noteOf[k] != "" {
				v.note = noteOf[k]
				v.Label += noteLabel(v.note)
			}
		}
		kept = append(kept, v)
	}
	markStates(a, rels, kept)
	out = onlyNewestTest(kept)
	for i := range out {
		if st, err := os.Stat(cachePath(out[i].cacheName)); err == nil && (out[i].size == 0 || st.Size() == out[i].size) {
			out[i].Cached = true
		}
	}
	rank := map[string]int{"release": 0, "repo": 1, "dev": 2, "build": 3}
	sort.SliceStable(out, func(i, j int) bool {
		if out[i].Version != out[j].Version {
			return verLess(out[j].Version, out[i].Version)
		}
		if (out[i].note == "") != (out[j].note == "") { // the plain package first, its variants after it
			return out[i].note == ""
		}
		return rank[out[i].Source] < rank[out[j].Source]
	})
	return out
}

// markStates tells test versions from finished ones. 1.8.0: a version is a test version while its public release carries
// GitHub's Pre-release mark; the name no longer says so ("_Test" names of before still count). A zip in a repository folder
// has no mark of its own: it follows the public release of its version, and without one it is a test version if it is newer
// than every finished release (not released yet), else it is left unmarked. Builds only follow the name: they are "미검증".
func markStates(a App, rels []Release, vs []AppVersion) {
	pre, final := map[string]bool{}, ""
	for _, r := range rels {
		v, ok := strings.CutPrefix(r.Tag, a.TagPrefix)
		if !ok || r.Draft || verParts(v) == nil {
			continue
		}
		pre[v] = r.Prerelease || isTest(v)
		if !pre[v] && (final == "" || verLess(final, v)) {
			final = v
		}
	}
	for i := range vs {
		v := &vs[i]
		p, released := pre[v.Version]
		switch {
		case isTest(v.Version) || p:
			v.Test = v.Source != "build" || isTest(v.Version)
		case v.Source == "build":
		case released:
			v.Label = "정식 · " + v.Label
		case len(rels) > 0: // an empty list: GitHub was never reached, nothing is known
			v.Test = final == "" || verLess(final, v.Version)
		}
		if v.Test {
			v.Label = "테스트 중 · " + v.Label
		}
	}
}

// onlyNewestTest drops the old test versions: of the releases and the zips only the newest test version stays, and only
// while it is newer than the newest finished version. Builds are left alone.
func onlyNewestTest(vs []AppVersion) []AppVersion {
	final, test := "", ""
	for _, v := range vs {
		if v.Source == "build" {
			continue
		}
		best := &final
		if v.Test {
			best = &test
		}
		if *best == "" || verLess(*best, v.Version) {
			*best = v.Version
		}
	}
	out := vs[:0]
	for _, v := range vs {
		if v.Test && v.Source != "build" && (v.Version != test || (final != "" && !verLess(final, test))) {
			continue
		}
		out = append(out, v)
	}
	return out
}

func download(av AppVersion, token string, logf func(string, ...any)) ([]byte, error) {
	p := cachePath(av.cacheName)
	if b, err := os.ReadFile(p); err == nil && (av.size == 0 || int64(len(b)) == av.size) {
		logf("내려받아 둔 %s 사용", av.FileName)
		return b, nil
	}
	if av.auth && token == "" {
		return nil, errors.New("개발 저장소 토큰이 없음 — 설정에서 토큰을 넣으세요")
	}
	logf("%s 내려받는 중 (%d KB)", av.FileName, av.size/1024)
	tok := ""
	if av.auth {
		tok = token
	}
	b, err := getAuth(av.url, tok, av.accept)
	if err != nil {
		return nil, fmt.Errorf("내려받기 실패: %v (인터넷 연결을 확인하거나 zip 파일을 직접 선택하세요)", err)
	}
	if av.Source != "build" && av.size > 0 && int64(len(b)) != av.size { // artifact size is the unzipped size
		return nil, errors.New("내려받은 파일 크기가 맞지 않음")
	}
	os.WriteFile(p, b, 0o644)
	return b, nil
}
