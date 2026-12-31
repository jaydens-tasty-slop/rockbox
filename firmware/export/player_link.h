/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Messages between players, for plugins: games, chat, talkie.
 *
 * A plugin gets this as rb->player_link and never sees the radio beneath it.
 * There is one backend between simulators (player-link-sim.c); a Bluetooth
 * one can take its place without a change to a plugin.
 *
 * What a plugin may count on:
 * - Messages arrive whole, once and in order, or the link ends.
 * - No call waits. Searching and connecting go on in the background; poll
 *   state() and found().
 * - Nothing is promised about delay: expect 10 to 200 ms, varying.
 * What it must do:
 * - Call receive() or state() many times a second while the link is open:
 *   a backend may do its sending there.
 * - Before disconnect(), let send_waiting() come down to 0 if the last
 *   messages matter: those still waiting are dropped.
 * What it may not count on:
 * - More than one peer. The peer number is there so that this can change.
 */
#ifndef PLAYER_LINK_H
#define PLAYER_LINK_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLAYER_LINK_VERSION     1
#define PLAYER_LINK_MESSAGE_MAX 512     /* bytes; message_max() may say less */
#define PLAYER_LINK_NAME_MAX    32      /* UTF-8, with the final 0 */
#define PLAYER_LINK_FOUND_MAX   8

enum player_link_state
{
    PLAYER_LINK_CLOSED,
    PLAYER_LINK_IDLE,           /* open, neither searching nor connected */
    PLAYER_LINK_SEARCHING,      /* about 10 s by radio */
    PLAYER_LINK_CONNECTING,
    PLAYER_LINK_CONNECTED,
};

/* Returned as negative numbers */
enum player_link_error
{
    PLAYER_LINK_OK = 0,
    PLAYER_LINK_ERR_OFF = -1,   /* Bluetooth is off or missing */
    PLAYER_LINK_ERR_BUSY = -2,  /* a headset or a controller is connected, or
                                 * a file is being sent */
    PLAYER_LINK_ERR_STATE = -3, /* not possible in the present state */
    PLAYER_LINK_ERR_FULL = -4,  /* the send queue is full: try again later */
    PLAYER_LINK_ERR_SIZE = -5,  /* longer than message_max() */
    PLAYER_LINK_ERR_FAILED = -6,
};

/* Why the last link ended or was not made */
enum player_link_end
{
    PLAYER_LINK_END_NONE,
    PLAYER_LINK_END_LOCAL,      /* disconnect() or close() here */
    PLAYER_LINK_END_PEER,       /* the other player left */
    PLAYER_LINK_END_LOST,       /* out of range, switched off */
    PLAYER_LINK_END_NO_ANSWER,
};

struct player_link_address
{
    uint8_t bytes[6];
};

struct player_link_found
{
    struct player_link_address address;
    char name[PLAYER_LINK_NAME_MAX];
    int8_t rssi;                /* dBm; 0: not known */
    /* It is open for the same service. A radio may learn this only from
     * connecting, so `false` with service_known unset is a maybe. */
    bool same_service, service_known;
};

struct player_link_api
{
    int version;

    /* Be found, as `name`, by others that open the same `service` ("chess",
     * "talk": up to 15 characters). While it is open any of them can connect,
     * and nobody is asked: the plugin shows who it is before it plays,
     * records or sends anything of the user's. */
    int (*open)(const char *service, const char *name);
    void (*close)(void);        /* also when the plugin ends */

    enum player_link_state (*state)(void);
    enum player_link_end (*end_reason)(void);

    /* Starts one; an older result is dropped. Who searches or connects is
     * hard to find for others meanwhile: search in bursts, with pauses of
     * varying length, and let one side call while the other waits. Two that
     * call each other at once do get one link, or both get NO_ANSWER. */
    int (*search)(void);
    void (*search_stop)(void);
    /* Those found so far, also while it searches; returns how many */
    int (*found)(struct player_link_found *list, int max);

    int (*connect)(const struct player_link_address *to);
    void (*disconnect)(void);

    int (*peers)(void);         /* how many are connected: numbers 0.. */
    const char *(*peer_name)(int peer);
    /* The side that called connect() of the two. Both sides agree on it, so
     * it settles who is the host or moves first. */
    bool (*is_caller)(void);

    int (*message_max)(void);
    int (*send)(int peer, const void *data, size_t size);
    /* Messages not yet delivered to the other player's radio. Speech uses it: with many waiting,
     * a new one would arrive too late, so it is dropped instead. */
    int (*send_waiting)(int peer);
    /* One message: returns its size, 0 for none, or PLAYER_LINK_ERR_SIZE
     * if `max` was too small (the message is dropped). */
    int (*receive)(int *peer, void *data, size_t max);
};

#ifdef HAVE_PLAYER_LINK          /* this build has a backend */
extern const struct player_link_api player_link;
#endif

#endif /* PLAYER_LINK_H */
