#!/usr/bin/env python3
"""Small, in-memory relay for two-player private rooms. No game files needed."""
import argparse
from dataclasses import dataclass
import signal
import socket
import time

PORT = 29297
PACKET = 21 + 24 + 16 + 44  # authenticated route, nonce, tag, encrypted game packet
EXPIRY = 20
MAX_ROOMS = 256
MAX_PPS = 240
LOBBY_TTL = 8
PAGE = 4
MAX_LOBBIES = 128


@dataclass
class Lobby:
    game: bytes
    host: tuple
    opened: float
    updated: float
    guest: tuple = None


class Relay:
    def __init__(self):
        self.rooms = {}
        self.lobbies = {}
        self.queries = {}
        self.last_cleanup = 0

    def expire(self, now):
        if now - self.last_cleanup < 1:
            return
        self.last_cleanup = now
        self.queries.clear()
        for key, entry in list(self.lobbies.items()):
            if now - entry.updated >= LOBBY_TTL:
                del self.lobbies[key]
        for room, peers in list(self.rooms.items()):
            for role, peer in list(peers.items()):
                if now - peer[1] > EXPIRY:
                    del peers[role]
            if not peers:
                del self.rooms[room]

    def directory(self, data, source, now):
        """One fixed-size reply to the sender. Private AOR1 rooms never enter this directory."""
        self.expire(now)
        if len(data) != PACKET or data[:4] != b"AOL1":
            return
        ip = source[0]
        if len(self.queries) >= 1024 and ip not in self.queries:
            return
        self.queries[ip] = self.queries.get(ip, 0) + 1
        if self.queries[ip] > 60:
            return
        op, game, key = data[4:5], data[5:9], data[9:17]
        reply = bytearray(PACKET)
        reply[:17] = data[:17]
        if op == b"?":
            # The query nonce occupies the lobby ID field. Return IDs and ages only.
            rows = [(k, int(now - e.opened)) for k, e in self.lobbies.items()
                    if e.game == game and not e.guest and now - e.updated < LOBBY_TTL]
            pages = max(1, (len(rows) + PAGE - 1) // PAGE)
            page = min(data[17], pages - 1)
            rows = rows[page * PAGE:(page + 1) * PAGE]
            reply[4] = ord("L")
            reply[17:20] = bytes([page, pages, len(rows)])
            for i, (identifier, age) in enumerate(rows):
                offset = 20 + i * 10
                reply[offset:offset + 8] = identifier
                reply[offset + 8:offset + 10] = min(age, 65535).to_bytes(2, "little")
            return bytes(reply)
        public = data[17:49]
        if op not in (b"H", b"J", b"C") or not any(public):
            return
        seat = (source, public)
        entry = self.lobbies.get(key)
        if op == b"C":
            if entry and entry.host == seat and not entry.guest:
                del self.lobbies[key]
            return
        reply[17:49] = public
        if not entry and op == b"H":
            if (len(self.lobbies) >= MAX_LOBBIES or
                    sum(e.host[0][0] == ip and not e.guest for e in self.lobbies.values()) >= 4):
                reply[4] = ord("F")
                return bytes(reply)
            entry = self.lobbies[key] = Lobby(game, seat, now, now)
        # A match is reserved for exactly these two endpoints. Retries caused
        # by a lost response must get the same partner, never a new guest.
        reply[4] = ord("G")
        if not entry or game != entry.game or now - entry.updated >= LOBBY_TTL:
            return bytes(reply)
        if op == b"H":
            if entry.host != seat:
                return bytes(reply)
            if not entry.guest:
                entry.updated = now
                reply[4] = ord("W")
                return bytes(reply)
            other = entry.guest
        else:
            if source == entry.host[0] or public == entry.host[1] or (entry.guest and entry.guest != seat):
                return bytes(reply)
            if not entry.guest:
                entry.guest, entry.updated = seat, now
            other = entry.host
        reply[4] = ord("P")
        reply[49:81] = other[1]
        return bytes(reply)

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
            now = time.monotonic()
            if data[:4] == b"AOL1":
                data = relay.directory(data, source, now)
                target = source if data else None
            else:
                target = relay.route(data, source, now)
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
