#ifndef AO_PEER_H
#define AO_PEER_H
#include "world.h"

/* Default for new hosts. An individual host can override it in the launcher. */
#ifndef AO_DEFAULT_RELAY
#define AO_DEFAULT_RELAY "asterix.kiwi-network.eu"
#endif
typedef struct Peer Peer;
/* A local address selects LAN play. A hostname#secret or IPv4#secret invite selects a relay.
 * Neither the invite nor its secret should be logged or persisted. */
enum { RELAY_HOST_CAP = 255, INVITE_CAP = RELAY_HOST_CAP + 1 + 32 };
bool peer_valid_server(const char *server);
bool peer_invite(char out[INVITE_CAP], const char *address);
bool peer_valid_address(const char *text, bool relay);

/* Public lobbies are opt-in. The browser only requests matches for this
 * build and media. These short-lived identifiers are not private invites. */
enum { LOBBY_ROWS = 4, LOBBY_ID = 8 };
typedef struct {
    u8 id[LOBBY_ID];
    int seconds;
} LobbyRow;
typedef struct {
    LobbyRow row[LOBBY_ROWS];
    int page, pages, count;
    const char *status;
} LobbyPage;
typedef struct LobbyBrowser LobbyBrowser;
u32 peer_media(const Assets *assets, const EntityTables *tables);
LobbyBrowser *lobby_find(const char *server, u32 media);
void lobby_refresh(LobbyBrowser *browser, int page);
const LobbyPage *lobby_poll(LobbyBrowser *browser);
void lobby_close(LobbyBrowser *browser);
Peer *peer_public(const char *server, const u8 *joinId, const World *w);

/* Each side owns a copy of the game.
 * The wire format contains only version/media checks, timing and controls. */
Peer *peer_open(const char *address, bool host, const World *w);
void peer_close(Peer *peer);
int peer_step(Peer *peer, const World *w, u16 local, u16 *first, u16 *second);
const char *peer_status(const Peer *peer);
u32 peer_digest(const World *w);
#endif
