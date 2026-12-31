/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2012 Frederik M.J. Vestre
 * Based on speex.c codec interface:
 * Copyright (C) 2006 Frederik M.J. Vestre
 * Based on vorbis.c codec interface:
 * Copyright (C) 2002 Björn Stenberg
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

#include "codeclib.h"
#include "inttypes.h"
#include "libopus/opus.h"
#include "libopus/opus_header.h"


#include "libopus/ogg/ogg.h"
#ifdef OGG_SKIP_LARGE_COMMENTS
#include "lib/ogg_skip.h"
#endif
#ifdef SIMULATOR
#include <tlsf.h>
#endif

CODEC_HEADER

#define SEEK_REWIND 3840    /* 80 ms @ 48 kHz */

/* the opus pseudo stack pointer */
extern char *global_stack;

/* Room for 120 ms of stereo audio at 48 kHz */
#define MAX_FRAME_SIZE  (2*120*48)
#ifdef OPUS_LOWMEM
/* 60 ms, the longest frame opusenc writes (120 ms packets fail to decode) */
#define OUTPUT_SAMPLES  (2*60*48)
#else
#define OUTPUT_SAMPLES  MAX_FRAME_SIZE
#endif
#define CHUNKSIZE       (16*1024)
#define SEEK_CHUNKSIZE 7*CHUNKSIZE

/* The Ogg buffers are allocated once, so that they never grow and the heap
   use doesn't depend on the file (see alloc_ogg_buffers()):
   - the sync buffer holds what has arrived of an unfinished page, and one
     more read; with OPUS_LOWMEM a read ends where the buffer does;
   - the stream buffer holds what has arrived of an unfinished packet, and
     one more page;
   - the lacing arrays hold the lacing values of both: one for each 255
     bytes of the packet, and up to 255 for the page.
   Where the heap has room, they take any legal stream: an Ogg page is at
   most 27 + 255 + 255*255 bytes, and RFC 7845 expects a demuxer to take
   Opus packets of up to 61,440 bytes and lets it drop larger ones.  Where
   it hasn't (the Sansa Clip leaves Opus about 118 KB), the largest packet
   is lowered, to SMALL_PACKET at least, and then the largest page.  On
   the Clip that leaves pages of up to about 40 KB, which takes the
   one-second pages ffmpeg writes at up to 320 kbps.  Larger pages are
   skipped (get_more_data()), and larger packets dropped (make_room()). */
#define OGG_MAX_PAGE    (27 + 255 + 255*255)
#define OPUS_MAX_PACKET 61440
#ifdef OPUS_LOWMEM
#ifdef OPUS_SMALL_PACKET
#define SMALL_PACKET    OPUS_SMALL_PACKET
#else
#define SMALL_PACKET    3840    /* 60 ms at 510 kbps: 3 * 1275 + 2 */
#endif
#define PAGE_STEP       256
#else
#define SMALL_PACKET    4096
#define PAGE_STEP       1024
#endif
#define MIN_PAGE        8192
#define SMALL_CHUNK     (4*1024)

static long read_size;          /* bytes read at a time, at most */
#ifdef HAVE_LOAD_MESSAGES
static bool page_skipped;       /* one larger than the sync buffer takes */
static long skipped_bytes;      /* with nothing decoded yet */
#define GIVE_UP_BYTES   (256*1024)
#endif

#ifdef OPUS_LOWMEM
#define SYNC_SIZE(page)     (page)
/* bytes to read next, none if an unfinished page fills the sync buffer */
static long next_read(const ogg_sync_state *oy)
{
    return MIN(read_size, oy->storage - (oy->fill - oy->returned));
}
#define NO_ROOM(oy)         (next_read(oy) <= 0)
#else
#define SYNC_SIZE(page)     ((page) - 1 + read_size)
#define next_read(oy)       read_size
#define NO_ROOM(oy)         ((oy)->fill - (oy)->returned + read_size > (oy)->storage)
#endif

static int get_more_data(ogg_sync_state *oy)
{
    int bytes;
    char *buffer;

    /* If what is left of the page leaves no room for another read, the
       page is larger than the sync buffer takes: skip it */
    if (NO_ROOM(oy)) {
        LOGF("Page too large, skipped");
#ifdef HAVE_LOAD_MESSAGES
        page_skipped = true;
        skipped_bytes += oy->fill - oy->returned;
#endif
        ogg_sync_reset(oy);
    }

    buffer = (char *)ogg_sync_buffer(oy, next_read(oy));
    if (buffer == NULL)
        return -1;
    bytes = ci->read_filebuf(buffer, next_read(oy));
    ogg_sync_wrote(oy,bytes);

    return bytes;
}

/* Make room for og in the stream buffers.  If it doesn't fit, the packet
   it continues is larger than an Opus packet can be: drop it. */
static void make_room(ogg_stream_state *os, ogg_page *og)
{
    long body = os->body_fill - os->body_returned + og->body_len;
    long lacing = os->lacing_fill - os->lacing_returned + og->header[26] + 1;

    if (body >= os->body_storage || lacing >= os->lacing_storage) {
        /* ogg_stream_reset() counts packets from 0 again, but packet 0
           is taken to be the header */
        ogg_int64_t packetno = os->packetno;
        LOGF("Packet too large, dropped");
        ogg_stream_reset(os);
        os->packetno = packetno;
    }
}

/* Allocate the Ogg buffers for pages of up to page bytes and packets of up
   to packet bytes.  Returns false, with nothing allocated, if they don't
   fit. */
static bool alloc_ogg_buffers(ogg_sync_state *oy, ogg_stream_state *os,
                              long page, long packet)
{
    long lacing = packet/255 + 255 + 2;

    oy->storage = SYNC_SIZE(page);
    oy->data = _ogg_malloc(oy->storage);
    os->body_storage = packet + page;
    os->body_data = _ogg_malloc(os->body_storage);
    os->lacing_storage = lacing;
    os->lacing_vals = _ogg_malloc(lacing*sizeof(*os->lacing_vals));
    os->granule_vals = _ogg_malloc(lacing*sizeof(*os->granule_vals));

    if (oy->data && os->body_data && os->lacing_vals && os->granule_vals)
        return true;

    _ogg_free(oy->data);
    _ogg_free(os->body_data);
    _ogg_free(os->lacing_vals);
    _ogg_free(os->granule_vals);
    return false;
}

/* seek to ogg page after given file position */
#ifdef OGG_SKIP_LARGE_COMMENTS
/* seek to the next len bytes that are the pattern's: in blocks, and other
   threads run between them (a byte at a time took 15 s for 100 KB) */
static int seek_pattern(const char *pattern, int len)
{
    char buf[256];
    off_t pos = ci->curpos;
    int have = 0, n, i;

    while ((n = ci->read_filebuf(&buf[have], sizeof(buf) - have)) > 0) {
        have += n;
        for (i = 0; i <= have - len; i++) {
            /* a call for each byte took 0.4 s of a seek */
            if (buf[i] == pattern[0] && memcmp(&buf[i], pattern, len) == 0)
                return ci->seek_buffer(pos + i);
        }
        /* the last bytes can be the pattern's first */
        have -= i;
        memmove(buf, &buf[i], have);
        pos += i;
        ci->yield();
    }
    return 0;
}

static int seek_ogg_page(uint64_t filepos)
{
    ci->seek_buffer(filepos);
    return seek_pattern("OggS\0", 6); /* Note: there are two nulls here */
}

/* seek to comment header */
static int seek_opus_tags(void)
{
    ci->seek_buffer(0);
    return seek_pattern("OpusTags", 8);
}

/* Where the comments start, on the page after the header's, and the audio
   after them; 0 while they aren't known.  A seek never goes before the audio:
   from the file's start the search backwards found no page and gave up, and
   from amid a cover the decoder would read the rest of it first. */
static off_t comments_start, audio_start;

static bool find_audio_start(void)
{
    unsigned char h[27 + 255];
    long len = 27;
    bool ends = false;

    if (audio_start != 0)
        return true;
    /* most often they end on their first page */
    if (!ci->seek_buffer(comments_start) ||
        ci->read_filebuf(h, 27) != 27 || memcmp(h, "OggS", 4) != 0 ||
        ci->read_filebuf(&h[27], h[26]) != h[26])
        return false;
    for (int i = 27; i < 27 + h[26]; i++) {
        len += 1 + h[i];
        ends = ends || h[i] < 255;
    }
    if (ends)
        audio_start = comments_start + len;
    else if (ogg_skip_packet(comments_start, NULL))
        audio_start = ci->curpos;
    return audio_start != 0;
}
#else
static int seek_ogg_page(uint64_t filepos)
{
    const char synccode[] = "OggS\0"; /* Note: there are two nulls here */
    char buf[sizeof(synccode)];
    ci->seek_buffer(filepos);
    while (ci->read_filebuf(buf, 1) == 1) {
        if (buf[0] == synccode[0]) {
            if (ci->read_filebuf(&buf[1], sizeof(buf) - 1) != sizeof(buf) - 1)
                break;
            if (memcmp(buf, synccode, sizeof(buf)) == 0) {
                ci->seek_buffer(ci->curpos - sizeof(buf));
                LOGF("next page %jd", (intmax_t) ci->curpos);
                return 1;
            } else
                ci->seek_buffer(ci->curpos - (sizeof(buf) - 1));
        }
    }
    return 0;
}

/* seek to comment header */
static int seek_opus_tags(void)
{
    const char synccode[] = "OpusTags";
    char buf[sizeof(synccode) - 1]; /* Exclude null */
    ci->seek_buffer(0);
    while (ci->read_filebuf(buf, 1) == 1) {
        if (buf[0] == synccode[0]) {
            if (ci->read_filebuf(&buf[1], sizeof(buf) - 1) != sizeof(buf) - 1)
                break;
            if (memcmp(buf, synccode, sizeof(buf)) == 0) {
                ci->seek_buffer(ci->curpos - sizeof(buf));
                LOGF("OpusTags %jd", (intmax_t) ci->curpos);
                return 1;
            } else
                ci->seek_buffer(ci->curpos - (sizeof(buf) - 1));
        }
    }
    /* comment header not found probably invalid file */
    return 0;
}
#endif

#ifdef OGG_SKIP_LARGE_COMMENTS
#define NEAR_BYTES 32768
#define WALK_BYTES 524288
/* Go to a page not far before granule pos, or to the first one.  Reading every
   page up to it took 20 s in a song of an hour.  curpos is the time here: a
   place shortly after it is reached faster by reading on. */
static void seek_near(int64_t pos, int64_t curpos)
{
    off_t low = audio_start, high = ci->filesize;
    int64_t low_time = 0, high_time = 48LL * ci->id3->length;

    if (ci->curpos > low && curpos > 0) {
        if (curpos > pos) {
            high = ci->curpos;
            high_time = curpos;
        } else {
            low = ci->curpos;
            low_time = curpos;
            if (pos < high_time && (int64_t)(high - low) * (pos - curpos) /
                                   (high_time - curpos) < WALK_BYTES)
                return;
        }
    }

    for (int i = 0; i < 32 && high - low > NEAR_BYTES; i++) {
        unsigned char h[14];
        int64_t granule = 0;
        off_t at = low + (high - low) / 2;

        /* where it should be, a little before that; by halves if that
           doesn't get there */
        if (i < 16 && low_time < pos && pos < high_time)
            at = low + (int64_t)(high - low) * (pos - low_time) /
                       (high_time - low_time) - NEAR_BYTES / 2;
        if (at <= low)
            break;

        if (seek_ogg_page(at) && ci->curpos < high) {
            off_t page = ci->curpos;

            if (ci->read_filebuf(h, sizeof(h)) == sizeof(h)) {
                for (int b = 13; b >= 6; b--)
                    granule = (int64_t)((uint64_t)granule << 8 | h[b]);
                if (granule >= 0 && granule < pos) {
                    low = page;
                    low_time = granule;
                    continue;
                }
                if (granule >= 0)
                    high_time = granule;
            }
        }
        high = at;
    }
    ci->seek_buffer(low);
}
#endif

/* The read/seek functions track absolute position within the stream */
static int64_t get_next_page(ogg_sync_state *oy, ogg_page *og,
                                 int64_t boundary)
{
    int64_t localoffset = ci->curpos;
    long more;
    long ret;

    if (boundary > 0)
        boundary += ci->curpos;

    while (1) {
        more = ogg_sync_pageseek(oy,og);

        if (more < 0) {
            /* skipped n bytes */
            localoffset-=more;
        } else {
            if (more == 0) {
                /* send more data */
                if(!boundary)return(-1);
                {
                    ret = get_more_data(oy);
                    if (ret == 0)
                        return(-2);

                    if (ret < 0)
                        return(-3);
                }
            } else {
                /* got a page.  Return the offset at the page beginning,
                   advance the internal offset past the page end */

                int64_t ret=localoffset;

                return(ret);
            }
        }
    }
}

static int64_t seek_backwards(ogg_sync_state *oy, ogg_page *og,
                                  int64_t wantedpos)
{
    int64_t crofs;
    int64_t *curoffset=&crofs;
    *curoffset=ci->curpos;
    int64_t begin=*curoffset;
    int64_t end=begin;
    int64_t ret;
    int64_t offset=-1;
    int64_t avgpagelen=-1;
    int64_t lastgranule=-1;

    short time = -1;
#ifdef OGG_SKIP_LARGE_COMMENTS
    const int64_t first = audio_start;
#else
    const int64_t first = 0;
#endif

    while (offset == -1) {

        begin -= SEEK_CHUNKSIZE;

        if (begin < first) {
            if (time < 0) {
                begin = first;
                time++;
            } else {
                LOGF("Can't seek that early:%lld\n",(long long int)begin);
                return -3;  /* too early */
            }
        }

        *curoffset = begin;

        ci->seek_buffer(*curoffset);

        ogg_sync_reset(oy);

        lastgranule = -1;

        while (*curoffset < end) {
            ret = get_next_page(oy,og,end-*curoffset);

            if (ret > 0) {
                if (lastgranule != -1) {
                    if (avgpagelen < 0)
                        avgpagelen = (ogg_page_granulepos(og)-lastgranule);
                    else
                       avgpagelen=((ogg_page_granulepos(og)-lastgranule)
                                   + avgpagelen) / 2;
                }

                lastgranule=ogg_page_granulepos(og);

                if ((lastgranule - (avgpagelen/4)) < wantedpos &&
                    (lastgranule + avgpagelen + (avgpagelen/4)) > wantedpos) {

                    /*wanted offset found Yeay!*/

                    /*LOGF("GnPagefound:%d,%d,%d,%d\n",ret,
                           lastgranule,wantedpos,avgpagelen);*/

                    return ret;

                } else if (lastgranule > wantedpos) {  /*too late, seek more*/
                    if (offset != -1) {
                        LOGF("Toolate, returnanyway:%lld,%lld,%lld,%lld\n",
                             (long long int)ret, (long long int)lastgranule,
                              (long long int)wantedpos, (long long int)avgpagelen);
                        return ret;
                    }
                    break;
                } else{ /*if (ogg_page_granulepos(&og)<wantedpos)*/
                    /*too early*/
                    offset = ret;
                    continue;
                }
            } else if (ret == -3)
                return(-3);
            else if (ret<=0)
                break;
            else if (*curoffset < end) {
                /*this should not be possible*/

                //LOGF("Seek:get_earlier_page:Offset:not_cached by granule:"\"%d,%d,%d,%d,%d\n",*curoffset,end,begin,wantedpos,curpos);

                offset=ret;
            }
        }
    }
    return -1;
}

static int opus_seek_page_granule(int64_t pos, int64_t curpos,
                                   ogg_sync_state *oy, ogg_stream_state *os)
{
    /* TODO: Someone may want to try to implement seek to packet,
             instead of just to page (should be more accurate, not be any
             faster) */

    int64_t crofs;
    int64_t *curbyteoffset = &crofs;
    *curbyteoffset = ci->curpos;
    int64_t curoffset;
    curoffset = *curbyteoffset;
    int64_t offset = 0;
    ogg_page og = {0,0,0,0};
    int64_t avgpagelen = -1;
    int64_t lastgranule = -1;
#if 0
    if(abs(pos-curpos)>10000 && headerssize>0 && curoffset-headerssize>10000) {
        /* if seeking for more that 10sec,
           headersize is known & more than 10kb is played,
           try to guess a place to seek from the number of
           bytes playe for this position, this works best when
           the bitrate is relativly constant.
         */

        curoffset = (((*curbyteoffset-headerssize) * pos)/curpos)*98/100;
        if (curoffset < 0)
            curoffset=0;

        //int64_t toffset=curoffset;

        ci->seek_buffer(curoffset);

        ogg_sync_reset(oy);

        offset = get_next_page(oy,&og,-1);

        if (offset < 0) { /* could not find new page,use old offset */
            LOGF("Seek/guess/fault:%lld->-<-%d,%lld:%lld,%d,%ld,%d\n",
                 curpos,0,pos,offset,0,
                 ci->curpos,/*stream_length*/0);

            curoffset = *curbyteoffset;

            ci->seek_buffer(curoffset);

            ogg_sync_reset(oy);
        } else {
            if (ogg_page_granulepos(&og) == 0 && pos > 5000) {
                LOGF("SEEK/guess/fault:%lld->-<-%lld,%lld:%lld,%d,%ld,%d\n",
                     curpos,ogg_page_granulepos(&og),pos,
                     offset,0,ci->curpos,/*stream_length*/0);

                curoffset = *curbyteoffset;

                ci->seek_buffer(curoffset);

                ogg_sync_reset(oy);
            } else {
                curoffset = offset;
                curpos = ogg_page_granulepos(&og);
            }
        }
    }
#endif
#ifdef OGG_SKIP_LARGE_COMMENTS
    if (find_audio_start()) {
        /* the stream isn't reset: its packet 0 is the header */
        if (pos == 0)
            ci->seek_buffer(audio_start);
        else {
            /* curpos is the time of the page read last.  A seek can come while
               the pages after it wait in the buffer, and the reset drops them:
               a short jump forward has to look through them too */
            ci->seek_buffer(ci->curpos - (oy->fill - oy->returned));
            seek_near(pos, curpos);
        }
        *curbyteoffset = ci->curpos;
        ogg_sync_reset(oy);
        if (pos == 0)
            return 0;
        curpos = 0;                     /* forwards from there */
    } else if (ci->curpos != *curbyteoffset)
        ci->seek_buffer(*curbyteoffset);
#endif
    /* which way do we want to seek? */
    if (pos == 0) {  /* start */
        *curbyteoffset = 0;
        ci->seek_buffer(*curbyteoffset);
        ogg_sync_reset(oy);
        ogg_stream_reset(os);
        return 0;
    } else if (curpos > pos) {  /* backwards */
        offset = seek_backwards(oy,&og,pos);

        if (offset > 0) {
            *curbyteoffset = curoffset;
            return 1;
        }
    } else {  /* forwards */

        while ( (offset = get_next_page(oy,&og,-1)) > 0) {
            if (lastgranule != -1) {
               if (avgpagelen < 0)
                   avgpagelen = (ogg_page_granulepos(&og) - lastgranule);
               else
                   avgpagelen = ((ogg_page_granulepos(&og) - lastgranule)
                                 + avgpagelen) / 2;
            }

            lastgranule = ogg_page_granulepos(&og);

            if ( ((lastgranule - (avgpagelen/4)) < pos && ( lastgranule +
                  avgpagelen + (avgpagelen / 4)) > pos) ||
                 lastgranule > pos) {

                /*wanted offset found Yeay!*/

                *curbyteoffset = offset;

                return offset;
            }
        }
    }

    ci->seek_buffer(*curbyteoffset);

    ogg_sync_reset(oy);

    LOGF("Seek failed:%lld\n",  (long long int)offset);

    return -1;
}


/* this is the codec entry point */
enum codec_status codec_main(enum codec_entry_call_reason reason)
{
    (void)reason; /* CODEC_LOAD, CODEC_UNLOAD */
    return CODEC_OK;
}

/* this is called for each file to process */
enum codec_status codec_run(void)
{
    int error = CODEC_ERROR;
    long action;
    intptr_t param;
    ogg_sync_state *oy;
    ogg_stream_state *os;
    ogg_page og;
    ogg_packet op;
    int64_t page_granule = 0;
    int stream_init = -1;
    int sample_rate = 48000;
    OpusDecoder *st = NULL;
    OpusHeader *header;
    int ret;
    unsigned long strtoffset;
    int skip = 0;
    int64_t seek_target;
    uint64_t granule_pos;
#ifdef OGG_SKIP_LARGE_COMMENTS
    bool ended;
#endif
#ifdef HAVE_LOAD_MESSAGES
    bool decoded = false;
    page_skipped = false;
    skipped_bytes = 0;
#endif

    ogg_malloc_init();
#ifdef OGG_SKIP_LARGE_COMMENTS
    comments_start = audio_start = 0;
#endif

    action = CODEC_ACTION_NULL;
    param = ci->id3->elapsed;
    strtoffset = ci->id3->offset;

#if defined(CPU_COLDFIRE)
    /* EMAC rounding is disabled because of MULT16_32_Q15, which will be
       inaccurate with rounding in its current incarnation */
    coldfire_set_macsr(EMAC_FRACTIONAL | EMAC_SATURATE);
#endif

    /* Allocate some stuff off the heap */
    header = _ogg_malloc(sizeof(*header));
    os = _ogg_malloc(sizeof(*os));
    oy = _ogg_malloc(sizeof(*oy));

    /* allocate output buffer */
    uint16_t *output = (uint16_t*) _ogg_malloc(OUTPUT_SAMPLES*sizeof(uint16_t));
    if (!header || !os || !oy || !output) {
        LOGF("Not enough memory");
        goto done;
    }

    /* The Ogg buffers, as large as the rest of the heap allows (see
       OGG_MAX_PAGE) */
    ogg_sync_init(oy);
    memset(os, 0, sizeof(*os));
    long page = OGG_MAX_PAGE, packet = OPUS_MAX_PACKET;
    read_size = CHUNKSIZE;
    while (!alloc_ogg_buffers(oy, os, page, packet)) {
        read_size = SMALL_CHUNK;
        if (packet > SMALL_PACKET)
            packet = MAX(packet - 4096, SMALL_PACKET);
        else if (page > MIN_PAGE)
            page -= PAGE_STEP;
        else {
            LOGF("Not enough memory");
            goto done;
        }
    }
    LOGF("Ogg pages up to %ld, packets up to %ld", page, packet);

    ci->seek_buffer(0);
    ci->set_elapsed(0);

    goto next_page; /* need to decode header before we do anything else */

    while (1) {
        action = ci->get_command(&param);

    process_action:
        if (action == CODEC_ACTION_SEEK_TIME) {
            if (st != NULL) {
                /* calculate granule to seek to (including seek rewind) */
                seek_target = (48LL * param) + header->preskip;
                skip = MIN(seek_target, SEEK_REWIND);
                seek_target -= skip;

                LOGF("Opus seek page:%lld,%lld,%ld\n", (long long int)seek_target,
                     (long long int)page_granule, (long)param);
                opus_seek_page_granule(seek_target, page_granule, oy, os);
                /* reset the state to help ensure that subsequent packets won't
                   use state set by unrelated packets processed before seek */
                opus_decoder_ctl(st, OPUS_RESET_STATE);
            }

            ci->set_elapsed(param);
            ci->seek_complete();
            param = 0;
        } else  if (action == CODEC_ACTION_HALT)
            break;

    next_page:
        /*Get the ogg buffer for writing*/
#ifdef OGG_SKIP_LARGE_COMMENTS
        /* a seek can have read to the file's end, with the last pages still in
           the buffer */
        ended = get_more_data(oy) < 1;
#else
        if (get_more_data(oy) < 1) {
            goto done;
        }
#endif
#ifdef HAVE_LOAD_MESSAGES
        /* every page is too large: don't read the whole song first */
        if (!decoded && skipped_bytes > GIVE_UP_BYTES)
            goto done;
#endif

        /* Loop for all complete pages we got (most likely only one) */
        while (ogg_sync_pageout(oy, &og) == 1) {
#ifdef OGG_SKIP_LARGE_COMMENTS
            ended = false;
#endif
            if (stream_init != 0) {
                stream_init = ogg_stream_reset_serialno(os,
                                                ogg_page_serialno(&og));
                if (stream_init != 0) {
                    LOGF("Stream init failed");
                    goto done;
                }
            }

            /* Add page to the bitstream */
            make_room(os, &og);
            ogg_stream_pagein(os, &og);

            page_granule = ogg_page_granulepos(&og);
            granule_pos = page_granule;

            /* Take every packet the page finished, so that the stream
               buffer holds no more than an unfinished one (see
               OGG_MAX_PAGE) */
            while (1) {
                ret = ogg_stream_packetout(os, &op);
                if (ret < 0)
                    continue;   /* a gap in the stream, as after a seek */
                if (ret == 0 || op.e_o_s)
                    break;
                if (op.packetno == 0){
                    /* identification header */

                    if (opus_header_parse(op.packet, op.bytes, header) == 0) {
                        LOGF("Could not parse header");
                        goto done;
                    }
                    skip = header->preskip;

                    st = opus_decoder_create(sample_rate, header->channels, &ret);
                    if (ret != OPUS_OK) {
                        LOGF("opus_decoder_create failed %d", ret);
                        goto done;
                    }
                    LOGF("Decoder inited");

                    codec_set_replaygain(ci->id3);

                    opus_decoder_ctl(st, OPUS_SET_GAIN(header->gain));

                    ci->configure(DSP_SET_FREQUENCY, sample_rate);
                    ci->configure(DSP_SET_SAMPLE_DEPTH, 16);
                    ci->configure(DSP_SET_STEREO_MODE, (header->channels == 2) ?
                        STEREO_INTERLEAVED : STEREO_MONO);

#ifdef OGG_SKIP_LARGE_COMMENTS
                    /* its page is the file's first */
                    comments_start = og.header_len + og.body_len;
                    bool skipped = !strtoffset && find_audio_start();
                    if (skipped) {
                        ci->seek_buffer(audio_start);
                        ogg_sync_reset(oy);
                    }
#else
                    const bool skipped = false;
#endif
                    if (strtoffset)
                        seek_ogg_page(strtoffset);
                    else if (param) {
                        action = CODEC_ACTION_SEEK_TIME;
                        goto process_action;
                    } else if (!skipped) {
                    /* seek buffer directly to the first audio packet to avoid
                       allocating space for huge comment packets
                       (embedded Album Art) */
                        if (seek_opus_tags())
                            seek_ogg_page(ci->curpos);
                        else {
                            LOGF("Could not find comment header");
                            goto done;
                        }
                    }
                    LOGF("sync reset");
                    ogg_sync_reset(oy); /* next page */
                    break;
                } else {
#ifdef OPUS_SEEK_IN_PAGE
                    /* a seek doesn't wait for the page's other packets: a page
                       of 1 s takes longer to decode than the PCM buffer lasts */
                    action = ci->get_command(&param);
                    if (action != CODEC_ACTION_NULL) {
                        /* they are not the new place's: taken, not decoded */
                        while (ogg_stream_packetout(os, &op) != 0);
                        goto process_action;
                    }
#endif
                    /* report progress */
                    ci->set_offset((size_t) ci->curpos);
                    ci->set_elapsed((granule_pos - header->preskip) / 48);

                    /* Decode audio packets */
                    ret = opus_decode(st, op.packet, op.bytes, output,
                                      OUTPUT_SAMPLES / header->channels, 0);

#ifdef HAVE_LOAD_MESSAGES
                    decoded = decoded || ret > 0;
#endif
                    if (ret > skip) {
                        /* part of or entire output buffer is played */
                        ret -= skip;
                        ci->pcmbuf_insert(&output[skip * header->channels], NULL, ret);
                        skip = 0;
                    } else {
                        if (ret < 0) {
                            LOGF("opus_decode failed %d", ret);
                            goto done;
                        } else if (ret == 0)
                            break;
                        else {
                            /* entire output buffer is skipped */
                            skip -= ret;
                            ret = 0;
                        }
                    }
                }
            }
        }
#ifdef OGG_SKIP_LARGE_COMMENTS
        if (ended)
            goto done;
#endif
    }
    LOGF("Returned OK");
    error = CODEC_OK;
done:
    ogg_malloc_destroy();
#ifdef HAVE_LOAD_MESSAGES
    if (page_skipped && !decoded)
        error = CODEC_PAGE_TOO_LARGE;
#endif
    return error;
}
