/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Writes a song of each kind for libFuzzer to start from: "seeds notes" or
 * "seeds modules", into this folder. */
#include "songs.h"

static struct song_file file;

static void write_song(const char *name)
{
    FILE *output = fopen(name, "wb");

    if (!output || fwrite(file.bytes, file.size, 1, output) != 1)
        exit(1);
    fclose(output);
}

static void write_midi(void)
{
    midi_begin(&file, 1, 96);
    midi_track(&file);
    midi_tempo(&file, 0, 400000);
    midi_text(&file, 0, 3, "Title");
    midi_event(&file, 0, 0xc0, 40, -1);
    midi_event(&file, 0, 0xb0, 64, 127);
    midi_event(&file, 0, 0x90, 60, 100);
    midi_event(&file, 48, 0xe0, 0, 100);
    midi_event(&file, 48, 0x80, 60, 0);
    midi_event(&file, 0, 0x99, 38, 100);
    midi_text(&file, 9, 5, "/la ");
    midi_end_track(&file);
    write_song("song.mid");
}

static void write_mod(void)
{
    static const uint8_t order[] = { 0 };

    mod_begin(&file, "Title", order, 1);
    mod_cell(&file, 0, 0, 0, 428, 0xf03);
    mod_cell(&file, 0, 1, 1, 214, 0xe62);
    mod_cell(&file, 0, 2, 2, 856, 0xb00);
    mod_cell(&file, 0, 3, 3, 0, 0x9ff);
    write_song("song.mod");
}

int main(int count, char **arguments)
{
    if (count > 1 && !strcmp(arguments[1], "notes"))
        write_midi();
    else {
        write_mod();
        s3m_song(&file);
        write_song("song.s3m");
        xm_song(&file);
        write_song("song.xm");
        pack_song(&file, "XM");
        write_song("song.umx");
        it_song(&file);
        write_song("song.it");
    }
    return 0;
}
