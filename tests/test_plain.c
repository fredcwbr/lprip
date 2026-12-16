/* Passive plain LP01 framing; no guest/driver/recovery/collision tests.
 * Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu;
 * GPT-6.1 Sol, remote headless Linux. */
#include "native.h"
#include "protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {unsigned char wire[2048];size_t n;int ends,records;} sink;
static int emit(void *context,unsigned char cc,const unsigned char *data,size_t n) {
    sink *s=context;if(s->n+n+2>sizeof s->wire)return -1;
    s->wire[s->n++]=cc;if(n)memcpy(s->wire+s->n,data,n);s->n+=n;s->wire[s->n++]='\n';return 0;
}
static int record(void *context,unsigned char cc,const unsigned char *data,size_t n,uint64_t offset) {
    sink *s=context;(void)data;(void)n;(void)offset;assert(cc==32||cc==11||cc==12);s->records++;return 0;
}
static int end(void *context,uint64_t offset) {(void)offset;((sink *)context)->ends++;return 0;}
static int reject(void *context,unsigned char cc,const unsigned char *data,size_t n) {
    (void)context;(void)cc;(void)data;(void)n;return -1;
}
static size_t check(const unsigned char *in,size_t n,const unsigned char *out,size_t length,int pending) {
    for(size_t split=0;split<=n;split++){
        sink s={0};ln_parser p;ln_init_plain(&p,1024,emit,&s);
        assert(!ln_feed(&p,in,split));assert(!ln_feed(&p,in+split,n-split));
        assert(!p.pages&&!p.folded_cr&&!p.cr&&!p.page);
        if(pending){assert(s.n==0);assert(p.length==n);} /* EOF does not flush. */
        assert(!ln_flush(&p));assert(s.n==length&&!memcmp(s.wire,out,length));
        assert(p.inserted_lf==(unsigned)pending);
        lp_parser decoder;lp_parser_init(&decoder,1024,0,record,end,&s);decoder.plain_native=1;
        assert(!lp_parser_feed(&decoder,s.wire,s.n));assert(!decoder.length&&!s.ends);
        assert(s.records>0);lp_parser_destroy(&decoder);ln_destroy(&p);
    }
    return n+1;
}
#define CASE(a,b,pending) splits+=check((const unsigned char *)(a),sizeof(a)-1,(const unsigned char *)(b),sizeof(b)-1,pending)
int main(void) {
    size_t splits=0;
    CASE("A\r\nB\rC\n"," A\r\n B\rC\n",0);
    CASE(" hello\n\n","  hello\n \n",0);
    CASE("\vPAGE\n\fNEXT\n","\vPAGE\n\fNEXT\n",0);
    CASE("A\fB\vC\n"," A\fB\vC\n",0);
    CASE("\f\f\f\f\f\f\n","\f\f\f\f\f\f\n",0);
    CASE("\f\fVT?\n","\f\fVT?\n",0);
    CASE("tail\r\f"," tail\r\f\n",1);
    unsigned char all[256],out[257];size_t n=0;
    for(int i=0;i<256;i++)if(i!=10)all[n++]=(unsigned char)i;
    all[n++]='\n';out[0]=32;memcpy(out+1,all,n);splits+=check(all,n,out,n+1,0);
    ln_parser p;sink s={0};ln_init_plain(&p,3,emit,&s);
    assert(ln_feed(&p,(const unsigned char *)"four",4));assert(!strcmp(p.error,"NATIVE_RECORD_TOO_LARGE"));ln_destroy(&p);
    ln_init_plain(&p,8,reject,NULL);assert(ln_feed(&p,(const unsigned char *)"x\n",2));
    assert(!strcmp(p.error,"NATIVE_SINK_ERROR"));ln_destroy(&p);
    printf("plain: 8 passive fixtures (%zu split placements) + 2 bound/sink checks; no CR/VT/FF interpretation or automatic EOJ\n",splits);
    return 0;
}
