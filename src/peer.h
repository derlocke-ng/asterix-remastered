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

/* Each side owns a copy of the game.
 * The wire format contains only version/media checks, timing and controls. */
Peer *peer_open(const char *address, bool host, const World *w);
void peer_close(Peer *peer);
int peer_step(Peer *peer, const World *w, u16 local, u16 *first, u16 *second);
const char *peer_status(const Peer *peer);
u32 peer_digest(const World *w);
#endif
