#!/usr/bin/env python3
"""Small, in-memory relay for two-player private rooms. No game files needed."""
import argparse
import signal
import socket
import time

PORT = 29297
PACKET = 21 + 24 + 16 + 44  # authenticated route, nonce, tag, encrypted game packet
EXPIRY = 20
MAX_ROOMS = 256
MAX_PPS = 240


class Relay:
    def __init__(self):
        self.rooms = {}
        self.last_cleanup = 0

    def expire(self, now):
        if now - self.last_cleanup < 1:
            return
        self.last_cleanup = now
        for room, peers in list(self.rooms.items()):
            for role, peer in list(peers.items()):
                if now - peer[1] > EXPIRY:
                    del peers[role]
            if not peers:
                del self.rooms[room]

    def route(self, data, source, now):
        self.expire(now)
        if len(data) != PACKET or data[:4] != b"AOR1" or data[4] > 1:
            return
        role, room = data[4], data[5:21]
        if room not in self.rooms and len(self.rooms) >= MAX_ROOMS:
            return
        peers = self.rooms.setdefault(room, {})
        other = peers.get(1 - role)
        if other and source == other[0]:
            return
        address, _, start, count = peers.get(role, (source, now, now, 0))
        if address != source:
            return
        if now - start >= 1:
            start, count = now, 0
        if count >= MAX_PPS:
            return
        peers[role] = (address, now, start, count + 1)
        if other:
            return other[0]


def serve(bind):
    relay = Relay()
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind((bind, PORT))
        sock.settimeout(1)
        print(f"Co-op relay listening on {bind} UDP {PORT}", flush=True)
        while True:
            try:
                data, source = sock.recvfrom(PACKET + 1)
            except socket.timeout:
                relay.expire(time.monotonic())
                continue
            except ConnectionResetError:
                continue
            target = relay.route(data, source, time.monotonic())
            if target:
                try:
                    sock.sendto(data, target)
                except OSError:
                    pass  # The clients can recover from dropped datagrams.


def stop(signum, frame):
    # PID 1 in a container needs an explicit handler for docker/podman stop.
    raise SystemExit(0)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, stop)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1", help="IPv4 interface to listen on")
    try:
        serve(parser.parse_args().bind)
    except KeyboardInterrupt:
        pass
