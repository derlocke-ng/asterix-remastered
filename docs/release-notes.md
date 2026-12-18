## Online invites and a self-hosted relay

- **Players** — Choose **Online host** and press **Invite**. Send the copied
  code privately. Your friend chooses **Online join** and presses **Paste**.
  Both players launch with the same build and game files.
- **Relay address** — The launcher starts with `asterix.kiwi-network.eu` and
  remembers a custom hostname or IPv4 address. The invite includes the server.
  Its private code stays out of settings.
- **Server operators** — [Host the relay with Docker or Podman](https://github.com/derlocke-ng/asterix-remastered/blob/v0.2.5/docs/online.md#run-a-relay).
  Download the Linux `amd64` or `arm64` relay archive for your server.
  Allow UDP 29297 and point a DNS A record at the server. Players only need
  the game download for their platform.

Local tests covered PC and SNES sessions through the container. Public play
requires the chosen relay to be running and reachable.

**Updating Android from v0.2.0 or later?** Install **Asterix-Obelix-Android.apk**
over the current app and choose **Update** to keep your saves and settings.
