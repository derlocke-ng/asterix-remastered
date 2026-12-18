#ifndef AO_PEER_H
#define AO_PEER_H
#include "world.h"
typedef struct Peer Peer;
/* A local address selects LAN play. An IPv4#secret invite selects a relay.
 * Neither the invite nor its secret should be logged or persisted. */
enum { INVITE_CAP = 50 };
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
