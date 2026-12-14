//go:build !windows

package main

// Not Windows (tests only): nothing is kept.

import (
	"errors"
	"os/exec"
)

func protect(b []byte) ([]byte, error)   { return nil, errors.New("not on Windows") }
func unprotect(b []byte) ([]byte, error) { return nil, errors.New("not on Windows") }

func openBrowser(url string) { exec.Command("xdg-open", url).Start() }
