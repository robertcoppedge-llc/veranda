/* Veranda Help: binary guide format (/VERANDA/HELP/GUIDE.VHP).
   Built by tools/mkguide.py; read on demand one page at a time by apps/help.
   MIT licence (see LICENSE). */
#ifndef GUIDE_H
#define GUIDE_H

#define VHP_MAGIC0 'V'
#define VHP_MAGIC1 'H'
#define VHP_MAGIC2 'P'
#define VHP_MAGIC3 '1'

#define VHP_MAX_TOPICS 8
#define VHP_MAX_PAGES  32
#define VHP_PAGE_BUF   1536

/* Header: 16 bytes
   [0..3]  "VHP1"
   [4]     ntopics
   [5]     npages
   [6..15] reserved (0) */

/* Topic entry: 48 bytes
   [0..27]  title (NUL-terminated)
   [28..43] badge/subtitle (NUL-terminated)
   [44]     first_page (0-based)
   [45]     page_count
   [46]     color (theme.h palette index)
   [47]     icon_id */
#define VHP_TOPIC_SIZE 48

/* Page index entry: 4 bytes
   [0..1] offset (uint16 LE)
   [2..3] length (uint16 LE) */

/* Page header (inside page payload): 35 bytes
   [0]     topic_id
   [1]     page_in_topic (1-based)
   [2]     pages_in_topic
   [3..34] page title (NUL-terminated)
   [35..]  drawing opcodes terminated by OP_END */
#define VHP_PAGE_HDR 35

/* Drawing opcodes */
#define OP_END     0x00
#define OP_HEAD    0x01  /* u16 y, u8 color, u8 len, text */
#define OP_TEXT    0x02  /* u16 x, u16 y, u8 flags (1=bold, 2=bullet), u8 len, text */
#define OP_KEYROW  0x03  /* u16 y, u8 klen, key, u8 dlen, desc */
#define OP_BOX     0x04  /* u8 cx, cy, cw, ch, color, flags (1=frame,2=shadow,4=titlebar), u8 tlen, title */
#define OP_HLINE   0x05  /* u16 x0, x1, y, u8 style (0=line, 1=arrowR, 2=arrowLR) */
#define OP_VLINE   0x06  /* u16 x, y0, y1, u8 style (0=line, 1=arrowD) */
#define OP_BADGE   0x07  /* u8 cx, cy, cw, color, u8 len, text */
#define OP_ICON    0x08  /* u8 cx, cy, icon_id, u8 len, label */
#define OP_CALLOUT 0x09  /* u8 cy, ch, color, u8 tlen, title, u8 blen, body */

/* Built-in vector/card icon IDs */
#define IC_DESKTOP 0
#define IC_FOLDER  1
#define IC_WRAP    2
#define IC_APPS    3
#define IC_WIFI    4
#define IC_KEYS    5
#define IC_TRASH   6
#define IC_X16     7

#endif
