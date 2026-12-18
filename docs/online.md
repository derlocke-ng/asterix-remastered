# Online co-op

Both players need the same game version and matching game files. Choose either
two standalone European cartridges or two matching PC installations. Each device
runs the game locally. Only timing, controller inputs and checks for matching
game state travel between players.

## Play with a friend

1. Ask the person running the relay for its IPv4 address. This release has no hosted server.
2. Select your game in the launcher. Cycle **1P / Solo** to **Online host**.
   Type or paste the server address, press **Invite**, then send the copied
   invite privately to your friend. Press **Launch game**.
3. On the other device, select the same game and **Online join**. Press **Paste**
   with the complete invite on the clipboard, then **Launch game**. Join within
   a minute. The host plays Obelix and the guest plays Asterix.
4. Esc leaves the session. Create a fresh invitation for each new game.

The invitation includes a random secret. Anyone with a copy can join an empty
seat. The launcher keeps it out of settings and logs. Clear the clipboard
after sharing if your device keeps clipboard history.

Network play starts in the Village on Medium with SNES behavior and the
original playfield. Player one leads the camera and exits. Crossing, stadium
events and the bull share one contestant or vehicle. Network games skip
story and scoring screens. Saving, cheats and rewind are disabled.

## Run a relay

A small machine with Python 3 and a reachable IPv4 address is enough. Use
[tools/relay.py](../tools/relay.py) from the same release. It needs no game files
or additional Python packages. To test on one machine, run the script with
no arguments and enter `127.0.0.1` in the launcher.

For internet play, allow inbound **UDP 29297** on the server and run the
following as an unprivileged user. Use a specific interface address in place of
`0.0.0.0` to limit which interfaces accept packets.

```sh
python3 tools/relay.py --bind 0.0.0.0
```

Only the relay needs to be reachable. Both players make outbound UDP connections.
If the relay itself is behind a router, forward UDP 29297 to it. Keep the LAN
mode on UDP 29296 private. Stop the relay with Ctrl+C.

The relay handles up to 256 rooms in memory. It pairs two source addresses
per room, limits traffic to 240 packets per second per seat and forgets idle
seats after 20 seconds. Anyone able to reach it can create a room. Restrict
inbound traffic to your group when running a private server.

## Connection and performance

- If joining times out, check UDP 29297, the server address and the entire
  invitation. Both players must select **Online**. A network that blocks UDP
  will prevent this transport from connecting.
- A version or game mismatch requires matching builds and game files. For
  cartridges, check that both players selected the same standalone or paired mode.
- Each client sends 105-byte packets, typically about 60 per second. Together
  the two directions use about 45 MB of relay outbound payload per hour before
  headers and retransmissions. Pick a server near both players.
- Each packet carries sixteen frames of input history. The game waits when a
  required input is missing. High latency can slow play. Disconnects and
  simulation mismatches end the session. There is no mid-game reconnect.
- The two clients use XChaCha20-Poly1305 through [Monocypher](https://monocypher.org/)
  to authenticate and encrypt game packets. The relay sees the room identifier,
  player roles, timing and network addresses. It never needs the invite secret.

Testing so far used independent clients on one machine, including a simulated
48 ms round trip, dropped packets, altered packets and duplicates. A full
campaign across separate internet connections still needs testing.
