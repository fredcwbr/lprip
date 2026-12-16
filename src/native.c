#include "native.h"
#include <stdlib.h>
#include <string.h>
static int fail(ln_parser *p,const char *error) {p->error=error;return -1;}
void ln_init(ln_parser *p,size_t limit,ln_emit_fn emit,void *context) {
    memset(p,0,sizeof *p);p->limit=limit;p->emit=emit;p->context=context;
}
void ln_init_plain(ln_parser *p,size_t limit,ln_emit_fn emit,void *context) {
    ln_init(p,limit,emit,context);p->plain=1;
}
void ln_destroy(ln_parser *p) {free(p->line);p->line=NULL;}
static int append(ln_parser *p,unsigned char c) {
    if(p->length==p->limit)return fail(p,"NATIVE_RECORD_TOO_LARGE");
    if(p->length==p->capacity){size_t cap=p->capacity?p->capacity*2:256;
        if(cap>p->limit)cap=p->limit;
        void *next=realloc(p->line,cap);if(!next)return fail(p,"OUT_OF_MEMORY");
        p->line=next;p->capacity=cap;
    }
    p->line[p->length++]=c;return 0;
}
static int line(ln_parser *p,int synthetic) {
    unsigned char cc=p->page?11:32;const unsigned char *data=p->line;size_t n=p->length;
    if(p->plain){cc=32;if(n&&(data[0]==11||data[0]==12)){cc=data[0];data++;n--;}}
    if(p->emit(p->context,cc,data,n))return fail(p,"NATIVE_SINK_ERROR");
    p->records++;p->inserted_lf+=(unsigned)synthetic;p->length=0;p->page=0;return 0;
}
int ln_feed(ln_parser *p,const unsigned char *data,size_t n) {
    if(p->error)return -1;
    for(size_t i=0;i<n;i++){
        unsigned char c=data[i];
        if(p->plain){
            if(c==10){if(line(p,0))return -1;}
            else if(append(p,c))return -1;
            continue;
        }
        if(p->cr){p->cr=0;
            if(c==10||c==12)p->folded_cr++;
            else if(append(p,13))return -1;
        }
        if(c==13)p->cr=1;
        else if(c==10){if(line(p,0))return -1;}
        else if(c==12){
            if(p->length&&line(p,1))return -1;
            if(p->page&&line(p,1))return -1;
            p->page=1;p->pages++;
        }else if(append(p,c))return -1;
    }
    return 0;
}
int ln_flush(ln_parser *p) {
    if(p->error)return -1;
    if(p->cr){p->cr=0;if(append(p,13))return -1;}
    return (p->length||p->page)?line(p,1):0;
}
