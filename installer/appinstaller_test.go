//go:build linux

package main

import (
	"archive/zip"
	"bytes"
	"os"
	"path/filepath"
	"testing"
)

// The head unit's own installer (releases/app-installer) from the list: installed, its backup script executable, updated, removed.
func TestCarInstallerApp(t *testing.T) {
	a := App{ID: "app-installer", Name: "USB Apps Installer", TagPrefix: "app-installer-v", PluginsDir: "/var/opt/hmi/data/ID5/Plugins", Plugins: []string{"AppInstaller"}}
	fs := appFiles("AppInstaller", "152", "1.0.2")
	fs["AppInstaller/hu-backup.ksh"] = []byte("# script\n")
	pkgs := map[string][]byte{"made": packZip(fs, "")}
	if z, _ := filepath.Glob("../releases/app-installer/app-installer-v*.zip"); len(z) > 0 {
		pkgs["real"], _ = os.ReadFile(z[len(z)-1])
	}
	if z := os.Getenv("NBTI_TEST_APPZIP"); z != "" {
		pkgs["given"], _ = os.ReadFile(z)
	}
	for name, zb := range pkgs {
		t.Run(name, func(t *testing.T) {
			if _, err := zip.NewReader(bytes.NewReader(zb), int64(len(zb))); err != nil {
				t.Fatal(err)
			}
			s, root := otherUnit(t)
			s.catalog.Apps = append(s.catalog.Apps, a)
			p, err := openPackage(a, zb)
			if err != nil {
				t.Fatal(err)
			}
			for i := 0; i < 2; i++ { // the first install, then the same again over it
				if err := s.install(a, p, false, false); err != nil {
					t.Fatalf("%v\n%s", err, logText(s))
				}
			}
			dir := filepath.Join(root, tPlugins, "AppInstaller")
			for n, want := range map[string]os.FileMode{"hu-backup.ksh": 0o755, "libAppInstaller.so": 0o755, "AppInstaller.xml": 0o644} {
				if st, err := os.Stat(filepath.Join(dir, n)); err != nil || st.Mode().Perm() != want {
					t.Errorf("%s: %v %v", n, st, err)
				}
			}
			if s.installed[a.ID] != p.Version {
				t.Errorf("%v", s.installed)
			}
			if err := s.uninstall(a, false, false); err != nil || exists(root, tPlugins+"/AppInstaller") || !exists(root, tPlugins+"/TaxiMeter/VERSION") {
				t.Errorf("%v", err)
			}
		})
	}
}
