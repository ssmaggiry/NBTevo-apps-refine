package main

// Saving a version on this PC or on a USB stick, unpacked: the folder as it is is the USB update folder.

import (
	"archive/zip"
	"bytes"
	"errors"
	"fmt"
	"io"
	"os"
	"path"
	"path/filepath"
	"strings"
)

type zipEntry struct {
	Name string
	Data []byte
}

// zipEntries returns every file of a checked package zip with safe relative names
// (a single extra top folder, as in a zip of the unpacked folder, is removed).
func zipEntries(zb []byte) ([]zipEntry, error) {
	zr, err := zip.NewReader(bytes.NewReader(zb), int64(len(zb)))
	if err != nil {
		return nil, err
	}
	var out []zipEntry
	for _, f := range zr.File {
		if f.FileInfo().IsDir() {
			continue
		}
		name := strings.TrimPrefix(path.Clean(strings.ReplaceAll(f.Name, "\\", "/")), "/")
		for _, part := range strings.Split(name, "/") {
			if part == ".." || part == "" || strings.ContainsAny(part, `:*?"<>|`) {
				return nil, fmt.Errorf("허용되지 않는 파일 이름: %s", f.Name)
			}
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
		out = append(out, zipEntry{name, b})
	}
	return out, nil
}

func stripTop(es []zipEntry, plugin string) []zipEntry {
	for _, e := range es {
		if strings.HasPrefix(e.Name, plugin+"/") || e.Name == "SHA256SUMS" {
			return es
		}
	}
	if len(es) == 0 {
		return es
	}
	top := strings.SplitN(es[0].Name, "/", 2)[0] + "/"
	for _, e := range es {
		if !strings.HasPrefix(e.Name, top) {
			return es
		}
	}
	out := make([]zipEntry, len(es))
	for i, e := range es {
		out[i] = zipEntry{strings.TrimPrefix(e.Name, top), e.Data}
	}
	return out
}

// writeTree writes the entries under dir and reads every file back.
func writeTree(dir string, es []zipEntry) error {
	for _, e := range es {
		p := filepath.Join(dir, filepath.FromSlash(e.Name))
		if err := os.MkdirAll(filepath.Dir(p), 0o755); err != nil {
			return err
		}
		if err := os.WriteFile(p, e.Data, 0o644); err != nil {
			return fmt.Errorf("%s 쓰기 실패: %v", e.Name, err)
		}
	}
	for _, e := range es {
		b, err := os.ReadFile(filepath.Join(dir, filepath.FromSlash(e.Name)))
		if err != nil || !bytes.Equal(b, e.Data) {
			return fmt.Errorf("%s: 저장한 파일이 원본과 다름", e.Name)
		}
	}
	return nil
}

func saveRoot() string {
	d := downloadsDir()
	return filepath.Join(d, "NBTevo Apps")
}

// saveVersion unpacks into <root>/<name>/ (or straight into root when flat). An older folder of the same name is replaced.
func saveVersion(a App, name string, zb []byte, root string, flat bool) (string, error) {
	if !safeName.MatchString(name) {
		return "", fmt.Errorf("잘못된 이름: %s", name)
	}
	es, err := zipEntries(zb)
	if err != nil {
		return "", err
	}
	es = stripTop(es, a.Plugins[0])
	dir := root
	if !flat {
		dir = filepath.Join(root, name)
		if st, err := os.Stat(dir); err == nil && st.IsDir() {
			if err := os.RemoveAll(dir); err != nil {
				return "", fmt.Errorf("기존 %s 폴더를 바꿀 수 없음: %v", name, err)
			}
		}
	} else {
		for _, pl := range a.Plugins { // old copies of the same folders at the top
			for _, n := range []string{pl, pl + "_update"} {
				os.RemoveAll(filepath.Join(root, n))
			}
		}
	}
	if err := os.MkdirAll(dir, 0o755); err != nil {
		return "", err
	}
	if err := writeTree(dir, es); err != nil {
		return "", err
	}
	return dir, nil
}

type Drive struct {
	Root  string `json:"root"`  // "E:\"
	Label string `json:"label"` // "USB (E:) exFAT, 230 GB free"
	FS    string `json:"fs"`
	OK    bool   `json:"ok"` // FAT32 / exFAT: the head unit reads it
}

var errNoUSB = errors.New("USB를 찾지 못함 — USB를 꽂고 [USB 다시 찾기]를 누르세요")
