//go:build windows

package main

import (
	"fmt"
	"os"
	"strings"

	"golang.org/x/sys/windows"
)

func downloadsDir() string {
	if p, err := windows.KnownFolderPath(windows.FOLDERID_Downloads, 0); err == nil && p != "" {
		return p
	}
	h, _ := os.UserHomeDir()
	return h + `\Downloads`
}

// usbDrives lists removable drives (USB sticks).
func usbDrives() []Drive {
	var out []Drive
	mask, err := windows.GetLogicalDrives()
	if err != nil {
		return nil
	}
	for i := 0; i < 26; i++ {
		if mask&(1<<uint(i)) == 0 {
			continue
		}
		root := string(rune('A'+i)) + `:\`
		rp := windows.StringToUTF16Ptr(root)
		if windows.GetDriveType(rp) != windows.DRIVE_REMOVABLE {
			continue
		}
		var label, fs [261]uint16
		if windows.GetVolumeInformation(rp, &label[0], 261, nil, nil, nil, &fs[0], 261) != nil {
			continue // no medium
		}
		var free, total, tfree uint64
		windows.GetDiskFreeSpaceEx(rp, &free, &total, &tfree)
		f := windows.UTF16ToString(fs[:])
		l := windows.UTF16ToString(label[:])
		if l == "" {
			l = "USB"
		}
		ok := strings.EqualFold(f, "FAT32") || strings.EqualFold(f, "exFAT") || strings.EqualFold(f, "FAT")
		out = append(out, Drive{Root: root, FS: f, OK: ok,
			Label: fmt.Sprintf("%s (%s) %s, 여유 %.1f GB", l, root[:2], f, float64(free)/1e9)})
	}
	return out
}
