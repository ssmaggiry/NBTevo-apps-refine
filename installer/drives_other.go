//go:build !windows

package main

import (
	"os"
	"path/filepath"
)

func downloadsDir() string {
	h, _ := os.UserHomeDir()
	return filepath.Join(h, "Downloads")
}

// tests only: NBTI_TEST_USB=/some/dir acts as a USB stick
func usbDrives() []Drive {
	if d := os.Getenv("NBTI_TEST_USB"); d != "" {
		return []Drive{{Root: d, Label: "TEST USB (" + d + ") exFAT", FS: "exFAT", OK: true}}
	}
	return nil
}
