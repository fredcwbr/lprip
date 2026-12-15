#include "protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { unsigned char body[4096]; size_t used, ends, lines; uint64_t end[8]; } sink;
static int record(void *ctx,unsigned char cc,const unsigned char *p,size_t n,uint64_t end) {
    (void)end;sink *s=ctx;assert(s->used+n+2<sizeof s->body);
    if(cc==11)s->body[s->used++]=12;
    memcpy(s->body+s->used,p,n);s->used+=n;s->body[s->used++]='\n';s->lines++;return 0;
}
static int boundary(void *ctx,uint64_t end) {sink *s=ctx;assert(s->ends<8);s->end[s->ends++]=end;return 0;}
int main(void) {
    const unsigned char wire[]={' ','a',0,255,'\n',11,'b','\n',12,12,12,12,12,12,'\n',' ','c','\n',12,12,12,12,12,12,'\n'};
    const unsigned char body[]={'a',0,255,'\n',12,'b','\n','c','\n'};
    unsigned checks=0;
    /* Every two-chunk split, including every marker split and an empty feed. */
    for(size_t split=0;split<=sizeof wire;split++){
        sink s={0};lp_parser p;lp_parser_init(&p,1024,0,record,boundary,&s);
        assert(!lp_parser_feed(&p,wire,split));assert(!lp_parser_feed(&p,wire+split,sizeof wire-split));
        assert(s.ends==2&&s.end[0]==15&&s.end[1]==25&&s.lines==3);
        assert(s.used==sizeof body&&!memcmp(s.body,body,sizeof body));
        assert(p.length==0&&p.offset==sizeof wire);lp_parser_destroy(&p);checks++;
    }
    /* Byte-at-a-time reads exercise persistent control-position state. */
    sink s={0};lp_parser p;lp_parser_init(&p,1024,0,record,boundary,&s);
    for(size_t i=0;i<sizeof wire;i++)assert(!lp_parser_feed(&p,wire+i,1));
    assert(s.ends==2);lp_parser_destroy(&p);checks++;
    /* Six literal FF payload bytes are NOT control-column report endings. */
    const unsigned char literal[]={' ',12,12,12,12,12,12,'\n'};
    memset(&s,0,sizeof s);lp_parser_init(&p,1024,0,record,boundary,&s);
    assert(!lp_parser_feed(&p,literal,sizeof literal));assert(s.ends==0&&s.lines==1);lp_parser_destroy(&p);checks++;
    /* An incomplete marker does not become an end on silence or destruction. */
    const unsigned char partial[]={12,12,12,12,12};
    memset(&s,0,sizeof s);lp_parser_init(&p,1024,0,record,boundary,&s);
    assert(!lp_parser_feed(&p,partial,sizeof partial));assert(!s.ends&&p.length==5);lp_parser_destroy(&p);checks++;
    /* Every possible byte appears in the input without violating LF framing. */
    unsigned char binary[1024];size_t n=0;
    for(unsigned value=0;value<256;value++)if(value!=10){binary[n++]=' ';binary[n++]=(unsigned char)value;binary[n++]='\n';}
    memset(&s,0,sizeof s);lp_parser_init(&p,1024,100,record,boundary,&s);
    for(size_t i=0;i<n;i++)assert(!lp_parser_feed(&p,binary+i,1));
    assert(p.offset==100+n&&s.lines==255&&!s.ends);
    unsigned seen[256]={0};for(size_t i=0;i<s.used;i++)seen[s.body[i]]=1;
    for(unsigned value=0;value<256;value++)assert(seen[value]);
    lp_parser_destroy(&p);checks++;
    printf("protocol: %u cases passed (all splits, control-position cuts, all byte values)\n",checks);
    return 0;
}
