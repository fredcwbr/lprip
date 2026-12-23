/* Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu,
 * GPT-6.1 Sol, remote headless Linux. Native-to-v1 derived-view normalizer. */
#ifndef LPNATIVE_H
#define LPNATIVE_H
#include <stddef.h>
#include <stdint.h>
typedef int (*ln_emit_fn)(void *, unsigned char, const unsigned char *, size_t);
typedef int (*ln_eoj_fn)(void *, const unsigned char *, size_t);
typedef struct {
    unsigned char *line;
    size_t length, capacity, limit;
    int cr, page, plain, framed_eoj;
    int dle, in_open, in_close, eoj_pending, pending_ff;
    unsigned char open_buf[4], close_buf[4];
    size_t open_len, close_len;
    uint64_t records, pages, folded_cr, inserted_lf;
    uint64_t opens, eojs, closes;
    const char *error;
    ln_emit_fn emit;
    ln_eoj_fn on_eoj_close;
    void *context;
} ln_parser;
void ln_init(ln_parser *, size_t, ln_emit_fn, void *);
/* Passive LF framing: prefix SPACE except existing leading VT/FF; no CR/page
 * interpretation, folding, FF splitting or end detection. */
void ln_init_plain(ln_parser *, size_t, ln_emit_fn, void *);
/* Experimental Option A (lp01-framed-eoj/1): DLE-escaped DATA + explicit OPEN/EOJ/CLOSE. */
void ln_init_framed_eoj(ln_parser *, size_t, ln_emit_fn, ln_eoj_fn, void *);
void ln_destroy(ln_parser *);
int ln_feed(ln_parser *, const unsigned char *, size_t);
/* Explicit operator snapshot only: EOF/silence never calls this implicitly. */
int ln_flush(ln_parser *);
#endif
