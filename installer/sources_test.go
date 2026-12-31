package main

import (
	"strings"
	"testing"
)

func listed(a App, rels []Release, dev devListing, folder []devFile) string {
	var o []string
	for _, v := range versionsOf(a, rels, dev, folder) {
		s := v.Version + "/" + v.Source
		if v.Test {
			s += "/test"
		}
		if v.Test != strings.HasPrefix(v.Label, "테스트 중 · ") {
			s += "/label?"
		}
		o = append(o, s)
	}
	return strings.Join(o, " ")
}

func TestTestVersionsListed(t *testing.T) {
	a := App{ID: "zz-app", TagPrefix: "zz-app-v"}
	zip := func(v string, n int64) devFile {
		return devFile{Name: "zz-app-v" + v + ".zip", Size: n, Type: "file", SHA: "0123456789abcdef"}
	}
	rel := func(v string, n int64) Release {
		r := Release{Tag: "zz-app-v" + v, Prerelease: isTest(v)}
		r.Assets = append(r.Assets, Asset{Name: "zz-app-v" + v + ".zip", URL: "u", Size: n})
		return r
	}
	dev := devListing{Files: []devFile{zip("1.2.9_Test", 5), zip("1.2.10_Test", 3), zip("1.2.8", 1), zip("1.2.8_Test", 6)}}
	for _, c := range []struct {
		name string
		rels []Release
		dev  devListing
		dir  []devFile
		want string
	}{
		{"one test version over the finished ones", []Release{rel("1.2.10_Test", 3), rel("1.2.8", 1)}, dev, []devFile{zip("1.2.10_Test", 3), zip("1.2.8", 1)},
			"1.2.10_Test/release/test 1.2.8/release"},
		{"finished: its test version goes", []Release{rel("1.2.10", 4), rel("1.2.10_Test", 3), rel("1.2.8", 1)}, dev, nil, "1.2.10/release 1.2.8/release"},
		{"only a test version", []Release{rel("0.9_Test", 1)}, devListing{}, nil, "0.9_Test/release/test"},
		{"a build of a test version", []Release{rel("1.2.8", 1)}, devListing{Artifacts: []artifact{{ID: 1, Name: "zz-app-v1.3.0_Test"}}}, nil, "1.3.0_Test/build/test 1.2.8/release"},
		{"not a version", []Release{rel("1.2.x_Test", 1), rel("1.2.8", 1)}, devListing{}, nil, "1.2.8/release"},
	} {
		if got := listed(a, c.rels, c.dev, c.dir); got != c.want {
			t.Errorf("%s: %s, want %s", c.name, got, c.want)
		}
	}
}

func TestVerLess(t *testing.T) {
	o := []string{"1.2.8", "1.2.9_Test", "1.2.9", "1.2.10_Test", "1.2.10", "1.3"}
	for i := range o {
		for j := range o {
			if verLess(o[i], o[j]) != (i < j) {
				t.Errorf("%s < %s: %v", o[i], o[j], i >= j)
			}
		}
	}
}
