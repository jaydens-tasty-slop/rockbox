/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef BT_OBEX_H
#define BT_OBEX_H
/* OBEX, as the object push server (obex.c) and client (push.c) use it */

/* Request opcodes; the final bit ends a request that takes several */
#define OP_CONNECT      0x80
#define OP_DISCONNECT   0x81
#define OP_PUT          0x02
#define OP_ABORT        0xff
#define OP_FINAL        0x80

/* Response codes */
#define RSP_CONTINUE    0x90
#define RSP_SUCCESS     0xa0
#define RSP_BAD_REQUEST 0xc0
#define RSP_FORBIDDEN   0xc3
#define RSP_INTERNAL    0xd0
#define RSP_NOT_IMPLEMENTED 0xd1
#define RSP_UNAVAILABLE 0xd3
#define RSP_FULL        0xe0    /* Database Full */

/* Headers: the identifier's top two bits say how its value is stored */
#define HI_KIND_MASK    0xc0
#define HI_TEXT         0x00    /* length (2), UTF-16BE ending in NUL */
#define HI_BYTES        0x40    /* length (2), bytes */
#define HI_BYTE         0x80
#define HI_WORD         0xc0    /* 4 bytes */
#define HI_NAME         0x01
#define HI_TARGET       0x46
#define HI_BODY         0x48
#define HI_END_OF_BODY  0x49
#define HI_LENGTH       0xc3
#define HI_CONNECTION   0xcb    /* Connection Id */
#define HI_LEN_HDR      3       /* identifier and length */

#define PKT_HDR         3       /* opcode or response code, length */
#define CONNECT_FIELDS  4       /* version, flags, maximum packet length */
#define CONNECT_RSP     (PKT_HDR + CONNECT_FIELDS)
#define OBEX_VERSION    0x10
#define MAX_PACKET      0xffff  /* the largest packet: any */

#endif /* BT_OBEX_H */
