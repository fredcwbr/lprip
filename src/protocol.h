/* Project: Frederico Carlos Wilhelms. Assistance: Academia Co-scientist /
 * Academia.edu, GPT-6.1 Sol. Independent implementation; see README.md. */
#ifndef LPRIP_PROTOCOL_H
#define LPRIP_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>
/* v1 records: SPACE + payload + LF; VT + payload + LF;
 * report-end: six FF bytes + LF, starting at a record boundary.
 * Payload may contain arbitrary bytes except LF, which terminates a record.
 * The original wire bytes are journaled independently of this decoder. */
typedef int (*lp_record_fn)(void *, unsigned char, const unsigned char *, size_t, uint64_t);
typedef int (*lp_end_fn)(void *, uint64_t);
typedef struct {
    unsigned char *record;
    size_t length, capacity, limit;
    uint64_t offset;
    lp_record_fn on_record;
    lp_end_fn on_end;
    void *context;
    const char *error;
    /* Plain native: leading VT/FF are page controls; never automatic EOJ. */
    int plain_native;
} lp_parser;
void lp_parser_init(lp_parser *, size_t, uint64_t, lp_record_fn, lp_end_fn, void *);
void lp_parser_destroy(lp_parser *);
int lp_parser_feed(lp_parser *, const unsigned char *, size_t);
#endif
