/* SPDX-License-Identifier: GPL-2.0-or-later */
/* player_link.h between simulators on one computer, over Unix sockets.
 *
 * Each open simulator has a listening socket and a text file with its service
 * and name in one directory; searching reads that directory. Nothing here has
 * a thread: every call first does what has come up since the last (pump()).
 *
 * To test under a radio's conditions:
 *   ROCKBOX_LINK_DIR=DIR       where players meet (default: the runtime
 *                              directory of the user)
 *   ROCKBOX_LINK_NAME=NAME     this player's name, over the plugin's
 *   ROCKBOX_LINK_DELAY=MIN-MAX ms a message takes, at random (default 15-60)
 *   ROCKBOX_LINK_SEARCH=MS     how long a search takes (default 1500)
 *   ROCKBOX_LINK_LOSE=MS       the link breaks that long after connecting
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "config.h"
#include "player_link.h"

#define SERVICE_MAX     16
#define QUEUE_SIZE      16
#define ANSWER_MS       5000

/* The first byte of a packet */
enum packet_type { PACKET_HELLO = 'H', PACKET_MESSAGE = 'M', PACKET_BYE = 'B' };

struct hello
{
    uint8_t type;
    uint8_t address[6];
    char service[SERVICE_MAX];
    char name[PLAYER_LINK_NAME_MAX];
};

struct queued
{
    long due;                           /* ms */
    size_t size;
    uint8_t packet[1 + PLAYER_LINK_MESSAGE_MAX];
};

static enum player_link_state link_state = PLAYER_LINK_CLOSED;
static enum player_link_end link_end = PLAYER_LINK_END_NONE;
static struct hello myself, other;
static struct player_link_address calling;
static bool caller;
static int listener = -1, link_socket = -1;
static long search_until, answer_until, lose_at;

static struct player_link_found found_list[PLAYER_LINK_FOUND_MAX];
static int found_count;

static struct queued queue[QUEUE_SIZE];
static int queue_first, queue_count;

static struct
{
    char directory[80];
    int delay_min, delay_max, search_ms, lose_ms;
} options;

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

static int option_number(const char *name, int fallback)
{
    const char *value = getenv(name);
    return value ? atoi(value) : fallback;
}

static void read_options(void)
{
    const char *directory = getenv("ROCKBOX_LINK_DIR");
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    const char *delay = getenv("ROCKBOX_LINK_DELAY");

    if (directory)
        snprintf(options.directory, sizeof(options.directory), "%s", directory);
    else
        snprintf(options.directory, sizeof(options.directory),
                 "%s/rockbox-link", runtime ? runtime : "/tmp");
    options.delay_min = 15;
    options.delay_max = 60;
    if (delay && sscanf(delay, "%d-%d", &options.delay_min,
                        &options.delay_max) == 1)
        options.delay_max = options.delay_min;
    if (options.delay_max < options.delay_min)
        options.delay_max = options.delay_min;
    options.search_ms = option_number("ROCKBOX_LINK_SEARCH", 1500);
    options.lose_ms = option_number("ROCKBOX_LINK_LOSE", 0);
}

/* DIRECTORY/001122334455.EXTENSION */
static void path_of(const uint8_t *address, const char *extension,
                    char *path, size_t size)
{
    snprintf(path, size, "%s/%02x%02x%02x%02x%02x%02x.%s", options.directory,
             address[0], address[1], address[2], address[3], address[4],
             address[5], extension);
}

static void socket_address(const uint8_t *address, struct sockaddr_un *to)
{
    memset(to, 0, sizeof(*to));
    to->sun_family = AF_UNIX;
    path_of(address, "sock", to->sun_path, sizeof(to->sun_path));
}

/* ---- The link ---- */

static void end_link(enum player_link_end why)
{
    static const uint8_t bye = PACKET_BYE;
    uint8_t unread[1];

    if (link_socket >= 0)
    {
        if (why == PLAYER_LINK_END_LOCAL)
            send(link_socket, &bye, 1, MSG_NOSIGNAL);
        /* Closed with something unread, it would give the other side an
         * error in place of the last messages */
        shutdown(link_socket, SHUT_RDWR);
        while (recv(link_socket, unread, sizeof(unread), MSG_DONTWAIT) > 0)
            ;
        close(link_socket);
        link_socket = -1;
    }
    queue_count = 0;
    link_end = why;
    if (link_state != PLAYER_LINK_CLOSED)
        link_state = PLAYER_LINK_IDLE;
}

static void begin_link(int socket, const struct hello *from, bool we_called)
{
    link_socket = socket;
    other = *from;
    other.name[PLAYER_LINK_NAME_MAX - 1] = '\0';
    caller = we_called;
    queue_count = 0;
    link_end = PLAYER_LINK_END_NONE;
    link_state = PLAYER_LINK_CONNECTED;
    lose_at = options.lose_ms ? now_ms() + options.lose_ms : 0;
}

/* Two that call each other: the lower address stays the caller */
static bool prefer_our_call(const struct hello *from)
{
    return link_state == PLAYER_LINK_CONNECTING
        && memcmp(from->address, calling.bytes, 6) == 0
        && memcmp(myself.address, from->address, 6) < 0;
}

static void answer_call(int socket)
{
    struct hello from;
    /* The caller sends this before anything else, right after connecting */
    struct timeval wait = { 0, 200000 };

    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    if (recv(socket, &from, sizeof(from), 0) != (ssize_t)sizeof(from)
        || from.type != PACKET_HELLO
        || strncmp(from.service, myself.service, SERVICE_MAX) != 0
        || link_state == PLAYER_LINK_CONNECTED
        || prefer_our_call(&from)
        || send(socket, &myself, sizeof(myself), MSG_NOSIGNAL) < 0)
    {
        close(socket);
        return;
    }
    if (link_socket >= 0)
        close(link_socket);
    fcntl(socket, F_SETFL, O_NONBLOCK);
    begin_link(socket, &from, false);
}

static void await_answer(void)
{
    struct hello from;
    ssize_t size = recv(link_socket, &from, sizeof(from), 0);

    if (size == (ssize_t)sizeof(from) && from.type == PACKET_HELLO)
        begin_link(link_socket, &from, true);
    else if (size >= 0 || errno != EAGAIN || now_ms() > answer_until)
        end_link(PLAYER_LINK_END_NO_ANSWER);
}

static void send_due(void)
{
    while (queue_count > 0 && now_ms() >= queue[queue_first].due)
    {
        const struct queued *next = &queue[queue_first];
        if (send(link_socket, next->packet, next->size, MSG_NOSIGNAL) < 0)
        {
            if (errno != EAGAIN)        /* what came before can be read */
                queue_count = 0;
            return;
        }
        queue_first = (queue_first + 1) % QUEUE_SIZE;
        queue_count--;
    }
}

/* ---- Searching ---- */

static void add_found(const char *file)
{
    struct player_link_found *entry = &found_list[found_count];
    unsigned int byte[6];
    char path[160], service[SERVICE_MAX] = "", name[PLAYER_LINK_NAME_MAX] = "";
    FILE *info;

    if (found_count == PLAYER_LINK_FOUND_MAX || !strstr(file, ".info")
        || sscanf(file, "%2x%2x%2x%2x%2x%2x", &byte[0], &byte[1], &byte[2],
                  &byte[3], &byte[4], &byte[5]) != 6)
        return;
    memset(entry, 0, sizeof(*entry));
    for (int i = 0; i < 6; i++)
        entry->address.bytes[i] = byte[i];
    if (memcmp(entry->address.bytes, myself.address, 6) == 0)
        return;

    snprintf(path, sizeof(path), "%s/%s", options.directory, file);
    info = fopen(path, "r");
    if (!info)
        return;
    if (fgets(service, sizeof(service), info)
        && fgets(name, sizeof(name), info))
    {
        service[strcspn(service, "\n")] = '\0';
        name[strcspn(name, "\n")] = '\0';
        strcpy(entry->name, name);
        entry->rssi = -40 - 10 * found_count;
        entry->same_service = strcmp(service, myself.service) == 0;
        entry->service_known = true;
        found_count++;
    }
    fclose(info);
}

static void finish_search(void)
{
    DIR *directory = opendir(options.directory);
    struct dirent *entry;

    found_count = 0;
    while (directory && (entry = readdir(directory)))
        add_found(entry->d_name);
    if (directory)
        closedir(directory);
    link_state = PLAYER_LINK_IDLE;
}

/* ---- What every call does first ---- */

static void pump(void)
{
    int socket;

    if (link_state == PLAYER_LINK_CLOSED)
        return;
    while ((socket = accept(listener, NULL, NULL)) >= 0)
        answer_call(socket);
    if (link_state == PLAYER_LINK_CONNECTING)
        await_answer();
    if (link_state == PLAYER_LINK_SEARCHING && now_ms() >= search_until)
        finish_search();
    if (link_state == PLAYER_LINK_CONNECTED)
    {
        if (lose_at && now_ms() >= lose_at)
            end_link(PLAYER_LINK_END_LOST);
        else
            send_due();
    }
}

/* ---- The interface ---- */

static void sim_close(void)
{
    char path[108];

    if (link_state == PLAYER_LINK_CLOSED)
        return;
    end_link(PLAYER_LINK_END_LOCAL);
    close(listener);
    listener = -1;
    path_of(myself.address, "sock", path, sizeof(path));
    unlink(path);
    path_of(myself.address, "info", path, sizeof(path));
    unlink(path);
    link_state = PLAYER_LINK_CLOSED;
}

static int sim_open(const char *service, const char *name)
{
    const char *other_name = getenv("ROCKBOX_LINK_NAME");
    struct sockaddr_un here;
    char path[108];
    pid_t pid = getpid();
    FILE *info;

    if (link_state != PLAYER_LINK_CLOSED)
        return PLAYER_LINK_ERR_STATE;
    read_options();
    srand(pid ^ now_ms());
    mkdir(options.directory, 0700);

    memset(&myself, 0, sizeof(myself));
    myself.type = PACKET_HELLO;
    myself.address[0] = 0x02;           /* a local address, not a maker's */
    for (int i = 0; i < 4; i++)
        myself.address[5 - i] = pid >> (8 * i);
    snprintf(myself.service, sizeof(myself.service), "%s", service);
    snprintf(myself.name, sizeof(myself.name), "%s",
             other_name ? other_name : name);

    socket_address(myself.address, &here);
    unlink(here.sun_path);
    listener = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0);
    if (listener < 0
        || bind(listener, (struct sockaddr *)&here, sizeof(here)) < 0
        || listen(listener, 4) < 0)
    {
        close(listener);
        return PLAYER_LINK_ERR_FAILED;
    }
    path_of(myself.address, "info", path, sizeof(path));
    info = fopen(path, "w");
    if (info)
    {
        fprintf(info, "%s\n%s\n", myself.service, myself.name);
        fclose(info);
    }
    found_count = 0;
    link_end = PLAYER_LINK_END_NONE;
    link_state = PLAYER_LINK_IDLE;
    return PLAYER_LINK_OK;
}

static enum player_link_state sim_state(void)
{
    pump();
    return link_state;
}

static enum player_link_end sim_end_reason(void)
{
    return link_end;
}

static int sim_search(void)
{
    pump();
    if (link_state != PLAYER_LINK_IDLE)
        return PLAYER_LINK_ERR_STATE;
    found_count = 0;
    search_until = now_ms() + options.search_ms;
    link_state = PLAYER_LINK_SEARCHING;
    return PLAYER_LINK_OK;
}

static void sim_search_stop(void)
{
    if (link_state == PLAYER_LINK_SEARCHING)
        link_state = PLAYER_LINK_IDLE;
}

static int sim_found(struct player_link_found *list, int max)
{
    int count;

    pump();
    count = found_count < max ? found_count : max;
    memcpy(list, found_list, count * sizeof(*list));
    return count;
}

static int sim_connect(const struct player_link_address *to)
{
    struct sockaddr_un there;

    sim_search_stop();
    pump();
    if (link_state != PLAYER_LINK_IDLE)
        return PLAYER_LINK_ERR_STATE;
    calling = *to;
    answer_until = now_ms() + ANSWER_MS;
    link_state = PLAYER_LINK_CONNECTING;
    socket_address(to->bytes, &there);
    link_socket = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0);
    /* A player that is gone: found out in the background, as by radio */
    if (link_socket < 0
        || connect(link_socket, (struct sockaddr *)&there, sizeof(there)) < 0
        || send(link_socket, &myself, sizeof(myself), MSG_NOSIGNAL) < 0)
        end_link(PLAYER_LINK_END_NO_ANSWER);
    return PLAYER_LINK_OK;
}

static void sim_disconnect(void)
{
    if (link_state == PLAYER_LINK_CONNECTED
        || link_state == PLAYER_LINK_CONNECTING)
        end_link(PLAYER_LINK_END_LOCAL);
}

static int sim_peers(void)
{
    return sim_state() == PLAYER_LINK_CONNECTED ? 1 : 0;
}

static const char *sim_peer_name(int peer)
{
    return peer == 0 ? other.name : "";
}

static bool sim_is_caller(void)
{
    return caller;
}

static int sim_message_max(void)
{
    return PLAYER_LINK_MESSAGE_MAX;
}

static int sim_send(int peer, const void *data, size_t size)
{
    struct queued *last, *next;
    long due;

    pump();
    if (link_state != PLAYER_LINK_CONNECTED || peer != 0)
        return PLAYER_LINK_ERR_STATE;
    if (size == 0 || size > PLAYER_LINK_MESSAGE_MAX)
        return PLAYER_LINK_ERR_SIZE;
    if (queue_count == QUEUE_SIZE)
        return PLAYER_LINK_ERR_FULL;

    due = now_ms() + options.delay_min
        + rand() % (options.delay_max - options.delay_min + 1);
    last = &queue[(queue_first + queue_count + QUEUE_SIZE - 1) % QUEUE_SIZE];
    if (queue_count > 0 && last->due > due)
        due = last->due;                /* in order */
    next = &queue[(queue_first + queue_count) % QUEUE_SIZE];
    next->due = due;
    next->size = size + 1;
    next->packet[0] = PACKET_MESSAGE;
    memcpy(next->packet + 1, data, size);
    queue_count++;
    return PLAYER_LINK_OK;
}

static int sim_send_waiting(int peer)
{
    pump();
    return peer == 0 ? queue_count : 0;
}

static int sim_receive(int *peer, void *data, size_t max)
{
    static uint8_t packet[1 + PLAYER_LINK_MESSAGE_MAX];
    ssize_t size;

    pump();
    if (link_state != PLAYER_LINK_CONNECTED)
        return 0;
    size = recv(link_socket, packet, sizeof(packet), 0);
    if (size < 0 && errno == EAGAIN)
        return 0;
    if (size <= 0)
    {
        end_link(PLAYER_LINK_END_LOST);
        return 0;
    }
    if (packet[0] != PACKET_MESSAGE)
    {
        end_link(PLAYER_LINK_END_PEER);
        return 0;
    }
    size--;
    if ((size_t)size > max)
        return PLAYER_LINK_ERR_SIZE;
    if (peer)
        *peer = 0;
    memcpy(data, packet + 1, size);
    return size;
}

const struct player_link_api player_link =
{
    .version = PLAYER_LINK_VERSION,
    .open = sim_open,
    .close = sim_close,
    .state = sim_state,
    .end_reason = sim_end_reason,
    .search = sim_search,
    .search_stop = sim_search_stop,
    .found = sim_found,
    .connect = sim_connect,
    .disconnect = sim_disconnect,
    .peers = sim_peers,
    .peer_name = sim_peer_name,
    .is_caller = sim_is_caller,
    .message_max = sim_message_max,
    .send = sim_send,
    .send_waiting = sim_send_waiting,
    .receive = sim_receive,
};
