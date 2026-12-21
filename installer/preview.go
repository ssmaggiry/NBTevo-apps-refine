package main

// App screen pictures (installer 1.3.0): apps.json lists "previews/<name>.png" files of the public repository. They are
// fetched from GitHub when first shown, kept in the cache folder for offline use, and the ones built into this program
// (previews/, copied by build.sh) are used when neither is there.

import (
	"embed"
	"fmt"
	"net/http"
	"path"
	"regexp"
	"strconv"
	"strings"
	"sync"
)

//go:embed previews
var embeddedPreviews embed.FS

var (
	previewName = regexp.MustCompile(`^previews/[a-z0-9][a-z0-9._-]*\.png$`)
	previewMu   sync.Mutex
	previewMem  = map[string][]byte{} // fetched in this run
)

func previewURLs(a App) []string {
	var u []string
	for i, p := range a.Previews {
		if previewName.MatchString(p) {
			u = append(u, fmt.Sprintf("/preview/%s/%d", a.ID, i))
		}
	}
	return u
}

func loadPreview(p string) ([]byte, error) {
	previewMu.Lock()
	b, ok := previewMem[p]
	previewMu.Unlock()
	if ok {
		return b, nil
	}
	b, _, err := fetchCached("https://raw.githubusercontent.com/"+repo+"/main/"+p, "preview-"+path.Base(p))
	if err != nil {
		if b, err = embeddedPreviews.ReadFile(p); err != nil {
			return nil, err
		}
	}
	previewMu.Lock()
	previewMem[p] = b
	previewMu.Unlock()
	return b, nil
}

// GET /preview/<app id>/<n>
func (s *server) servePreview(w http.ResponseWriter, r *http.Request) {
	parts := strings.Split(strings.TrimPrefix(r.URL.Path, "/preview/"), "/")
	if len(parts) != 2 {
		http.NotFound(w, r)
		return
	}
	n, err := strconv.Atoi(parts[1])
	p := ""
	s.mu.Lock()
	for _, a := range s.catalog.Apps {
		if a.ID == parts[0] && err == nil && n >= 0 && n < len(a.Previews) {
			p = a.Previews[n]
		}
	}
	s.mu.Unlock()
	if !previewName.MatchString(p) {
		http.NotFound(w, r)
		return
	}
	b, err := loadPreview(p)
	if err != nil || !strings.HasPrefix(string(b), "\x89PNG") {
		http.NotFound(w, r)
		return
	}
	w.Header().Set("Content-Type", "image/png")
	w.Header().Set("Cache-Control", "no-cache")
	w.Write(b)
}
