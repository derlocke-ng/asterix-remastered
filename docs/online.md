# Online co-op

Install the same app version on both devices. Each player selects their own
PC game, European SNES cartridge or cartridge with PC support files.
Since v0.2.7 these choices can be mixed in public, private and LAN games.
Game files stay on each device.

## Find a public game

Select your game file and press **Find game**. The browser refreshes every
few seconds and lists open seats for your app version. The browser shows
the server, lobby code and wait time.

- **Join as Asterix** by selecting a row. The first guest gets the seat.
- **Open lobby** to host as Obelix. Anyone with the same app version can join.
  The game shows your lobby code while you wait. Press Esc or the pause
  button to leave. A filled lobby immediately disappears from the list.
- Use the arrow keys or D-pad to move and Enter or the confirm button to
  select. Left and right change pages. **Refresh** or F5 checks again.

Opening the browser never lists you. To change servers, go back, select
**Online host**, edit the server field, then open **Find game** again.
Public lobbies require the v0.2.6 relay or newer. Private invites still
work on older relays and never appear in the browser.

## Invite a friend privately

1. Select your game in the launcher. Cycle **1P / Solo** to **Online host**.
   The server field starts with `asterix.kiwi-network.eu`. To use another
   relay, replace it with a hostname or IPv4 address, without a scheme or port.
   The launcher remembers your choice.
2. Press **Invite**, send the copied invite privately to your friend and press
   **Launch game**. The invite includes the server address.
3. On the other device, select your game and **Online join**. Press **Paste**
   with the complete invite on the clipboard, then **Launch game**. Join within
   a minute. The host plays Obelix and the guest plays Asterix.
4. Esc leaves the session. Create a fresh invitation for each new game.

The invitation includes a random secret. Anyone with a copy can join an empty
seat. The launcher keeps it out of settings and logs. Clear the clipboard
after sharing if your device keeps clipboard history.

## Playing together

Network play starts in the Village on Medium with SNES behavior and the
original playfield. Player one leads the camera and exits. Crossing, stadium
events and the bull share one contestant or vehicle. Network games skip
story and scoring screens. Saving, cheats and rewind are disabled.

When the editions differ, both clients switch to shared SNES gameplay rules
before the first frame. They agree on enemy update order, pickups, time limits
and collision maps. The PC player sees a narrower snow shaft in the mountain
bonus area, assembled from local tiles. Each device uses its own graphics,
HUD and audio. Solo and same-edition sessions keep their usual level data.

## Run a relay

Only the relay needs to be reachable. Players make outbound UDP connections.
The relay needs no game files, database or persistent volume. Pick one of the
following deployment methods.

### Docker or Podman

On a Linux server, download the matching image from the
[latest stable release](https://github.com/derlocke-ng/asterix-remastered/releases/latest).
Use `amd64` for Intel and AMD 64-bit machines or `arm64` for 64-bit ARM.
These are compressed container images. Load the archive directly.

```sh
engine=podman  # or docker
arch=amd64     # or arm64
file="asterix-relay-linux-$arch.tar.gz"
url=https://github.com/derlocke-ng/asterix-remastered/releases/latest/download
curl -fL "$url/$file" -o "$file"
curl -fL "$url/SHA256SUMS.txt" | grep -F "  $file" | sha256sum -c - &&
  "$engine" load -i "$file" &&
  "$engine" run -d --name asterix-relay --restart unless-stopped \
    --read-only --cap-drop=ALL --security-opt=no-new-privileges \
    --pids-limit=32 --memory=64m -p 29297:29297/udp localhost/asterix-relay:latest
```

Check startup with `"$engine" logs asterix-relay`. Look for
`Co-op relay listening on 0.0.0.0 UDP 29297`. The archive contains both
`latest` and a version tag. To upgrade, wait until nobody is playing,
stop and remove the old container, then repeat the steps above. Restarting
clears all active rooms.

### Build from source

From the repository root, Docker Compose can build and start the
[relay service](../relay/compose.yaml) in one command.

```sh
docker compose -f relay/compose.yaml up -d --build
```

For updates, wait for players to finish, pull the new release and repeat the
command. The directory uses the existing UDP port and needs no volumes.

For a manual build use `podman build -f relay/Dockerfile -t localhost/asterix-relay:latest tools`
or the same command with `docker`. Start it with the run command above.

### Python without a container

Run [tools/relay.py](../tools/relay.py) with Python 3 as an unprivileged user.
For local testing, omit the arguments and enter `127.0.0.1` in the launcher.
To accept remote players, specify the server interface or bind all IPv4 interfaces.

```sh
python3 tools/relay.py --bind 0.0.0.0
```

### Make it reachable

1. Allow inbound **UDP 29297** in the server and provider firewalls. If the
   server is behind a router, forward UDP 29297 to it. Keep LAN port 29296 private.
2. Point a DNS-only **A record** for the relay hostname at the server's public
   IPv4 address. For the built-in default, the record is `asterix` in the
   `kiwi-network.eu` zone. Both players must reach the same server because
   rooms live in memory. An HTTP reverse proxy cannot forward this traffic.
3. Check the hostname resolves to the intended IPv4 address. Start a game
   with a friend on another network. Clients look up the hostname each time
   they connect. Changing the server IP requires only a DNS update.

The relay handles up to 256 rooms in memory. It pairs two source addresses
per room, limits traffic to 240 packets per second per seat and forgets idle
seats after 20 seconds. Anyone able to reach it can create a room. Restrict
inbound traffic to your group when running a private server.
The directory holds up to 128 public entries, with up to four waiting hosts
per public IPv4 address. A host renews its listing while waiting. The entry
expires after eight seconds without a renewal.

## Connection and performance

- If joining times out, check UDP 29297 and the server address on both devices.
  For private games, check that the guest pasted the entire invitation.
- If the game reports a mismatch, check both app versions and starting levels.
  Two players using the same edition should use matching unmodified files.
  Mixed editions use a shared simulation and check for differences during play.
- Each client sends 105-byte packets, typically about 60 per second. Together
  the two directions use about 45 MB of relay outbound payload per hour before
  headers and retransmissions. Pick a server near both players.
- Each packet carries sixteen frames of input history. The game waits when a
  required input is missing. High latency can slow play. Disconnects and
  simulation mismatches end the session. There is no mid-game reconnect.
- The two clients use XChaCha20-Poly1305 through [Monocypher](https://monocypher.org/)
  to authenticate and encrypt game packets. The relay sees the room identifier,
  player roles, timing and network addresses. It never needs the invite secret.
- Public matching also sends the relay a version checksum and temporary
  public keys. Players use [Monocypher X25519](https://monocypher.org/manual/x25519)
  to agree on a session key. The relay introduces the players. Neither player's
  identity is verified. Use a private invite to play with a specific person.

Local tests cover the container, two independent clients and a simulated
48 ms round trip, dropped packets, altered packets and duplicates. A full
campaign across separate internet connections still needs testing.
