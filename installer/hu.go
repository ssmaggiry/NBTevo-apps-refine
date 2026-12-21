package main

// Head unit over SSH. The ENET SSH lands on hu-jacinto (sometimes hu-omap); the HMI and its Plugins folder are on hu-omap.
// Every command runs on hu-omap: from hu-jacinto with "on -f hu-omap" in front (the same way as CPA's installer).

import (
	"bufio"
	"bytes"
	"errors"
	"fmt"
	"net"
	"path"
	"regexp"
	"strings"
	"sync"
	"time"

	"golang.org/x/crypto/ssh"
)

const defaultPassword = "ts&SK412" // the NBT Evo's well-known root password

var errAuth = errors.New("password rejected")

type HU struct {
	mu     sync.Mutex
	host   string
	client *ssh.Client
	node   string // uname -n where SSH landed
	on     string // "on -f hu-omap " when SSH landed on hu-jacinto
	hubWay string // backup scripts: "" = not probed yet, "stdin" or "net" (see backup.go)
}

func sshConfig(pw string) *ssh.ClientConfig {
	sup, ins := ssh.SupportedAlgorithms(), ssh.InsecureAlgorithms()
	cfg := &ssh.ClientConfig{
		User: "root",
		Auth: []ssh.AuthMethod{
			ssh.Password(pw),
			ssh.KeyboardInteractive(func(_, _ string, qs []string, _ []bool) ([]string, error) {
				a := make([]string, len(qs))
				for i := range a {
					a[i] = pw
				}
				return a, nil
			}),
		},
		// the head unit's OpenSSH 5.2 only has an ssh-rsa host key and SHA-1 MACs / key exchange
		HostKeyCallback:   ssh.InsecureIgnoreHostKey(), // link-local cable straight to the car
		HostKeyAlgorithms: append(sup.HostKeys, ins.HostKeys...),
		Timeout:           8 * time.Second,
	}
	cfg.KeyExchanges = append(sup.KeyExchanges, ins.KeyExchanges...)
	cfg.Ciphers = append(sup.Ciphers, ins.Ciphers...)
	cfg.MACs = append(sup.MACs, ins.MACs...)
	return cfg
}

func dial(host, pw string) (*ssh.Client, error) {
	addr := host
	if _, _, err := net.SplitHostPort(host); err != nil {
		addr = net.JoinHostPort(host, "22")
	}
	c, err := ssh.Dial("tcp", addr, sshConfig(pw))
	if err != nil {
		if strings.Contains(err.Error(), "unable to authenticate") {
			return nil, errAuth
		}
		return nil, err
	}
	return c, nil
}

// Connect tries the passwords in order. errAuth = all were rejected; any other error = no SSH at all.
func (h *HU) Connect(host string, pws []string, logf func(string, ...any)) (string, error) {
	h.Close()
	var lastErr error = errAuth
	for i, pw := range pws {
		if pw == "" {
			continue
		}
		c, err := dial(host, pw)
		if err == errAuth {
			logf("비밀번호 %d번째 후보가 맞지 않음", i+1)
			continue
		}
		if err != nil {
			return "", err
		}
		h.mu.Lock()
		h.client, h.host = c, host
		h.mu.Unlock()
		node, err := h.raw("uname -n", nil)
		if err != nil {
			h.Close()
			return "", fmt.Errorf("접속은 됐지만 명령이 실행되지 않음: %v", err)
		}
		node = strings.TrimSpace(node)
		h.node = node
		switch {
		case strings.HasPrefix(node, "hu-omap"):
			h.on = ""
		case strings.HasPrefix(node, "hu-jacinto"):
			h.on = "on -f hu-omap "
		default:
			h.Close()
			return "", fmt.Errorf("NBT Evo가 아닌 것 같음 (노드 이름: %q)", node)
		}
		return pw, nil
	}
	return "", lastErr
}

func (h *HU) Connected() bool {
	h.mu.Lock()
	defer h.mu.Unlock()
	return h.client != nil
}

func (h *HU) Close() {
	h.mu.Lock()
	defer h.mu.Unlock()
	if h.client != nil {
		h.client.Close()
		h.client = nil
	}
	h.on, h.node, h.hubWay = "", "", ""
}

// raw runs a command where SSH landed.
func (h *HU) raw(cmd string, stdin []byte) (string, error) {
	h.mu.Lock()
	c := h.client
	h.mu.Unlock()
	if c == nil {
		return "", errors.New("헤드유닛에 연결되어 있지 않음")
	}
	s, err := c.NewSession()
	if err != nil {
		h.Close()
		return "", fmt.Errorf("연결이 끊김: %v", err)
	}
	defer s.Close()
	var out, eb bytes.Buffer
	s.Stdout, s.Stderr = &out, &eb
	if stdin != nil {
		s.Stdin = bytes.NewReader(stdin)
	}
	err = s.Run(cmd)
	if err != nil {
		var ee *ssh.ExitError
		if errors.As(err, &ee) {
			return out.String(), fmt.Errorf("exit %d: %s", ee.ExitStatus(), strings.TrimSpace(eb.String()))
		}
		return out.String(), err
	}
	return out.String(), nil
}

// rawStream runs a command where SSH landed and hands each output line to line as it comes (long backup jobs).
func (h *HU) rawStream(cmd string, stdin []byte, line func(string)) (string, error) {
	h.mu.Lock()
	c := h.client
	h.mu.Unlock()
	if c == nil {
		return "", errors.New("헤드유닛에 연결되어 있지 않음")
	}
	s, err := c.NewSession()
	if err != nil {
		h.Close()
		return "", fmt.Errorf("연결이 끊김: %v", err)
	}
	defer s.Close()
	var eb bytes.Buffer
	s.Stderr = &eb
	if stdin != nil {
		s.Stdin = bytes.NewReader(stdin)
	}
	pr, err := s.StdoutPipe()
	if err != nil {
		return "", err
	}
	if err := s.Start(cmd); err != nil {
		return "", err
	}
	var out strings.Builder
	sc := bufio.NewScanner(pr)
	sc.Buffer(make([]byte, 64*1024), 4*1024*1024)
	for sc.Scan() {
		l := sc.Text()
		out.WriteString(l)
		out.WriteByte('\n')
		if line != nil {
			line(l)
		}
	}
	err = s.Wait()
	if err != nil {
		var ee *ssh.ExitError
		if errors.As(err, &ee) {
			return out.String(), fmt.Errorf("exit %d: %s", ee.ExitStatus(), strings.TrimSpace(eb.String()))
		}
		return out.String(), err
	}
	return out.String(), nil
}

// sh runs a ksh script on hu-omap. Scripts never contain single quotes.
func (h *HU) sh(script string, stdin []byte) (string, error) {
	if strings.Contains(script, "'") {
		panic("single quote in remote script")
	}
	return h.raw(h.on+"/bin/ksh -c '"+script+"'", stdin)
}

// ok runs a script that must end well: it is followed by "&& echo __OK__".
func (h *HU) ok(script string) error {
	out, err := h.sh("{ "+script+" ; } && echo __OK__", nil)
	if strings.Contains(out, "__OK__") {
		return nil
	}
	if err == nil {
		err = errors.New(strings.TrimSpace(out))
	}
	return err
}

var safeName = regexp.MustCompile(`^[A-Za-z0-9_.+-]+$`)

func safePath(p string) bool {
	if !strings.HasPrefix(p, "/") || strings.Contains(p, "..") {
		return false
	}
	for _, part := range strings.Split(strings.Trim(p, "/"), "/") {
		if !safeName.MatchString(part) {
			return false
		}
	}
	return true
}

// Upload writes a file on hu-omap and reads it back to compare.
func (h *HU) Upload(dst string, data []byte, exec bool) error {
	if !safePath(dst) {
		return fmt.Errorf("허용되지 않는 경로: %s", dst)
	}
	if _, err := h.sh(`cat > "`+dst+`"`, data); err != nil {
		return fmt.Errorf("%s 업로드 실패: %v", path.Base(dst), err)
	}
	back, err := h.sh(`cat "`+dst+`"`, nil)
	if err != nil || !bytes.Equal([]byte(back), data) {
		return fmt.Errorf("%s: 올린 파일이 원본과 다름", path.Base(dst))
	}
	mode := "644"
	if exec {
		mode = "755"
	}
	return h.ok(`chmod ` + mode + ` "` + dst + `"`)
}

func (h *HU) ReadVersion(dir string) string {
	out, err := h.sh(`cat "`+dir+`/VERSION" 2>/dev/null`, nil)
	if err != nil {
		return ""
	}
	v := strings.TrimSpace(out)
	if len(v) > 20 {
		return ""
	}
	return v
}

func (h *HU) DirExists(dir string) bool {
	out, _ := h.sh(`if [ -d "`+dir+`" ]; then echo YES; else echo NO; fi`, nil)
	return strings.Contains(out, "YES")
}

// Reboot uses the head unit's own OnOffDSICommander appreset (the normal restart, as CPA does).
func (h *HU) Reboot() error {
	script := `if command -v sync >/dev/null 2>&1; then sync; fi; ` +
		`for f in /opt/core/bin/OnOffDSICommander /opt/car/bin/OnOffDSICommander; do ` +
		`if [ -x "$f" ]; then echo __OK__; "$f" appreset; exit 0; fi; done; ` +
		`if [ -f /net/hu-jacinto/opt/car/bin/OnOffDSICommander ]; then echo __OK__; on -f hu-jacinto /opt/car/bin/OnOffDSICommander appreset; exit 0; fi; ` +
		`echo __NOTOOL__`
	type res struct {
		out string
		err error
	}
	ch := make(chan res, 1)
	go func() { o, e := h.sh(script, nil); ch <- res{o, e} }()
	var r res
	select {
	case r = <-ch:
	case <-time.After(15 * time.Second): // the connection usually just dies
		r.out = "__OK__"
	}
	h.Close()
	if strings.Contains(r.out, "__NOTOOL__") {
		return errors.New("재시작 도구(OnOffDSICommander)를 찾지 못함 — 볼륨 노브를 길게 눌러 재시작하세요")
	}
	if !strings.Contains(r.out, "__OK__") && r.err != nil {
		return r.err
	}
	return nil
}
