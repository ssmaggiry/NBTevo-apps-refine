#!/usr/bin/env python3
"""End-to-end check of the TaxiMeter worker on the build machine, against a fake HSFZ gateway.

  python3 tests/test_taxi_worker.py build/taxi-worker-host

Checks: one speed read per second (engine speed every 5 s, v1.8.1) and the connection given back after each one, a taxi_frame per second,
BUSY while another app holds the diagnostic lease (127.0.0.1:42861), DOWN with no gateway, and the MOST watch
(no DSI on a PC: "no access", drive mode / gear stay unknown). v1.7.0: the DME probe and mode.txt are gone.
"""
import os, signal, socket, struct, subprocess, sys, tempfile, threading, time

WORKER = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/taxi-worker-host")
FRAME = struct.Struct("<Qiiiiiiiiii")    # taxi_frame (v1.5 rpm, v1.6.1 probe_pct, v1.7.0 cf0/gear/program) on little-endian hosts (ARM too)
OK, BUSY, DOWN, REFUSED = 0, 1, 2, 3


class Gateway(threading.Thread):
    """Answers like a ZGW: DME 0x12 PID 0D, DSC 0x29 D000-D003 (D002 = mode byte), EGS 0x18 silent, rest NRC 31."""
    def __init__(self):
        super().__init__(daemon=True)
        self.srv = socket.socket(); self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0)); self.srv.listen(8)
        self.port = self.srv.getsockname()[1]
        self.speed, self.mode, self.rpm = 42, 1, 1650
        self.requests, self.connections, self.services = [], 0, set()
        self.lock = threading.Lock()

    def run(self):
        while True:
            try:
                c, _ = self.srv.accept()
            except OSError:
                return
            with self.lock:
                self.connections += 1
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
            while len(buf) >= 6:
                ln = struct.unpack(">I", buf[:4])[0]
                if len(buf) < 6 + ln:
                    break
                body, buf = buf[6:6 + ln], buf[6 + ln:]
                ecu, uds = body[1], body[2:]
                with self.lock:
                    self.requests.append((time.monotonic(), ecu, bytes(uds)))
                    self.services.add(uds[0])
                resp = self.answer(ecu, uds)
                if resp is not None:
                    c.sendall(struct.pack(">IH", len(resp) + 2, 1) + bytes([ecu, 0xF4]) + resp)

    def answer(self, ecu, uds):
        if ecu == 0x12 and uds == b"\x01\x0d":
            return bytes([0x41, 0x0D, self.speed])
        if ecu == 0x12 and uds == b"\x01\x0c":
            if self.rpm is None:
                return bytes([0x7F, 0x01, 0x12])          # a DME that does not give the engine speed
            r = self.rpm * 4
            return bytes([0x41, 0x0C, r >> 8, r & 0xFF])
        if ecu == 0x18:
            return None                                   # a unit that never answers
        if uds[0] == 0x22 and ecu == 0x29 and 0xD000 <= (uds[1] << 8 | uds[2]) <= 0xD003:
            did = uds[1] << 8 | uds[2]
            val = bytes([self.mode, 0x10]) if did == 0xD002 else bytes([did & 0xFF])
            return bytes([0x62, uds[1], uds[2]]) + val
        return bytes([0x7F, uds[0], 0x31])


def frames(sock, seconds):
    out, end = [], time.monotonic() + seconds
    while time.monotonic() < end:
        sock.settimeout(max(0.05, end - time.monotonic()))
        try:
            out.append(FRAME.unpack(sock.recv(64)))
        except socket.timeout:
            pass
    return out


def main():
    fails = []
    def check(cond, what):
        print(("ok   " if cond else "FAIL ") + what)
        if not cond:
            fails.append(what)

    gw = Gateway(); gw.start()
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); rx.bind(("127.0.0.1", 0))
    udp = rx.getsockname()[1]
    tmp = tempfile.mkdtemp(prefix="taxiw_")
    # --probe / --mode-file from an older plugin are accepted and ignored
    args = [WORKER, "--host", "127.0.0.1", "--port", str(gw.port), "--transport", "hsfz", "--udp-port", str(udp),
            "--interval", "1000", "--probe", "--mode-file", os.path.join(tmp, "mode.txt"), "--log-dir", tmp]
    w = subprocess.Popen(args, stderr=subprocess.PIPE)
    try:
        got = frames(rx, 6.5)
        speeds = [f for f in got if f[2] == OK]
        check(5 <= len(got) <= 8, f"about one frame per second ({len(got)} in 6.5 s)")
        check(len(speeds) >= 4 and all(f[1] == 42 for f in speeds), "speed 42 km/h read")
        check(all(f[3] == -1 and f[7] == -1 and f[8] == -1 and f[9] == -1 for f in got),
              "drive mode, CF0, gear and program unknown without the MOST watch")
        check(all(f[4] == 1 for f in speeds), "transport reported as gateway (HSFZ)")
        check(all(f[5] == 1650 for f in speeds), "engine speed 1650 rpm read (OBD 01 0C)")
        check(all(f[6] == -1 for f in got), "no watch state without --most-watch")
        check(not os.path.exists(os.path.join(tmp, "probe.log")), "no probe log without --most-watch")

        # a second worker while one runs: exits at once, before it logs or touches the link (v1.4 on the car)
        with gw.lock:
            conns_before = gw.connections
        second = subprocess.run(args, stderr=subprocess.PIPE, timeout=5)
        with gw.lock:
            conns_after = gw.connections
        check(second.returncode == 3, f"second worker leaves at once (rc {second.returncode})")
        check(conns_after - conns_before <= 2, "second worker did not connect")
        with gw.lock:
            pids = [t for t, e, u in gw.requests if e == 0x12 and u == b"\x01\x0d"]
            conns = gw.connections
        with gw.lock:
            rpms = [t for t, e, u in gw.requests if e == 0x12 and u == b"\x01\x0c"]
        check(len(rpms) == 2 and rpms[1] - rpms[0] > 4.5, f"steady speed: engine speed asked every 5 s ({len(rpms)} in {pids[-1] - pids[0]:.1f} s)")
        gaps = [b - a for a, b in zip(pids, pids[1:])]
        check(gaps and min(gaps) > 0.8, f"speed asked about once a second (min gap {min(gaps):.2f} s)")
        check(conns >= len(pids) - 1, f"connection given back after every cycle ({conns} connects, {len(pids)} reads)")
        check(gw.services <= {0x01}, f"only OBD 01 requests sent ({sorted(gw.services)})")

        # another app holds the diagnostic lease for 3 s
        lease = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); lease.bind(("127.0.0.1", 42861))
        got = frames(rx, 3.0)
        lease.close()
        check(any(f[2] == BUSY for f in got) and not any(f[2] == OK for f in got[1:]),
              f"BUSY while another app holds the lease ({[f[2] for f in got]})")
        got = frames(rx, 2.5)
        check(any(f[2] == OK for f in got), "speed back once the lease is free")

        # engine off, the DME still reporting a speed (what the car showed): rpm 0 goes to the plugin
        # v1.8.1: asked at once for an impossible speed (255) or a jump, else within 5 s
        def settle():                                     # steady 42 km/h, 1650 rpm; returns when a reading just happened
            gw.speed, gw.rpm = 42, 1650
            frames(rx, 1.2)
            with gw.lock: n = sum(u == b"\x01\x0c" for _, _, u in gw.requests)
            for _ in range(8):
                frames(rx, 1.0)
                with gw.lock: m = sum(u == b"\x01\x0c" for _, _, u in gw.requests)
                if m > n: return
        settle()
        gw.speed, gw.rpm = 255, 0
        got = [f for f in frames(rx, 2.5) if f[2] == OK and f[1] == 255]
        check(got and all(f[5] == 0 for f in got), "engine off, speed 255: rpm 0 in the same sample")
        settle()
        gw.speed, gw.rpm = 80, 0
        got = [f for f in frames(rx, 2.5) if f[2] == OK and f[1] == 80]
        check(got and all(f[5] == 0 for f in got), "speed jump 42 -> 80: rpm asked at once")
        gw.speed, gw.rpm = 80, 900
        got = [f for f in frames(rx, 2.5) if f[2] == OK]
        check(got and got[-1][5] == 900, "engine seen running again within a sample while the car moves")
        settle()
        gw.speed, gw.rpm = 37, 0                          # no jump: up to 5 s late, the owner's trade
        got = [f for f in frames(rx, 7.0) if f[2] == OK]
        check(got and got[-1][1] == 37 and got[-1][5] == 0, "engine off without a jump: rpm 0 within 5 s")
        gw.rpm = None
        got = [f for f in frames(rx, 2.5) if f[2] == OK]
        check(got and got[-1][5] == -1 and got[-1][1] == 37, "rpm not given: reported -1, speed still OK")
        gw.speed, gw.rpm = 42, 1650

    finally:
        w.terminate()
        try:
            w.wait(5)
        except subprocess.TimeoutExpired:
            w.kill()
    check(w.returncode in (0, -15), f"worker stops cleanly on SIGTERM ({w.returncode})")

    def drain():
        rx.setblocking(False)
        try:
            while rx.recv(64): pass
        except BlockingIOError:
            pass
        rx.setblocking(True)

    # v1.6.2 MOST watch: no DSI on a PC, so both watchers report "no access" (104) and the speed keeps coming;
    # stopping the worker stops its watcher processes too
    drain()
    watch = [WORKER, "--host", "127.0.0.1", "--port", str(gw.port), "--transport", "hsfz", "--udp-port", str(udp),
             "--interval", "1000", "--most-watch", "--log-dir", tmp]
    w = subprocess.Popen(watch, stderr=subprocess.PIPE)
    got = [f for f in frames(rx, 3.5) if f[2] == OK]
    kids = subprocess.run(["pgrep", "-P", str(w.pid)], stdout=subprocess.PIPE, text=True).stdout.split()
    w.send_signal(signal.SIGTERM)
    w.wait(10)
    time.sleep(0.3)
    left = [k for k in kids if os.path.exists(f"/proc/{k}") and open(f"/proc/{k}/stat").read().split()[2] != "Z"]
    check(got and all(f[3] == -1 and f[7] == -1 for f in got), "no DSI: drive mode stays unknown")
    check(got and got[-1][6] == 104 and all(f[1] == 42 for f in got), f"MOST watch without DSI: no access, speed still read ({[f[6] for f in got]})")
    check(len(kids) == 2 and not left, f"two watcher processes, both gone after stop ({kids}, left {left})")
    log = open(os.path.join(tmp, "probe.log")).read()
    check("most watch start" in log and "most watch 05.00: no DSI library" in log and "most watch C0.05: no DSI library" in log
          and "most watch stop" in log, "MOST watch logged")

    # no gateway at all (drop what the first worker left in the socket)
    drain()
    dead = socket.socket(); dead.bind(("127.0.0.1", 0)); port = dead.getsockname()[1]; dead.close()
    w = subprocess.Popen([WORKER, "--host", "127.0.0.1", "--port", str(port), "--transport", "hsfz",
                          "--udp-port", str(udp), "--cycles", "3"], stderr=subprocess.PIPE)
    got = frames(rx, 3.5); w.wait(5)
    check(got and all(f[2] == DOWN and f[1] == -1 for f in got), f"DOWN with no gateway ({[f[2] for f in got]})")

    # v1.8.2: the path that worked last. "most" remembered, but no DSI here: the gateway is used in the next cycle and
    # replaces the note; without any speed the note is forgotten after 15 cycles, not before
    link = os.path.join(tmp, "link")
    def auto(port, cycles, interval="250"):
        drain()
        return subprocess.Popen([WORKER, "--host", "127.0.0.1", "--port", str(port), "--udp-port", str(udp), "--interval", interval,
                                 "--link-file", link, "--cycles", str(cycles)], stderr=subprocess.PIPE)
    open(link, "w").write("most\n")
    w = auto(gw.port, 4); got = frames(rx, 2.0); w.wait(5)
    check(got and any(f[2] == OK and f[4] == 1 for f in got[:3]), f"MOST remembered but gone: gateway at once ({[f[2] for f in got]})")
    check(open(link).read() == "hsfz\n", "the gateway is remembered instead")
    for cycles, kept in ((14, True), (15, False)):
        open(link, "w").write("most\n")
        w = auto(port, cycles); w.wait(30)
        check(os.path.exists(link) == kept, f"no speed for {cycles} cycles: note {'kept' if kept else 'forgotten'}")
    print("probe.log:\n" + open(os.path.join(tmp, "probe.log")).read())
    if fails:
        print(f"{len(fails)} check(s) failed"); sys.exit(1)
    print("test_taxi_worker: OK")


if __name__ == "__main__":
    main()
