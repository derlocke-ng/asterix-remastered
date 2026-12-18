"""Loopback test using the real relay and two independent simulations."""
import collections
import select
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from relay import EXPIRY, LOBBY_TTL, PACKET, PAGE, PORT, Relay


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


def lobbies():
    relay = Relay()
    query = b"AOL1?".ljust(PACKET, b"\0")
    client = ("browser", 1)
    assert relay.directory(query[:-1], client, 0) is None
    for i in range(PAGE + 1):
        host = (f"host{i}", 1)
        opening = (b"AOL1H" + bytes(4) + i.to_bytes(8, "little") + b"H" * 32).ljust(PACKET, b"\0")
        assert relay.directory(opening, host, 0)[4:5] == b"W"
    assert relay.directory(query, client, 1)[17:20] == bytes([0, 2, PAGE])
    next_page = query[:17] + b"\x01" + query[18:]
    assert relay.directory(next_page, client, 1)[17:20] == bytes([1, 2, 1])
    cancel = b"AOL1C" + opening[5:]
    relay.directory(cancel, client, 2)
    assert relay.directory(next_page, client, 2)[18] == 2
    relay.directory(cancel, host, 2)
    assert relay.directory(next_page, client, 2)[17:20] == bytes([0, 1, PAGE])
    assert relay.directory(query, client, LOBBY_TTL + 1)[19] == 0
    assert not relay.lobbies


def loopback(command, mode):
    relay = Relay()
    count = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", PORT))
        pending = collections.deque()
        dropped_match = False
        with subprocess.Popen(command + [mode]) as peer:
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
                    if data[:4] == b"AOL1":
                        reply = relay.directory(data, source, now)
                        if reply and reply[4:5] == b"P" and not dropped_match:
                            dropped_match = True
                        elif reply:
                            pending.append((now + 0.024, reply, source))
                        continue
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
                assert dropped_match == (mode == "--public")
            finally:
                if peer.poll() is None:
                    peer.terminate()


if __name__ == "__main__":
    routing()
    lobbies()
    loopback(sys.argv[1:3], sys.argv[3] if len(sys.argv) > 3 else "--relay")
