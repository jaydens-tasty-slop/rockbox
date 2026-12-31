/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rocktochat: two players send each other drawings and handwriting */
#include "chat.h"
#include "plugintexts/bluetooth_english.h"

static void chat_begin(void)
{
    chat_log_clear();
    write_clear();
    outbox_clear();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct mp_game chat = {
        .id = "rocktochat", .version = 1, .texts = &bluetooth_texts,
        .title = BT_CHAT, .help = BT_CHAT_HELP,
        .play = &chat_screen, .start = chat_begin, .message = chat_message,
        .starts_at_once = true, .plays_on = true,
    };

    (void)parameter;
    return mp_run(&chat);
}
