#!/usr/bin/env python3
"""mhd-maps-qnx (v1.6.0, map + fault codes in one program) built for the PC, against a fake HSFZ gateway.

  python3 tests/test_dme_worker.py <worker>
"""
import socket, struct, subprocess, sys, threading

WORKER = sys.argv[1]


class Gateway(threading.Thread):
    def __init__(self, answer):
        super().__init__(daemon=True)
        self.answer, self.requests = answer, []
        self.srv = socket.socket(); self.srv.bind(("127.0.0.1", 0)); self.srv.listen(8)
        self.port = self.srv.getsockname()[1]
        self.start()

    def run(self):
        while True:
            c, _ = self.srv.accept()
            threading.Thread(target=self.serve, args=(c,), daemon=True).start()

    def serve(self, c):
        buf = b""
        while True:
            try:
                d = c.recv(4096)
            except OSError:
                return
            if not d:
                return
            buf += d
            while len(buf) >= 6 and len(buf) >= 6 + struct.unpack(">I", buf[:4])[0]:
                n = struct.unpack(">I", buf[:4])[0]
                body, buf = buf[6:6 + n], buf[6 + n:]
                uds = bytes(body[2:]); self.requests.append((body[1], uds))
                r = self.answer(uds)
                if r is not None:
                    c.sendall(struct.pack(">IH", len(r) + 2, 1) + bytes([body[1], 0xF4]) + r)


def run(gw, *args):
    r = subprocess.run([WORKER, "--host", "127.0.0.1", "--port", str(gw.port), "--transport", "hsfz", *args],
                       stdout=subprocess.PIPE, timeout=30)
    return r.stdout.decode()


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        sys.exit(1)


codes = [bytes.fromhex("10021309"), bytes.fromhex("12030804"), bytes.fromhex("10200150")]   # the last: test not completed only
state = {"codes": codes}


def dme(uds):
    if uds[0] == 0x19:
        return b"\x59\x02\xff" + b"".join(state["codes"])
    if uds == b"\x14\xff\xff\xff":
        state["codes"] = []
        return b"\x54"
    if uds[0] == 0x2F:
        return b"\x6f" + uds[1:]
    return bytes([0x7F, uds[0], 0x31])


gw = Gateway(dme)
out = run(gw, "--codes")
check(out == "Engine: 2 codes\n100213  status 09\n120308  status 04\n", "codes read, incomplete tests left out")
check(all(e == 0x12 and u[0] == 0x19 for e, u in gw.requests), "reading sends only the read request, to the DME")
check(run(gw, "--map", "2") == "Accepted by DME: Map 2\n", "map request still works in the same program")
before = len(gw.requests)
check(run(gw, "--clear") == "Clear accepted; 0 engine codes remain\n", "codes cleared and read again")
check(sum(u[0] == 0x14 for _, u in gw.requests[before:]) == 1, "one clear request")

refuse = Gateway(lambda u: bytes([0x7F, u[0], 0x22]))
check(run(refuse, "--clear").startswith("Clear refused (NRC 22). Park"), "a refused clear is reported")
