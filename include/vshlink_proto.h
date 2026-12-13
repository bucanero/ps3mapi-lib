/*
 * vshlink wire format: shared by a program (ps3mapi_vshlink.h) and its VSH
 * plugin (vshlink_plugin.h).  See docs/VSHLINK.md.
 *
 * An lv2 event carries three 64-bit words:
 *   data_1   op (bits 56-63), sequence (bits 32-55), arg / result (bits 0-31)
 *   data_2   argument, 8 data bytes, or the reply's value
 *   data_3   argument, 8 more data bytes, or the reply's second value
 *
 * MIT License, Copyright (c) 2026 Damián Parrino
 */
#ifndef __VSHLINK_PROTO_H__
#define __VSHLINK_PROTO_H__

#include <stdint.h>

#define VSHLINK_PROTOCOL        1

/* A queue key from 7 ASCII characters and a number 0-255:
   VSHLINK_KEY('P','K','G','I','B','G','D', 1).  Keys must be nonzero and
   unique to the program/plugin pair; the command and reply keys must differ. */
#define VSHLINK_KEY(a, b, c, d, e, f, g, n) \
	(((uint64_t)(a) << 56) | ((uint64_t)(b) << 48) | ((uint64_t)(c) << 40) | ((uint64_t)(d) << 32) | \
	 ((uint64_t)(e) << 24) | ((uint64_t)(f) << 16) | ((uint64_t)(g) << 8) | (uint64_t)(n))

/* vshlink's own ops (0x00-0x0F); a plugin's start at VSHLINK_OP_USER. */
enum vshlink_op {
	VSHLINK_OP_HELLO  = 0x01,   /* arg: protocol; data_2: reply key.  Reply: value = plugin version */
	VSHLINK_OP_DATA   = 0x02,   /* arg: offset; data_2..3: 16 bytes.  No reply */
	VSHLINK_OP_BYE    = 0x03,   /* no reply */
	VSHLINK_OP_NOTIFY = 0x04,   /* arg: text length (text sent as DATA).  Reply: result */
	VSHLINK_OP_USER   = 0x10,
};

#define VSHLINK_DATA1(op, seq, arg) \
	(((uint64_t)(op) << 56) | (((uint64_t)(seq) & 0xffffff) << 32) | ((uint64_t)(arg) & 0xffffffffULL))
#define VSHLINK_OP(d1)          ((uint8_t)((d1) >> 56))
#define VSHLINK_SEQ(d1)         ((uint32_t)(((d1) >> 32) & 0xffffff))
#define VSHLINK_ARG(d1)         ((uint32_t)((d1) & 0xffffffff))

/* Errors, as a reply's result or a function's return value. */
#define VSHLINK_E_NO_PS3MAPI    ((int32_t)0x80F10001)   /* no Cobra/Mamba/HEN PS3MAPI */
#define VSHLINK_E_NO_SLOT       ((int32_t)0x80F10002)   /* no free VSH plugin slot */
#define VSHLINK_E_LOAD          ((int32_t)0x80F10003)   /* the plugin did not load */
#define VSHLINK_E_CONNECT       ((int32_t)0x80F10004)   /* no plugin queue with that key */
#define VSHLINK_E_TIMEOUT       ((int32_t)0x80F10005)   /* no reply in time */
#define VSHLINK_E_VERSION       ((int32_t)0x80F10006)   /* protocol versions differ */
#define VSHLINK_E_TOO_LONG      ((int32_t)0x80F10007)   /* data longer than the plugin's buffer */
#define VSHLINK_E_UNSUPPORTED   ((int32_t)0x80F10008)   /* the plugin does not handle this op */

typedef struct {
	int32_t  result;            /* 0 or an error */
	uint64_t value;
	uint64_t value2;
} vshlink_reply_t;

#endif /* __VSHLINK_PROTO_H__ */
