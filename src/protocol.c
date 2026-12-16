#include "protocol.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
void lp_parser_init(lp_parser *p, size_t limit, uint64_t offset,
                    lp_record_fn record, lp_end_fn end, void *ctx) {
    memset(p, 0, sizeof *p);
    p->limit=limit; p->offset=offset; p->on_record=record; p->on_end=end; p->context=ctx;
}
void lp_parser_destroy(lp_parser *p) { free(p->record); p->record=NULL; }
static int fail(lp_parser *p, const char *s) { p->error=s; return -1; }
int lp_parser_feed(lp_parser *p, const unsigned char *data, size_t n) {
    static const unsigned char marker[]={12,12,12,12,12,12};
    if (p->error) return -1;
    for (size_t i=0;i<n;i++) {
        if (p->offset==UINT64_MAX) return fail(p,"OFFSET_OVERFLOW");
        p->offset++;
        if (data[i]=='\n') {
            int result;
            if (!p->plain_native && p->length==sizeof marker && !memcmp(p->record,marker,sizeof marker))
                result=p->on_end(p->context,p->offset);
            else {
                if (!p->length || (p->record[0]!=' ' && p->record[0]!=11 && !(p->plain_native && p->record[0]==12)))
                    return fail(p,"INVALID_CONTROL_RECORD");
                result=p->on_record(p->context,p->record[0],p->record+1,p->length-1,p->offset);
            }
            p->length=0;
            if (result) return fail(p,"SINK_ERROR");
        } else {
            if (p->length>=p->limit) return fail(p,"RECORD_TOO_LARGE");
            if (p->length==p->capacity) {
                size_t cap=p->capacity ? p->capacity*2 : 256;
                if (cap>p->limit) cap=p->limit;
                void *q=realloc(p->record,cap);
                if (!q) return fail(p,"OUT_OF_MEMORY");
                p->record=q; p->capacity=cap;
            }
            p->record[p->length++]=data[i];
        }
    }
    return 0;
}
