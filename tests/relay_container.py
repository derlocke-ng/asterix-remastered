"""Probe a relay published on loopback with two independent UDP sockets."""
import secrets
import socket
import time

# Only the routing header is visible to the server. No keys or game data.
def packet(room, role):
    return b"AOR1" + bytes([role]) + room + secrets.token_bytes(84)


def exchange(sender, receiver, message):
    sender.send(message)
    assert receiver.recv(512) == message, "Relay changed the packet"


def directory(host, guest):
    game, room = secrets.token_bytes(4), secrets.token_bytes(8)
    one, two = secrets.token_bytes(32), secrets.token_bytes(32)

    def request(client, op, key, status, media=game):
        body = b"AOL1" + op + media + room + key
        client.send(body.ljust(105, b"\0"))
        reply = client.recv(512)
        assert len(reply) == 105 and reply[:17] == b"AOL1" + status + media + room
        return reply

    assert request(guest, b"?", b"", b"L")[19] == 0  # Private game stays invisible.
    request(host, b"H", one, b"W")
    different = bytes([game[0] ^ 1]) + game[1:]
    assert request(guest, b"?", b"", b"L", different)[19] == 0
    entry = request(guest, b"?", b"", b"L")
    assert entry[19] == 1 and entry[20:28] == room and one not in entry
    request(guest, b"J", two, b"G", different)
    assert request(guest, b"J", two, b"P")[49:81] == one
    assert request(guest, b"?", b"", b"L")[19] == 0
    assert request(host, b"H", one, b"P")[49:81] == two
    assert request(guest, b"J", two, b"P")[49:81] == one
    request(guest, b"J", secrets.token_bytes(32), b"G")
    print("Public listing, compatibility, seat reservation and retries passed")


def check():
    room = secrets.token_bytes(16)
    host_packet, guest_packet = packet(room, 1), packet(room, 0)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as host, \
         socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as guest:
        for client in (host, guest):
            client.settimeout(0.25)
            client.connect(("127.0.0.1", 29297))
        deadline = time.monotonic() + 10
        while True:
            try:
                host.send(host_packet)
                exchange(guest, host, guest_packet)
                break
            except (socket.timeout, ConnectionRefusedError):
                if time.monotonic() >= deadline:
                    raise
                time.sleep(0.1)
        # A retry during startup may have left an extra host packet queued.
        exchange(host, guest, host_packet)
        guest.send(packet(secrets.token_bytes(16), 0))
        guest.send(guest_packet[:-1])
        exchange(guest, host, packet(room, 0))
        directory(host, guest)
    print("Forwarding and room isolation passed on UDP 29297")


if __name__ == "__main__":
    check()
