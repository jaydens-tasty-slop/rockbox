/* SPDX-License-Identifier: GPL-2.0-or-later */
/* "otp_test": all checks but those with Python. "otp_test codes" reads lines
 * "SECRET_IN_HEX COUNTER DIGITS" and writes the codes and the secret in
 * base32, there and back. */
#include "support.h"
#include "../accounts.h"
#include "../import.h"
#include "../moment.h"
#include "../otp_code.h"
#include "../view_state.h"
#include "../zones.h"

static int failures;

#define CHECK(what) do { \
        if (!(what)) { \
            failures++; \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #what); \
        } \
    } while (0)

static char memory[sizeof(struct account) * 12 + 5];
static struct account copy[12];
static struct import_work work;
static int copy_count;

static void load(void)
{
    accounts_load(memory, sizeof(memory));
}

static void keep_copy(void)
{
    copy_count = accounts.count;
    memcpy(copy, accounts.of, accounts.count * sizeof(copy[0]));
}

static bool is_copy(void)
{
    return accounts.count == copy_count &&
           !memcmp(copy, accounts.of, copy_count * sizeof(copy[0]));
}

static struct account made_up(int number, bool is_timed)
{
    struct account account = {
        .is_timed = is_timed, .counter_or_period = is_timed ? 30 : 7,
        .digits = 6, .secret_length = 20,
    };

    sprintf(account.name, "Site %d:user", number);
    memset(account.secret, 'a' + number, account.secret_length);
    return account;
}

static void fill(int count)
{
    empty_card();
    load();
    for (int i = 0; i < count; i++) {
        struct account account = made_up(i, i % 2 == 0);
        CHECK(accounts_add(&account) == ACCOUNTS_SAVED);
    }
}

/* ---- the sums ---- */

static void test_vectors(void)
{
    static const int counted[] = {          /* RFC 4226, appendix D */
        755224, 287082, 359152, 969429, 338314,
        254676, 287922, 162583, 399871, 520489,
    };
    static const struct { uint64_t time; int code; } timed[] = {
        { 59, 94287082 }, { 1111111109, 7081804 },  /* RFC 6238, SHA-1 */
        { 1111111111, 14050471 }, { 1234567890, 89005924 },
        { 2000000000, 69279037 }, { 20000000000, 65353130 },
    };
    const uint8_t *secret = (const uint8_t *)"12345678901234567890";

    for (int i = 0; i < 10; i++)
        CHECK(hotp_code(secret, 20, i, 6) == counted[i]);
    for (unsigned i = 0; i < ARRAYLEN(timed); i++)
        CHECK(hotp_code(secret, 20, timed[i].time / 30, 8) == timed[i].code);
}

static void test_against_old_sums(void)
{
    uint8_t secret[SECRET_SIZE];

    for (int i = 0; i < 20000; i++) {
        int length = 1 + rand() % SECRET_SIZE, digits = 1 + rand() % 9;
        uint64_t counter = (uint64_t)rand() << 32 | rand();
        for (int j = 0; j < length; j++)
            secret[j] = rand();
        CHECK(hotp_code(secret, length, counter, digits) ==
              old_code(secret, length, counter, digits));
    }
}

static void write_codes(void)
{
    char hex[2 * SECRET_SIZE + 1], text[2 * SECRET_SIZE];
    uint8_t secret[SECRET_SIZE], back[SECRET_SIZE];
    unsigned long long counter;
    int digits;

    while (scanf("%512s %llu %d", hex, &counter, &digits) == 3) {
        int length = strlen(hex) / 2;
        for (int i = 0; i < length; i++)
            sscanf(hex + 2 * i, "%2hhx", &secret[i]);
        base32_encode(secret, length, (uint8_t *)text, sizeof(text));
        int back_length = base32_decode(back, sizeof(back), (uint8_t *)text);
        printf("%d %s %d\n", hotp_code(secret, length, counter, digits),
               text, back_length == length && !memcmp(back, secret, length));
    }
}

/* ---- the file ---- */

/* Every byte that one program writes the other reads and writes again */
static void test_old_program(void)
{
    static char ours[8000], theirs[8000];
    long size, old_size;

    fill(5);
    CHECK(accounts_set_zone(-12600) == ACCOUNTS_SAVED);
    size = read_card_file("/data/otp.dat", ours, sizeof(ours));
    CHECK(size == 8 + 5 * 328);
    CHECK(old_load());
    CHECK(old_count() == 5 && old_zone() == -12600);
    for (int i = 0; i < 5; i++)
        CHECK(!memcmp(old_account(i), &accounts.of[i], sizeof(copy[0])));
    old_save();
    old_size = read_card_file("/data/otp.dat", theirs, sizeof(theirs));
    CHECK(old_size == size && !memcmp(ours, theirs, size));

    keep_copy();
    load();
    CHECK(accounts.state == ACCOUNTS_READY && is_copy());
    CHECK(accounts.zone == -12600);
}

static void test_changes(void)
{
    struct account account = made_up(9, false);
    int code;

    fill(5);
    CHECK(accounts_find("Site 3:user") == 3 && accounts_find("x") == -1);
    CHECK(accounts_swap(1, 2) == ACCOUNTS_SAVED);
    CHECK(accounts_find("Site 1:user") == 2);
    CHECK(accounts_remove(0) == ACCOUNTS_SAVED && accounts.count == 4);
    CHECK(accounts_replace(3, &account) == ACCOUNTS_SAVED);
    CHECK(accounts_use_counter(3, &code) == ACCOUNTS_SAVED);
    CHECK(code == hotp_code(account.secret, 20, 7, 6));
    CHECK(accounts.of[3].counter_or_period == 8);
    keep_copy();
    load();
    CHECK(is_copy());
    CHECK(accounts_remove_all() == ACCOUNTS_SAVED);
    load();
    CHECK(accounts.count == 0 && accounts.state == ACCOUNTS_READY);

    fill(12);
    CHECK(accounts_add(&account) == ACCOUNTS_FULL && accounts.count == 12);
    load();
    CHECK(accounts.count == 12 && accounts.state == ACCOUNTS_READY);
}

/* ---- numbers ---- */

static void test_numbers(void)
{
    static const uint64_t numbers[] = { 0, 9, 10, 4294967296, INT64_MAX,
                                        UINT64_MAX };
    char text[NUMBER_TEXT], wanted[NUMBER_TEXT];

    for (unsigned i = 0; i < ARRAYLEN(numbers); i++) {
        write_number(text, numbers[i]);
        snprintf(wanted, sizeof(wanted), "%llu",
                 (unsigned long long)numbers[i]);
        CHECK(!strcmp(text, wanted));
    }
}

/* ---- a card that fails ---- */

static struct account other;
static int used_code;

static enum accounts_result change_add(void) { return accounts_add(&other); }
static enum accounts_result change_replace(void)
{
    return accounts_replace(1, &other);
}
static enum accounts_result change_remove(void) { return accounts_remove(1); }
static enum accounts_result change_swap(void) { return accounts_swap(0, 1); }
static enum accounts_result change_all(void) { return accounts_remove_all(); }
static enum accounts_result change_zone(void)
{
    return accounts_set_zone(3600);
}
static enum accounts_result change_counter(void)
{
    return accounts_use_counter(1, &used_code);
}

static enum accounts_result (*const changes[])(void) = {
    change_add, change_replace, change_remove, change_swap, change_all,
    change_zone, change_counter,
};

static long file_bytes(char *data)
{
    return read_card_file("/data/otp.dat", data, 8000);
}

/* After a failure memory and card hold what they held before, or, only where
 * the player stopped, what they were to hold */
static void check_after_failure(enum accounts_result result, bool stopped,
                                const char *before, long before_size,
                                const char *after, long after_size)
{
    static char now[8000];
    long size;
    bool is_before, is_after, was_kept = is_copy();

    load();                             /* completes what was cut off */
    size = file_bytes(now);
    is_before = size == before_size && !memcmp(now, before, size);
    is_after = size == after_size && !memcmp(now, after, size);
    CHECK(is_before || is_after);
    if (result == ACCOUNTS_SAVED)
        CHECK(is_after);
    else {
        CHECK(was_kept);
        CHECK(is_before || (stopped && result == ACCOUNTS_HALF_SAVED));
    }
    CHECK(accounts.state == ACCOUNTS_READY);
    CHECK(8 + accounts.count * 328 == size);
    CHECK(access(on_card("/data/otp.dat.saving"), F_OK) != 0);
}

/* Each change, with the card stopping at each thing it is asked to do, and
 * being full after each number of bytes */
static void test_failing_card(int change)
{
    static char before[8000], after[8000];
    long before_size, after_size, actions;

    other = made_up(8, false);
    fill(4);
    before_size = file_bytes(before);
    actions_done = 0;
    CHECK(changes[change]() == ACCOUNTS_SAVED);
    actions = actions_done;
    after_size = file_bytes(after);

    for (long i = 1; i <= actions; i++) {
        fill(4);
        keep_copy();
        used_code = 0;
        actions_until_stop = i;
        enum accounts_result result = changes[change]();
        actions_until_stop = -1;
        CHECK(result == ACCOUNTS_SAVED || change != ARRAYLEN(changes) - 1 ||
              used_code == -1);
        check_after_failure(result, true, before, before_size, after,
                            after_size);
    }
    for (long i = 0; i < after_size; i += i < 12 ? 1 : 97) {
        fill(4);
        keep_copy();
        bytes_until_full = i;
        enum accounts_result result = changes[change]();
        bytes_until_full = -1;
        CHECK(result == ACCOUNTS_NOT_SAVED);
        check_after_failure(result, false, before, before_size, after,
                            after_size);
    }
}

static void test_bad_writes(int change)
{
    static char before[8000];
    long size;

    other = made_up(8, false);
    fill(4);
    keep_copy();
    size = file_bytes(before);
    writes_go_bad = true;
    enum accounts_result result = changes[change]();
    writes_go_bad = false;
    CHECK(result == ACCOUNTS_NOT_SAVED);
    check_after_failure(result, false, before, size, before, size);
}

/* The first file of all */
static void test_first_save(void)
{
    other = made_up(8, false);
    enum accounts_result result = ACCOUNTS_NOT_SAVED;
    for (long i = 1; result != ACCOUNTS_SAVED; i++) {
        fill(0);
        actions_until_stop = i;
        result = change_add();
        actions_until_stop = -1;
        CHECK(accounts.count == (result == ACCOUNTS_SAVED));
        load();
        CHECK(accounts.state == ACCOUNTS_READY && accounts.count <= 1);
        CHECK(result != ACCOUNTS_SAVED || accounts.count == 1);
        CHECK(result != ACCOUNTS_NOT_SAVED || accounts.count == 0);
    }
}

static void test_unreadable(void)
{
    static char before[8000], now[8000];
    long size;

    fill(3);
    size = file_bytes(before);
    reads_fail = true;
    load();
    CHECK(accounts.state == ACCOUNTS_UNREADABLE && accounts.count == 0);
    reads_fail = false;
    CHECK(change_add() == ACCOUNTS_READ_ONLY && accounts.count == 0);
    CHECK(file_bytes(now) == size && !memcmp(before, now, size));

    /* it fails only when it is time to save */
    load();
    keep_copy();
    reads_fail = true;
    CHECK(change_remove() == ACCOUNTS_NOT_SAVED && is_copy());
    reads_fail = false;
    CHECK(file_bytes(now) == size && !memcmp(before, now, size));
}

static void test_folder_fault(void)
{
    static char before[8000], now[8000];
    long size;

    fill(3);
    size = file_bytes(before);
    folder_has_fault = true;
    load();
    CHECK(accounts.state == ACCOUNTS_CARD_FAULT && accounts.count == 3);
    CHECK(change_add() == ACCOUNTS_READ_ONLY && accounts.count == 3);
    folder_has_fault = false;
    CHECK(file_bytes(now) == size && !memcmp(before, now, size));
    load();
    CHECK(accounts.state == ACCOUNTS_READY && accounts.count == 3);

    /* no accounts, or none that can be seen? */
    empty_card();
    folder_has_fault = true;
    load();
    CHECK(accounts.state == ACCOUNTS_UNREADABLE);
    folder_has_fault = false;
}

static void test_changed_outside(void)
{
    static char other_file[8000];
    long size;

    fill(2);
    size = file_bytes(other_file);
    fill(4);
    write_card_file("/data/otp.dat", other_file, size);
    CHECK(change_swap() == ACCOUNTS_CHANGED_OUTSIDE && accounts.count == 2);
    CHECK(change_swap() == ACCOUNTS_SAVED);
}

/* ---- damaged files ---- */

static void test_damaged(void)
{
    static char data[8000], aside[8000];
    long size;

    fill(3);
    size = file_bytes(data);
    write_card_file("/data/otp.dat", data, size - 100);
    load();
    CHECK(accounts.state == ACCOUNTS_DAMAGED && accounts.count == 2);
    CHECK(change_remove() == ACCOUNTS_READ_ONLY && accounts.count == 2);
    CHECK(accounts_set_damaged_aside() == ACCOUNTS_SAVED);
    CHECK(change_swap() == ACCOUNTS_SAVED);
    CHECK(read_card_file("/data/otp-damaged-1.dat", aside, sizeof(aside)) ==
          size - 100 && !memcmp(aside, data, size - 100));
    load();
    CHECK(accounts.state == ACCOUNTS_READY && accounts.count == 2);

    write_card_file("/data/otp.dat", "rubbish and more", 16);
    load();
    CHECK(accounts.state == ACCOUNTS_DAMAGED && accounts.count == 0);
    CHECK(accounts_set_damaged_aside() == ACCOUNTS_SAVED);
    CHECK(access(on_card("/data/otp-damaged-2.dat"), F_OK) == 0);
    CHECK(change_add() == ACCOUNTS_SAVED);
    CHECK(accounts_have_aside() && accounts_remove_aside());
    CHECK(!accounts_have_aside() &&
          access(on_card("/data/otp-damaged-2.dat"), F_OK) != 0);

    write_card_file("/data/otp.dat", "", 0);
    load();
    CHECK(accounts.state == ACCOUNTS_DAMAGED);
}

/* A stop on the way loses neither what could be read nor the damaged file */
static void test_stop_while_setting_aside(void)
{
    static char data[8000], now[8000];

    enum accounts_result result = ACCOUNTS_NOT_SAVED;
    for (long i = 1; result != ACCOUNTS_SAVED; i++) {
        fill(3);
        long size = file_bytes(data) - 100;
        write_card_file("/data/otp.dat", data, size);
        load();
        actions_until_stop = i;
        result = accounts_set_damaged_aside();
        actions_until_stop = -1;
        load();
        CHECK(accounts.count == 2);
        accounts_have_aside();          /* completes one that was cut off */
        long aside = read_card_file("/data/otp-damaged-1.dat", now,
                                    sizeof(now));
        if (aside < 0)
            aside = file_bytes(now);
        CHECK(aside == size && !memcmp(now, data, size));
    }
}

static void test_too_many(void)
{
    static char data[8000], now[8000];
    long size;

    fill(12);
    size = file_bytes(data);
    accounts_load(memory, 5 * sizeof(struct account) + 8);
    CHECK(accounts.state == ACCOUNTS_TOO_MANY && accounts.count == 5);
    CHECK(change_remove() == ACCOUNTS_READ_ONLY);
    CHECK(file_bytes(now) == size && !memcmp(now, data, size));
}

/* Whatever is in the file, no use of it goes out of bounds */
static void test_random_files(void)
{
    static char data[8 + 3 * 328];

    for (int i = 0; i < 3000; i++) {
        for (unsigned j = 0; j < sizeof(data); j++)
            data[j] = rand();
        memcpy(data, "OTP1", 4);
        write_card_file("/data/otp.dat", data, sizeof(data));
        load();
        CHECK(accounts.count == 3);
        for (int j = 0; j < 3; j++) {
            struct account *account = &accounts.of[j];
            CHECK(strlen(account->name) < NAME_SIZE);
            if (account_is_usable(account))
                hotp_code(account->secret, account->secret_length, 1,
                          account->digits);
        }
    }
}

/* ---- lines of text ---- */

static enum otpauth_result read_line(const char *text,
                                     struct account *account)
{
    char line[1200];

    snprintf(line, sizeof(line), "%s", text);
    return otpauth_read(line, account);
}

static void test_lines(void)
{
    static const struct { const char *line; enum otpauth_result result; }
    bad[] = {
        { "", OTPAUTH_NOT_ONE }, { "hello", OTPAUTH_NOT_ONE },
        { "otpauth://", OTPAUTH_UNKNOWN_TYPE },
        { "otpauth://xotp/a?secret=AA", OTPAUTH_UNKNOWN_TYPE },
        { "otpauth://totp/a?secret=MFRGG&encoder=steam",
          OTPAUTH_UNKNOWN_TYPE },
        { "otpauth://totp/a?secret=MFRGG otpauth://totp/b?secret=MFRGG",
          OTPAUTH_TWO_ON_LINE },
        { "otpauth://totp/a?secret=MFRGG&issuer=OTPAuth://",
          OTPAUTH_TWO_ON_LINE },
        { "otpauth://totp/%20%20?secret=MFRGG", OTPAUTH_NO_NAME },
        { "otpauth://totp/a?secret=MF=RGG", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGG=%3dA", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=M", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGG&digits=6&digits=8",
          OTPAUTH_BAD_NUMBER },
        { "otpauth://totp/a?secret=MFR-", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGGA", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGGMFRGGA", OTPAUTH_BAD_SECRET },
        { "otpauth://totp", OTPAUTH_NO_NAME },
        { "otpauth://totp/?secret=MFRGG", OTPAUTH_NO_NAME },
        { "otpauth://totp/a", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=!!", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGG&secret=MFRGG", OTPAUTH_BAD_SECRET },
        { "otpauth://totp/a?secret=MFRGG&digits=0", OTPAUTH_BAD_NUMBER },
        { "otpauth://totp/a?secret=MFRGG&digits=10", OTPAUTH_BAD_NUMBER },
        { "otpauth://totp/a?secret=MFRGG&period=0", OTPAUTH_BAD_NUMBER },
        { "otpauth://totp/a?secret=MFRGG&period=x", OTPAUTH_BAD_NUMBER },
        { "otpauth://hotp/a?secret=MFRGG&counter=99999999999999999999",
          OTPAUTH_BAD_NUMBER },
        { "otpauth://totp/a?secret=MFRGG&algorithm=SHA256",
          OTPAUTH_OTHER_ALGORITHM },
    };
    struct account account;

    for (unsigned i = 0; i < ARRAYLEN(bad); i++)
        CHECK(read_line(bad[i].line, &account) == bad[i].result);

    CHECK(read_line(" otpauth://totp/The%20Shop:me@x.org?secret=mfrg%20g===&"
                    "issuer=The%20Shop&algorithm=SHA1&digits=8&period=60 ",
                    &account) == OTPAUTH_GOOD);
    CHECK(!strcmp(account.name, "The Shop:me@x.org"));
    CHECK(account.is_timed && account.digits == 8 &&
          account.counter_or_period == 60);
    CHECK(account.secret_length == 3 && !memcmp(account.secret, "abc", 3));

    CHECK(read_line("OTPAUTH://HOTP/me?issuer=Shop&counter=5000000000&"
                    "secret=MFRGG", &account) == OTPAUTH_GOOD);
    CHECK(!strcmp(account.name, "Shop:me") && !account.is_timed);
    CHECK(account.counter_or_period == 5000000000ull && account.digits == 6);

    /* from the source of a web page */
    CHECK(read_line("otpauth://totp/a?secret=MFRGG&amp;digits=8&#38;period=60"
                    "&amp;amp;issuer=Shop", &account) == OTPAUTH_GOOD);
    CHECK(!strcmp(account.name, "Shop:a") && account.digits == 8 &&
          account.counter_or_period == 60);

    /* 48 letters and a character of two bytes: cut before it */
    CHECK(read_line("otpauth://totp/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
                    "aaaaaaaa\xc3\xa9x?secret=MFRGG", &account) ==
          OTPAUTH_GOOD && strlen(account.name) == 48);
}

/* A name is never invisible, and stays as it is if it is good */
static void test_names(void)
{
    static const char *const names[][2] = {
        { "%C3", "?" }, { "%FF%FEa", "??a" }, { "a%20", "a " },
        { "%C3%A9%E2%82%AC", "\xc3\xa9\xe2\x82\xac" }, { "%E2%82", "??" },
        { "%F0%9F%94%91", "\xf0\x9f\x94\x91" }, { "%C0%A0", "??" },
    };
    struct account account;
    char line[100];

    for (unsigned i = 0; i < ARRAYLEN(names); i++) {
        sprintf(line, "otpauth://totp/%s?secret=MFRGG%%3D%%3D%%3D",
                names[i][0]);
        CHECK(otpauth_read(line, &account) == OTPAUTH_GOOD);
        CHECK(!strcmp(account.name, names[i][1]));
    }
}

/* The file that the manual describes gives both programs the same */
static void test_import_as_old(void)
{
    static const char text[] =
        "Some words first\r\n"
        "otpauth://totp/bob?secret=JBSWY3DPEHPK3PXP\r\n"
        "otpauth://hotp/Hub/amy?secret=GEZDGNBVGY3TQOJQ&counter=12\n"
        "otpauth://totp/eve?secret=jbsw y3dp-ehpk3pxp&digits=8&period=60\n"
        "otpauth://totp/bad?digits=6\n"
        "otpauth://totp/last?secret=MFRGG";
    static char ours[8000], theirs[8000];
    static struct import_report report;

    empty_card();
    write_card_file("/list.txt", text, sizeof(text) - 1);
    old_load();
    old_import("/list.txt");
    long size = file_bytes(theirs);
    CHECK(old_count() == 4);

    empty_card();
    load();
    import_file("/list.txt", &report, &work);
    CHECK(report.is_read && report.saving == ACCOUNTS_SAVED);
    CHECK(report.added == 4 && report.problem_count == 2);
    CHECK(report.problems[0].line == 1 && report.problems[1].line == 5 &&
          report.problems[1].problem == OTPAUTH_BAD_SECRET);
    CHECK(file_bytes(ours) == size && !memcmp(ours, theirs, size));

    /* again: all are here */
    import_file("/list.txt", &report, &work);
    CHECK(report.added == 0 && report.here_already == 4);
    CHECK(accounts.count == 4);
}

static void test_import_limits(void)
{
    static char text[9000];
    static struct import_report report;
    int length = 0;

    /* the same name with other secrets, and a line that is too long */
    for (int i = 0; i < 3; i++)
        length += sprintf(text + length,
                          "otpauth://totp/bob?secret=MFRG%c\n", 'A' + 8 * i);
    length += sprintf(text + length, "otpauth://totp/long?secret=%03000d\n",
                      0);
    length += sprintf(text + length, "otpauth://totp/z?secret=MFRGG\n");
    write_card_file("/list.txt", text, length);
    fill(0);
    import_file("/list.txt", &report, &work);
    CHECK(report.added == 4 && report.problem_count == 1);
    CHECK(report.problems[0].line == 4 &&
          report.problems[0].problem == IMPORT_LINE_TOO_LONG);
    CHECK(accounts_find("bob 2") == 1 && accounts_find("bob 3") == 2);

    /* no room for all */
    length = 0;
    for (int i = 0; i < 20; i++)
        length += sprintf(text + length,
                          "otpauth://totp/n%d?secret=MFRGG\n", i);
    write_card_file("/list.txt", text, length);
    fill(5);
    import_file("/list.txt", &report, &work);
    CHECK(report.added == 7 && report.problem_count == 13);
    CHECK(!import_is_complete(&report));

    /* the card is full, or the file can't be read */
    fill(5);
    keep_copy();
    bytes_until_full = 2000;
    import_file("/list.txt", &report, &work);
    bytes_until_full = -1;
    CHECK(report.saving == ACCOUNTS_NOT_SAVED && is_copy());
    CHECK(!import_is_complete(&report));
    actions_until_stop = 60;
    import_file("/list.txt", &report, &work);
    actions_until_stop = -1;
    CHECK(!report.is_read && is_copy() && !import_is_complete(&report));
    import_file("/none.txt", &report, &work);
    CHECK(!report.is_read && is_copy() && !import_is_complete(&report));
}

/* When the text file may go: never with something in it that isn't saved */
static void test_import_is_complete(void)
{
    static const char good[] = "\notpauth://totp/a?secret=MFRGG\n"
                               "otpauth://hotp/b?secret=MFRGG&counter=3\n";
    static const char bad[] = "otpauth://totp/c?secret=MFRGG\nmy notes\n";
    static struct import_report report;

    fill(0);
    write_card_file("/list.txt", good, sizeof(good) - 1);
    bytes_until_full = 100;
    import_file("/list.txt", &report, &work);
    bytes_until_full = -1;
    CHECK(report.added == 2 && !import_is_complete(&report));
    import_file("/list.txt", &report, &work);
    CHECK(report.added == 2 && import_is_complete(&report));
    import_file("/list.txt", &report, &work);
    CHECK(report.here_already == 2 && import_is_complete(&report));
    write_card_file("/list.txt", bad, sizeof(bad) - 1);
    import_file("/list.txt", &report, &work);
    CHECK(report.added == 1 && !import_is_complete(&report));
    write_card_file("/list.txt", "\n\n", 2);
    import_file("/list.txt", &report, &work);
    CHECK(report.is_read && !import_is_complete(&report));
}

static void import_text(const char *text, size_t size,
                        struct import_report *report)
{
    write_card_file("/list.txt", text, size);
    import_file("/list.txt", report, &work);
}
#define IMPORT(text) import_text(text, sizeof(text) - 1, &report)

/* CR, LF and both end a line; a zero is no text */
static void test_line_ends(void)
{
    static struct import_report report;

    fill(0);
    IMPORT("otpauth://totp/a?secret=MFRGG\rotpauth://totp/b?secret=MFRGA\r");
    CHECK(report.added == 2 && import_is_complete(&report));
    IMPORT("\xef\xbb\xbfotpauth://totp/c?secret=MFRGG\r\n\r\nrubbish\r\n"
           "otpauth://totp/d?secret=MFRGA\n\nmore");
    CHECK(report.added == 2 && report.problem_count == 2);
    CHECK(report.problems[0].line == 3 && report.problems[1].line == 6);
    IMPORT("otpauth://totp/e?secret=MFRGG\0otpauth://totp/f?secret=MFRGA\n");
    CHECK(report.added == 0 && report.problem_count == 1 &&
          report.problems[0].problem == IMPORT_NOT_TEXT);
    IMPORT("otpauth://totp/a?secret=MFRGG\n\0");
    CHECK(report.here_already == 1 && !import_is_complete(&report));
}

/* The same name and secret, but another code */
static void test_not_the_same(void)
{
    static struct import_report report;

    fill(0);
    IMPORT("otpauth://totp/a?secret=MFRGG\n");
    IMPORT("otpauth://totp/a?secret=MFRGG&digits=8&period=60\n");
    CHECK(report.added + report.here_already == 0 &&
          report.problem_count == 1 &&
          report.problems[0].problem == IMPORT_OTHER_DIGITS);
    IMPORT("otpauth://totp/a?secret=MFRGG&period=60\n"
           "otpauth://hotp/a?secret=MFRGG&counter=9\n"
           "otpauth://totp/a?secret=MFRGG\n");
    CHECK(report.here_already == 1 && report.problem_count == 2 &&
          report.problems[0].problem == IMPORT_OTHER_PERIOD &&
          report.problems[1].problem == IMPORT_OTHER_TYPE);
    CHECK(!import_is_complete(&report) && accounts.count == 1);

    /* a counter goes on; two of them for one account are a doubt */
    IMPORT("otpauth://hotp/h?secret=MFRGG&counter=3\n");
    CHECK(import_is_complete(&report));
    CHECK(accounts_use_counter(1, &used_code) == ACCOUNTS_SAVED);
    import_file("/list.txt", &report, &work);
    CHECK(report.here_already == 1 && import_is_complete(&report));
    IMPORT("otpauth://hotp/i?secret=MFRGG&counter=3\n"
           "otpauth://hotp/i?secret=MFRGG&counter=5\n");
    CHECK(report.added == 1 && report.problem_count == 1 &&
          !import_is_complete(&report));
    IMPORT("otpauth://hotp/h?secret=MFRGG&counter=900\n");
    CHECK(report.here_already == 0 && report.problem_count == 1 &&
          report.problems[0].problem == IMPORT_HIGHER_COUNTER &&
          !import_is_complete(&report));
    CHECK(accounts.of[1].counter_or_period == 4);
}

/* Whatever goes wrong at any moment: the text file may go only if a new start
 * finds everything */
static void test_nothing_is_lost(void)
{
    static const char text[] = "otpauth://totp/a?secret=MFRGG\n"
                               "otpauth://hotp/b?secret=MFRGA&counter=3\n";
    static struct import_report report;
    bool was_complete = false;

    for (long i = 1; !was_complete; i++) {
        fill(2);
        write_card_file("/list.txt", text, sizeof(text) - 1);
        actions_until_stop = i;
        import_file("/list.txt", &report, &work);
        actions_until_stop = -1;
        was_complete = import_is_complete(&report);
        load();
        CHECK(!was_complete || accounts.count == 4);
        CHECK(accounts.count == 2 || accounts.count == 4);
    }
    fill(2);
    writes_go_bad = true;
    import_file("/list.txt", &report, &work);
    writes_go_bad = false;
    CHECK(!import_is_complete(&report));
}

/* ---- the time ---- */

static void test_moments(void)
{
    time_t start = 1767225600 + 17;     /* 2026-01-01 00:00:17 UTC */
    struct account account = made_up(0, true);
    struct moment now;
    struct tm utc;

    fill(0);
    gmtime_r(&start, &test_time);
    now = moment_now();
    CHECK(now.is_set && now.utc == start);
    CHECK(moment_step(&now, &account) == (uint64_t)start / 30);
    CHECK(moment_milliseconds_left(&now, &account) == 13000);
    test_tick += 25;
    now = moment_now();
    utc = moment_utc_time_of_day(&now);
    CHECK(utc.tm_sec == 17 && utc.tm_hour == 0);
    now.utc = (int32_t)(3000000000u);   /* 2065, as a player has it */
    utc = moment_utc_time_of_day(&now);
    CHECK(utc.tm_hour == 5 && utc.tm_min == 20);
    now = moment_now();
    CHECK(moment_milliseconds_left(&now, &account) == 12750);
    test_tick += 2500;
    now = moment_now();
    CHECK(now.milliseconds == 999);

    CHECK(accounts_set_zone(20700) == ACCOUNTS_SAVED);
    CHECK(moment_now().utc == start - 20700);
    test_time.tm_year = 100;
    CHECK(!moment_now().is_set && moment_best_guess().tm_year >= 125);
}

static void test_zones(void)
{
    char text[ZONE_TEXT];

    for (int i = 0; i < ZONE_COUNT; i++) {
        CHECK(zone_index(zones[i].minutes * 60) == i);
        CHECK(i == 0 || zones[i].minutes > zones[i - 1].minutes);
    }
    format_zone(text, -12600);
    CHECK(!strcmp(text, "UTC-3:30"));
    format_zone(text, 20700);
    CHECK(!strcmp(text, "UTC+5:45"));
    format_zone(text, -1800);
    CHECK(!strcmp(text, "UTC-0:30") && zone_index(-1800) == -1);
}

/* What otp.c saved for each zone, and that each wrong one is known */
static void test_zones_of_old(void)
{
    char label[ZONE_TEXT];
    int wrong = 0;

    for (int i = 0; i < ZONE_COUNT; i++) {
        int right = zones[i].minutes * 60;
        format_zone(label, right);
        int saved = old_zone_of(label);
        if (saved != right) {
            wrong++;
            CHECK(zone_meant_by_old(saved) == i);
        }
    }
    CHECK(wrong == 3);
    for (int minutes = -14 * 60; minutes <= 14 * 60; minutes++)
        CHECK((zone_meant_by_old(minutes * 60) >= 0) ==
              (minutes == -510 || minutes == -150 || minutes == -90));
}

/* Starts the app: is the zone doubtful? */
static bool asks_about_zone(void)
{
    load();
    view_state_load();
    return view_state_zone_is_doubtful();
}

static void test_zone_is_asked_once(void)
{
    static const char no_state[4];
    long size;
    char before[8000], now[8000];

    empty_card();
    CHECK(!asks_about_zone());
    old_set_zone(old_zone_of("UTC-3:30 (NST)"));
    old_save();
    size = file_bytes(before);
    CHECK(asks_about_zone() && asks_about_zone());

    /* kept: never again, and the accounts' file is as it was */
    view_state_zone_is_right();
    CHECK(!asks_about_zone() && accounts.zone == -9000);
    CHECK(file_bytes(now) == size && !memcmp(now, before, size));

    /* the old one saves another wrong one later */
    old_set_zone(old_zone_of("UTC-9:30"));
    old_save();
    CHECK(asks_about_zone());

    /* chosen in the new one */
    CHECK(accounts_set_zone(-9000) == ACCOUNTS_SAVED);
    view_state_zone_is_right();
    CHECK(!asks_about_zone());

    /* the answer is lost, or can't be saved: asked again */
    write_card_file("/data/otp-view.dat", no_state, sizeof(no_state));
    CHECK(asks_about_zone());
    bytes_until_full = 5;
    view_state_zone_is_right();
    bytes_until_full = -1;
    CHECK(!view_state_zone_is_doubtful() && asks_about_zone());
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1) {
        write_codes();
        return 0;
    }
    setenv("TZ", "UTC", 1);
    set_card("card");
    test_vectors();
    test_against_old_sums();
    test_numbers();
    test_old_program();
    test_changes();
    for (unsigned i = 0; i < ARRAYLEN(changes); i++) {
        test_failing_card(i);
        test_bad_writes(i);
    }
    test_first_save();
    test_unreadable();
    test_folder_fault();
    test_changed_outside();
    test_damaged();
    test_stop_while_setting_aside();
    test_too_many();
    test_random_files();
    test_lines();
    test_import_as_old();
    test_import_limits();
    test_import_is_complete();
    test_names();
    test_line_ends();
    test_not_the_same();
    test_nothing_is_lost();
    test_moments();
    test_zones();
    test_zones_of_old();
    test_zone_is_asked_once();
    printf("%d failures\n", failures);
    return failures != 0;
}
