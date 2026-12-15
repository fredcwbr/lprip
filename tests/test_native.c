#include "native.h"
#include "protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {unsigned char data[8192];size_t used;int reject;} sink;
static int emit(void *ctx,unsigned char cc,const unsigned char *data,size_t n) {
    sink *s=ctx;if(s->reject||s->used+n+2>sizeof s->data)return -1;
    s->data[s->used++]=cc;if(n)memcpy(s->data+s->used,data,n);s->used+=n;s->data[s->used++]='\n';return 0;
}
static int record(void *ctx,unsigned char cc,const unsigned char *data,size_t n,uint64_t end) {(void)ctx;(void)cc;(void)data;(void)n;(void)end;return 0;}
static int ended(void *ctx,uint64_t end) {(void)end;(*(int *)ctx)++;return 0;}
#define CASE(a,b) {a,sizeof(a)-1,b,sizeof(b)-1}
int main(void) {
    const struct {const char *in;size_t n;const char *out;size_t m;} cases[]={
        CASE("",""),CASE("\n"," \n"),CASE("abc\n"," abc\n"),
        CASE("abc\r\n"," abc\n"),CASE("\r\n"," \n"),
        CASE("abc\r\fdef\n"," abc\n\vdef\n"),CASE("\fabc\n","\vabc\n"),
        CASE("\f\n","\v\n"),CASE("\f\f","\v\n\v\n"),
        CASE("abc\rX\n"," abc\rX\n"),CASE("\0\377\n"," \0\377\n"),
        CASE("\r\r\n"," \r\n"),CASE("partial"," partial\n"),CASE("\r"," \r\n"),
        CASE("\f\f\f\f\f\f","\v\n\v\n\v\n\v\n\v\n\v\n"),
        CASE("RIP example\n"," RIP example\n"),CASE("\vtab\n"," \vtab\n")
    };
    size_t runs=0;
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++)for(size_t split=0;split<=cases[i].n;split++){
        sink s={0};ln_parser p;ln_init(&p,1024,emit,&s);
        if(ln_feed(&p,(const unsigned char *)cases[i].in,split)||ln_feed(&p,(const unsigned char *)cases[i].in+split,cases[i].n-split)||ln_flush(&p)||s.used!=cases[i].m||memcmp(s.data,cases[i].out,s.used)){
            fprintf(stderr,"native case %zu split %zu failed\n",i,split);return 1;}
        int cuts=0;lp_parser wire;lp_parser_init(&wire,2048,0,record,ended,&cuts);
        if(lp_parser_feed(&wire,s.data,s.used)||wire.length||cuts){fprintf(stderr,"native view invalid or injected report end\n");return 1;}
        lp_parser_destroy(&wire);ln_destroy(&p);runs++;
    }
    sink s={0};ln_parser p;ln_init(&p,3,emit,&s);
    if(ln_feed(&p,(const unsigned char *)"abcd",4)==0||strcmp(p.error,"NATIVE_RECORD_TOO_LARGE"))return 1;
    ln_destroy(&p);s.reject=1;ln_init(&p,10,emit,&s);
    if(ln_feed(&p,(const unsigned char *)"a\n",2)==0||strcmp(p.error,"NATIVE_SINK_ERROR"))return 1;
    ln_destroy(&p);
    printf("native: 17 fixtures (%zu split placements) + 2 bound/sink checks passed; no native report-end inference\n",runs);
    return 0;
}
