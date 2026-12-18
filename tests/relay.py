"""Loopback test using the real relay and two independent simulations."""
import collections
import select
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from relay import EXPIRY, PACKET, PORT, Relay


def routing():
    relay = Relay()
    host = b"AOR1\x01" + bytes(PACKET - 5)
    guest = b"AOR1\x00" + bytes(PACKET - 5)
    assert not relay.route(host[:-1], "A", 0)
    assert not relay.route(host, "A", 0)
    assert not relay.route(host, "C", 1)
    assert not relay.route(guest, "A", 1)
    assert not relay.route(guest[:5] + b"z" + guest[6:], "B", 1)
    assert relay.route(guest, "B", 1) == "A"
    assert relay.route(host, "A", 1) == "B"
    assert not relay.route(host, "A", 2 + EXPIRY)


def loopback(command):
    relay = Relay()
    count = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", PORT))
        pending = collections.deque()
        with subprocess.Popen(command + ["--relay"]) as peer:
            try:
                while peer.poll() is None:
                    now = time.monotonic()
                    while pending and pending[0][0] <= now:
                        _, data, target = pending.popleft()
                        sock.sendto(data, target)
                    delay = max(0, pending[0][0] - now) if pending else 0.1
                    if not select.select([sock], [], [], delay)[0]:
                        continue
                    data, source = sock.recvfrom(PACKET + 1)
                    assert len(data) == PACKET and data[:4] == b"AOR1"
                    target = relay.route(data, source, time.monotonic())
                    if target:
                        count += 1
                        if count % 17 == 0:
                            continue
                        if count % 13 == 0:
                            data = data[:-1] + bytes([data[-1] ^ 1])
                        # Simulate 48 ms round-trip time in addition to loss.
                        pending.append((time.monotonic() + 0.024, data, target))
                        if count % 11 == 0:
                            pending.append(pending[-1])
                assert peer.returncode == 0 and count > 1100
            finally:
                if peer.poll() is None:
                    peer.terminate()


if __name__ == "__main__":
    routing()
    loopback(sys.argv[1:])
