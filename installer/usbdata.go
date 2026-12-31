package main

// Files that are not an app but that an app reads from a USB stick: HUD Advanced's map data. They come from a public release of
// their own (tag "<prefix><version>") and are only written to a USB stick; the car's own menu installs them.

import (
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"os"
	"path"
	"path/filepath"
	"strings"
)

type UsbData struct {
	ID        string   `json:"id"`
	App       string   `json:"app"` // 1.8.3: the app whose card on the install tab shows it (none: a card of its own on the download tab)
	Name      string   `json:"name"`
	TagPrefix string   `json:"tag_prefix"`
	About     []string `json:"about"`
	Footnote  string   `json:"footnote"`
	UsbHint   string   `json:"usb_hint"` // shown after saving
}

type usbDataView struct {
	ID       string   `json:"id"`
	App      string   `json:"app"`
	Name     string   `json:"name"`
	About    []string `json:"about"`
	Footnote string   `json:"footnote"`
	Version  string   `json:"version"`
	Size     int64    `json:"size"`
}

// newest: the newest finished release of the data with a zip; "" if there is none.
func (d UsbData) newest(rels []Release) (string, Asset) {
	best, asset := "", Asset{}
	for _, r := range rels {
		v := strings.TrimPrefix(r.Tag, d.TagPrefix)
		if r.Draft || r.Prerelease || v == r.Tag || isTest(v) || verParts(v) == nil || (best != "" && !verLess(best, v)) {
			continue
		}
		for _, a := range r.Assets {
			if strings.HasSuffix(strings.ToLower(a.Name), ".zip") {
				best, asset = v, a
				break
			}
		}
	}
	return best, asset
}

// usbDataViews: call with s.mu held.
func (s *server) usbDataViews() []usbDataView {
	out := []usbDataView{}
	for _, d := range s.catalog.UsbData {
		if v, a := d.newest(s.releases); v != "" {
			out = append(out, usbDataView{d.ID, d.App, d.Name, d.About, d.Footnote, v, a.Size})
		}
	}
	return out
}

// usbDataFiles checks a data zip: GitHub's SHA-256 of the zip, one folder whose SHA256SUMS lists each of its files, and beside
// that folder nothing but text files (the notice with the sources and the terms).
func usbDataFiles(a Asset, zb []byte) (string, []zipEntry, error) {
	want, ok := strings.CutPrefix(a.Digest, "sha256:")
	if sum := sha256.Sum256(zb); !ok || !strings.EqualFold(want, hex.EncodeToString(sum[:])) {
		return "", nil, errors.New("내려받은 zip이 GitHub의 SHA-256과 맞지 않음")
	}
	es, err := zipEntries(zb)
	if err != nil {
		return "", nil, err
	}
	folder, sums, files := "", map[string]string{}, 0
	for _, e := range es {
		dir, name := path.Split(e.Name)
		dir = strings.TrimSuffix(dir, "/")
		if dir == "" && strings.HasSuffix(name, ".txt") {
			continue
		}
		if !safeName.MatchString(dir) || !safeName.MatchString(name) || (folder != "" && dir != folder) {
			return "", nil, fmt.Errorf("허용되지 않는 파일: %s", e.Name)
		}
		folder = dir
		if name == "SHA256SUMS" {
			for _, line := range strings.Split(string(e.Data), "\n") {
				if f := strings.Fields(line); len(f) == 2 {
					sums[strings.TrimPrefix(f[1], "*")] = f[0]
				}
			}
		} else {
			files++
		}
	}
	if folder == "" || files == 0 || files != len(sums) {
		return "", nil, errors.New("SHA256SUMS와 폴더의 파일 목록이 다름")
	}
	for _, e := range es {
		name, in := strings.CutPrefix(e.Name, folder+"/")
		if !in || name == "SHA256SUMS" {
			continue
		}
		if sum := sha256.Sum256(e.Data); !strings.EqualFold(sums[name], hex.EncodeToString(sum[:])) {
			return "", nil, fmt.Errorf("SHA-256이 맞지 않음: %s", e.Name)
		}
	}
	return folder, es, nil
}

func (s *server) saveUsbData(id, drive string) error {
	s.mu.Lock()
	var d *UsbData
	for i := range s.catalog.UsbData {
		if s.catalog.UsbData[i].ID == id {
			d = &s.catalog.UsbData[i]
		}
	}
	var dr *Drive
	for i := range s.drives {
		if s.drives[i].Root == drive {
			dr = &s.drives[i]
		}
	}
	rels := s.releases
	s.mu.Unlock()
	if d == nil {
		return errors.New("알 수 없는 자료")
	}
	if dr == nil {
		return errNoUSB
	}
	v, a := d.newest(rels)
	if v == "" {
		return errors.New("릴리즈를 찾지 못함 — [새로고침] 후 다시 해 보세요")
	}
	s.info("── %s %s USB에 저장 ──", d.Name, v)
	if !dr.OK {
		s.logf("err", "주의: %s 는 %s 형식 — 차는 FAT32·exFAT만 읽습니다", dr.Root, dr.FS)
	}
	av := AppVersion{Version: v, Source: "release", FileName: a.Name, url: a.URL, size: a.Size, cacheName: d.TagPrefix + v + "__" + a.Name}
	zb, err := download(av, "", s.info)
	if err != nil {
		return err
	}
	folder, es, err := usbDataFiles(a, zb)
	if err != nil {
		os.Remove(cachePath(av.cacheName)) // a bad copy must not be used again
		return err
	}
	s.info("zip 검사 통과 (SHA-256)")
	dir := filepath.Join(dr.Root, folder)
	if err := os.RemoveAll(dir); err != nil {
		return fmt.Errorf("기존 %s 폴더를 바꿀 수 없음: %v", folder, err)
	}
	if err := writeTree(dr.Root, es); err != nil {
		return err
	}
	s.info("%d개 파일을 쓰고 다시 읽어 비교함", len(es))
	s.logf("ok", "USB의 %s 폴더에 저장 완료 (%s) — USB를 안전하게 제거한 뒤 차에 꽂으세요", folder, dir)
	if d.UsbHint != "" {
		s.logf("ok", "%s", d.UsbHint)
	}
	return nil
}
