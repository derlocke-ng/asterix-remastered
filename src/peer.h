#ifndef AO_PEER_H
#define AO_PEER_H
#include "world.h"
typedef struct Peer Peer;
/* Direct co-op on a trusted network. Each side owns a copy of the game.
 * The wire format contains only version/media checks, timing and controls. */
Peer *peer_open(const char *address, bool host, const World *w);
void peer_close(Peer *peer);
int peer_step(Peer *peer, const World *w, u16 local, u16 *first, u16 *second);
const char *peer_status(const Peer *peer);
u32 peer_digest(const World *w);
#endif
