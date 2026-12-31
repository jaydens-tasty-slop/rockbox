/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A stand-in for the Bluetooth stack's bt_link.h: a thread that carries the
 * messages over the link between simulators, compiled as sim_link. With it
 * the tests of the link and the session run through player-link-bt.c. */
#include <pthread.h>
#include <string.h>
#include <time.h>
#include "bt_link.h"
#include "player_link.h"

extern const struct player_link_api sim_link;

#define IN_FLIGHT_MAX 3         /* the controller's buffers */

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;   /* sim_link's */
static pthread_t thread;
static const struct bt_link_callbacks *callbacks;
static bool running, calling, up;

#define LOCKED(call) ({ pthread_mutex_lock(&mutex); \
    __typeof__(call) result_ = (call); pthread_mutex_unlock(&mutex); result_; })
#define LOCKED_VOID(call) do { pthread_mutex_lock(&mutex); call; \
    pthread_mutex_unlock(&mutex); } while (0)

enum bt_status bt_status(void) { return BT_STATUS_ON; }

static void deliver(void)
{
    static uint8_t data[PLAYER_LINK_MESSAGE_MAX];
    int size;

    while ((size = LOCKED(sim_link.receive(NULL, data, sizeof(data)))) > 0)
        callbacks->receive(data, size);
}

static void tell_up(void)
{
    struct bt_link_peer peer = { .rssi = -50 };

    strncpy(peer.name, sim_link.peer_name(0), sizeof(peer.name) - 1);
    up = true;
    calling = false;
    callbacks->up(&peer, sim_link.is_caller());
}

static void tell_down(void)
{
    static const enum bt_link_end ends[] = {
        [PLAYER_LINK_END_LOCAL] = BT_LINK_END_LOCAL,
        [PLAYER_LINK_END_PEER] = BT_LINK_END_PEER,
        [PLAYER_LINK_END_LOST] = BT_LINK_END_LOST,
        [PLAYER_LINK_END_NO_ANSWER] = BT_LINK_END_NO_ANSWER,
    };

    up = calling = false;
    callbacks->down(ends[sim_link.end_reason()]);
}

static void pull(void)
{
    /* Between the two calls below the message is in neither's count */
    const struct timespec gap = { 0, 500000 };
    static uint8_t data[BT_LINK_MESSAGE_MAX];
    size_t size;

    while (LOCKED(sim_link.send_waiting(0)) < IN_FLIGHT_MAX
           && (size = callbacks->next(data, sizeof(data))) > 0)
    {
        nanosleep(&gap, NULL);
        LOCKED(sim_link.send(0, data, size));
    }
}

static void *carry(void *unused)
{
    const struct timespec pause = { 0, 500000 };

    (void)unused;
    while (running)
    {
        enum player_link_state state = LOCKED(sim_link.state());
        if (state == PLAYER_LINK_CONNECTED && !up)
            tell_up();
        if (up)
            deliver();
        if (state == PLAYER_LINK_CONNECTED)
            pull();
        else if (state != PLAYER_LINK_CONNECTING && (up || calling))
            tell_down();
        nanosleep(&pause, NULL);
    }
    return NULL;
}

bool bt_link_open(const char *service, const char *name,
                  const struct bt_link_callbacks *cb)
{
    if (sim_link.open(service, name) != PLAYER_LINK_OK)
        return false;
    callbacks = cb;
    running = true;
    up = calling = false;
    pthread_create(&thread, NULL, carry, NULL);
    return true;
}

void bt_link_close(void)
{
    running = false;
    pthread_join(thread, NULL);
    sim_link.close();
}

bool bt_link_search(bool start)
{
    if (start)
        return LOCKED(sim_link.search()) == PLAYER_LINK_OK;
    LOCKED_VOID(sim_link.search_stop());
    return true;
}

bool bt_link_searching(void)
{
    return LOCKED(sim_link.state()) == PLAYER_LINK_SEARCHING;
}

int bt_link_found(struct bt_link_peer *peers, int max)
{
    struct player_link_found list[PLAYER_LINK_FOUND_MAX];
    int count = LOCKED(sim_link.found(list, PLAYER_LINK_FOUND_MAX)), same = 0;

    for (int i = 0; i < count && same < max; i++)
        if (list[i].same_service)
        {
            memcpy(peers[same].addr.b, list[i].address.bytes, 6);
            memcpy(peers[same].name, list[i].name, sizeof(peers[same].name));
            peers[same++].rssi = -50;
        }
    return same;
}

bool bt_link_connect(const bt_addr_t *addr)
{
    struct player_link_address address;
    bool called;

    memcpy(address.bytes, addr->b, sizeof(address.bytes));
    pthread_mutex_lock(&mutex);
    called = sim_link.connect(&address) == PLAYER_LINK_OK;
    calling = called || calling;
    pthread_mutex_unlock(&mutex);
    return called;
}

void bt_link_disconnect(void) { LOCKED_VOID(sim_link.disconnect()); }

enum bt_link_state bt_link_state(void)
{
    enum player_link_state state = LOCKED(sim_link.state());

    if (up)
        return BT_LINK_UP;
    if (calling || state >= PLAYER_LINK_CONNECTING)
        return BT_LINK_CALLING;
    return BT_LINK_OPEN;
}

void bt_link_kick(void) { }     /* carry() looks often enough */

int bt_link_in_flight(void) { return LOCKED(sim_link.send_waiting(0)); }
