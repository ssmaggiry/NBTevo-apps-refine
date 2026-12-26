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
check(run(gw, "--clear") == "Clear accepted; 0 engine codes remain\nstep: link HSFZ\nstep: 14 FFFFFF, default session -> ok\n",
      "codes cleared and read again")
check(sum(u[0] == 0x14 for _, u in gw.requests[before:]) == 1, "one clear request")



class Dme:
    """A DME that refuses the UDS clear; `obd` is its answer to OBD service 04, `session` whether 10 03 is accepted."""

    def __init__(self, obd, nrc=0x22, session=True, left=()):
        self.obd, self.nrc, self.session, self.left, self.now, self.codes = obd, nrc, session, list(left), 1, codes
        self.obd_session = None

    def __call__(self, u):
        if u[0] == 0x10:
            if u[1] == 3 and not self.session:
                return bytes([0x7F, 0x10, 0x22])
            self.now = u[1]
            return b"\x50" + u[1:] + b"\x00\x32\x01\xf4"
        if u[0] == 0x04:
            self.obd_session = self.now
            if self.obd == b"\x44":
                self.codes = self.left
            return self.obd
        if u[0] == 0x19:
            return b"\x59\x02\xff" + b"".join(self.codes)
        return bytes([0x7F, u[0], self.nrc])


STEP1 = "step: link HSFZ\nstep: 14 FFFFFF, default session -> NRC 22\n"
STEP2 = "step: 10 03 -> ok\nstep: 14 FFFFFF, extended session -> NRC 22\n"

d = Dme(b"\x44")
gw = Gateway(d)
check(run(gw, "--clear") == "Clear accepted; 0 engine codes remain\n" + STEP1 + STEP2 + "step: OBD 04 -> ok\n",
      "UDS clear refused, the OBD clear works, every step is reported")
check(d.obd_session == 1, "the OBD clear is sent in the default session")
check([u for _, u in gw.requests].count(b"\x04") == 1, "one OBD clear request")

out = run(Gateway(Dme(b"\x44", left=codes[:1])), "--clear")
check(out.startswith("Clear accepted; 1 engine code remains\nstep: ") and out.endswith("100213  status 09\n"), "a code that comes back is listed")

d = Dme(b"\x7f\x04\x22", session=False)
check(run(Gateway(d), "--clear") == "Clear refused (NRC 22). Try with ignition on, engine off.\n" + STEP1 +
      "step: 10 03 -> NRC 22\nstep: OBD 04 -> NRC 22\n", "everything refused: the last answer and every step are reported")

out = run(Gateway(Dme(b"\x44", nrc=0x33)), "--clear")
check(out == "Clear accepted; 0 engine codes remain\nstep: link HSFZ\nstep: 14 FFFFFF, default session -> NRC 33\nstep: OBD 04 -> ok\n",
      "another refusal goes straight to the OBD clear")

gw = Gateway(lambda u: None if u[0] == 0x14 else b"\x44")
check(run(gw, "--clear") == "Clear unconfirmed. Read engine codes before retrying.\nstep: link HSFZ\nstep: 14 FFFFFF, default session -> no valid reply\n"
      and [u[0] for _, u in gw.requests] == [0x14], "no answer: nothing else is sent")

gw = Gateway(lambda u: b"\x59\x02\x0c" + codes[0] if u == b"\x19\x02\x0c" else bytes([0x7F, u[0], 0x31]))
check(run(gw, "--codes") == "Engine: 1 code\n100213  status 09\n", "a DME that refuses 19 02 AF is read with 19 02 0C")
