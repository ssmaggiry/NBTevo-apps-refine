//go:build linux

package main

// A stand-in head unit for the host tests: an SSH server whose commands run in a chroot (mksh as ksh/sh, busybox tools, small
// stand-ins for uname, pidin and on), with the real paths (/fs/sda1, /var/opt, /bin/start_screen.sh). Needs root, mksh-static and a
// static busybox (apt install mksh busybox-static); skipped otherwise.
//   FAKEHU_LISTEN=127.0.0.1:2222 go test -mod=vendor -run TestServeFakeHU -timeout 0 .    -> serve one with CPA installed, to click through

import (
	"crypto/ed25519"
	"crypto/rand"
	"net"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"syscall"
	"testing"

	"golang.org/x/crypto/ssh"
)

const (
	fakeStart  = "#!/bin/sh \n\n# Start QNX screen resource manager\nCONFIGFILE=${GRAPHICS_ROOT}/graphics.conf\nscreen -c $CONFIGFILE &\n"
	fakeBins   = "cat grep cp mv rm df diff wc mount sleep chmod date ls sort tail dd mkdir rmdir ln sed"
	fakeUname  = "#!/bin/ksh\ncase \"$1\" in -s) echo QNX ;; *) echo ${FAKE_NODE:-hu-omap} ;; esac\n"
	fakeOn     = "#!/bin/ksh\n# on -f hu-omap <command>\nshift 2\nexport FAKE_NODE=hu-omap\nexec \"$@\"\n"
	fakePidin  = "#!/bin/ksh\ncase \"$*\" in\n*%W*) echo \"$2 0\" ;;\n*%A*) echo \"100 /opt/hmi/bin/HmiMain3D\" ;;\nesac\n"
	fakeLn     = "#!/bin/ksh\n[ \"$1\" = -sP ] && { shift; exec busybox ln -sf \"$@\"; }\nexec busybox ln \"$@\"\n" // path-manager link: a plain link (the original under it is kept aside)
	fakeMvFail = "#!/bin/ksh\ncase \"$*\" in *start_screen.sh.carplay-advanced*) [ -f /fail_mv ] && exit 1 ;; *PluginBackups/*-20261222-174000*Plugins/*) [ -f /fail_restore ] && exit 1 ;; esac\nexec busybox mv \"$@\"\n"
	fakeRm     = "#!/bin/ksh\n# removing a path-manager link shows the file under it again\nbusybox rm \"$@\"; r=$?\nfor f in /opt/conn/bin/carplay/mm-ipod /opt/conn/bin/Connectivity; do [ -e $f ] || [ -L $f ] || busybox cp $f.under $f; done\nexit $r\n"
)

func newFakeRoot(t *testing.T) string {
	t.Helper()
	mksh, err := filepath.EvalSymlinks("/bin/mksh-static")
	if err != nil || os.Getuid() != 0 {
		t.Skip("needs root, mksh-static and busybox-static")
	}
	bb, err := os.ReadFile("/bin/busybox")
	if err != nil {
		t.Skip("no busybox")
	}
	sh, _ := os.ReadFile(mksh)
	root := t.TempDir()
	put := func(rel, data string, mode os.FileMode) {
		p := filepath.Join(root, rel)
		os.MkdirAll(filepath.Dir(p), 0o755)
		if err := os.WriteFile(p, []byte(data), mode); err != nil {
			t.Fatal(err)
		}
	}
	put("bin/busybox", string(bb), 0o755)
	put("bin/ksh", string(sh), 0o755)
	put("bin/sh", "#!/bin/ksh\nexec /bin/ksh \"$@\"\n", 0o755) // mksh called "sh" has no echo escapes; the head unit's sh has
	for _, b := range strings.Fields(fakeBins) {
		os.Symlink("busybox", filepath.Join(root, "bin", b))
	}
	for name, body := range map[string]string{"uname": fakeUname, "on": fakeOn, "pidin": fakePidin, "ln": fakeLn, "mv": fakeMvFail, "rm": fakeRm} {
		os.Remove(filepath.Join(root, "bin", name))
		put("bin/"+name, body, 0o755)
	}
	put("bin/start_screen.sh", fakeStart, 0o755)
	for _, d := range []string{"dev/shmem", "tmp", "fs/sda0/opt/hmi/ID5", "fs/sda1/opt/hmi/data/ID5/Plugins", "var", "proc", "opt/hmi/ID5/data/ro/Plugins/NbtAad"} {
		os.MkdirAll(filepath.Join(root, d), 0o755)
	}
	syscall.Mknod(filepath.Join(root, "dev/null"), syscall.S_IFCHR|0o666, 1<<8|3)
	os.Symlink("/fs/sda1/opt", filepath.Join(root, "var/opt"))
	os.Symlink("ID5", filepath.Join(root, "fs/sda1/opt/hmi/data/rw"))
	put("opt/hmi/ID5/data/ro/version.txt", "NBTevo_ID5_2403_Release", 0o644)
	for _, f := range []string{"opt/conn/bin/carplay/mm-ipod", "opt/conn/bin/Connectivity"} {
		put(f, "original "+f, 0o755)
		put(f+".under", "original "+f, 0o755)
	}
	return root
}

func inRoot(root, script string) (string, error) {
	c := exec.Command("chroot", root, "/bin/ksh", "-c", script)
	c.Env = []string{"PATH=/bin"}
	b, err := c.CombinedOutput()
	return string(b), err
}

// serveFakeHU: SSH lands on hu-jacinto, as over ENET.
func serveFakeHU(t *testing.T, root, addr string) string {
	t.Helper()
	_, priv, _ := ed25519.GenerateKey(rand.Reader)
	signer, _ := ssh.NewSignerFromKey(priv)
	cfg := &ssh.ServerConfig{PasswordCallback: func(_ ssh.ConnMetadata, pw []byte) (*ssh.Permissions, error) {
		if string(pw) != defaultPassword {
			return nil, errAuth
		}
		return nil, nil
	}}
	cfg.AddHostKey(signer)
	ln, err := net.Listen("tcp", addr)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { ln.Close() })
	go func() {
		for {
			c, err := ln.Accept()
			if err != nil {
				return
			}
			go func() {
				_, chans, reqs, err := ssh.NewServerConn(c, cfg)
				if err != nil {
					return
				}
				go ssh.DiscardRequests(reqs)
				for nc := range chans {
					ch, rq, err := nc.Accept()
					if err != nil {
						return
					}
					go func() {
						for r := range rq {
							if r.Type != "exec" {
								r.Reply(false, nil)
								continue
							}
							r.Reply(true, nil)
							var p struct{ Cmd string }
							ssh.Unmarshal(r.Payload, &p)
							x := exec.Command("chroot", root, "/bin/ksh", "-c", p.Cmd)
							x.Env = []string{"PATH=/bin", "FAKE_NODE=hu-jacinto"}
							x.Stdin, x.Stdout, x.Stderr = ch, ch, ch.Stderr()
							x.Run()
							var st struct{ Code uint32 }
							if x.ProcessState != nil {
								st.Code = uint32(x.ProcessState.ExitCode())
							} else {
								st.Code = 127
							}
							ch.SendRequest("exit-status", false, ssh.Marshal(st))
							ch.Close()
						}
					}()
				}
			}()
		}
	}()
	return ln.Addr().String()
}
