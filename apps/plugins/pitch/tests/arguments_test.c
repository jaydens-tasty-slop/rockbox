/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What shortcuts and other plugins can say */
#include "../../testing/check.h"
#include "../arguments.c"
#include "player_stub.h"

static bool run(const char *arguments)
{
    memset(&given, 0, sizeof(given));
    return arguments_run(arguments);
}

static void check_player(int pitch, int stretch)
{
    CHECK_NUMBER(player.pitch, pitch);
    CHECK_NUMBER(player.stretch, stretch);
}

static void test_pitch(void)
{
    player_reset(false);
    CHECK(!run("-p105.9"));
    check_player(10590, 10000);
    CHECK_TEXT(player.said, "Pitch: 105.90%");
    run("-p=94.39");
    check_player(9439, 10000);
    run("-p 100");
    check_player(10000, 10000);
    run("-p300");
    check_player(20000, 10000);
    CHECK_TEXT(player.said, "Pitch: 200.00%");
}

static void test_speed(void)
{
    player_reset(true);
    run("-s90");
    check_player(10000, 9000);
    run("-p50 -s50");
    check_player(5000, 10000);
}

/* Both are as given, whatever they were before */
static void test_speed_and_pitch(void)
{
    player_reset(true);
    run("-p100 -s40");
    run("-p200 -s400");
    check_player(20000, 20000);
    run("-s20 -p50");
    check_player(5000, 4000);
    run("-p200 -s100");
    check_player(20000, 5000);
}

static void test_speed_without_stretch(void)
{
    player_reset(false);
    run("-s90");
    check_player(10000, 10000);
    run("-k1 -s90");
    CHECK(player.can_stretch);
    check_player(10000, 9000);
    run("-k0");
    CHECK(!player.can_stretch);
    check_player(10000, 10000);
}

static void test_quiet_and_open(void)
{
    player_reset(true);
    CHECK(run("-q -p90 -s80 -g"));
    check_player(9000, 8889);
    CHECK_TEXT(player.said, "");
}

static void test_nonsense(void)
{
    static const char *const nonsense[] = {
        "", "-", "--", "-p", "-p=", "-p-50", "-pfast", "-s99999",
        "-k", "-kmaybe", "p105", "-p0",
    };

    for (unsigned i = 0; i < sizeof(nonsense) / sizeof(nonsense[0]); i++) {
        player_reset(true);
        CHECK(!run(nonsense[i]));
        check_player(10000, 10000);
    }
}

int main(void)
{
    test_pitch();
    test_speed();
    test_speed_and_pitch();
    test_speed_without_stretch();
    test_quiet_and_open();
    test_nonsense();
    return check_result();
}
