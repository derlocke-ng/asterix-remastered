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
    print("Forwarding and room isolation passed on UDP 29297")


if __name__ == "__main__":
    check()
