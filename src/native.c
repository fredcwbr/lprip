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
void ln_init_framed_eoj(ln_parser *p,size_t limit,ln_emit_fn emit,ln_eoj_fn on_eoj_close,void *context) {
    ln_init(p,limit,emit,context);p->framed_eoj=1;p->on_eoj_close=on_eoj_close;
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
    else if(p->framed_eoj){
        /* Ordinary DATA: p->page (from single DX10 CR+FF / leading FF) sets v1 VT (11);
         * literal 6xFF stays SPACE-prefixed DATA! */
        static const unsigned char sixff[6]={12,12,12,12,12,12};
        if(!p->page && n && (data[0]==11 || data[0]==12) && !(n==6 && !memcmp(data,sixff,6))){
            cc=11;data++;n--;
        }
    }
    if(p->emit(p->context,cc,data,n))return fail(p,"NATIVE_SINK_ERROR");
    p->records++;p->inserted_lf+=(unsigned)synthetic;p->length=0;p->page=0;return 0;
}
int ln_feed(ln_parser *p,const unsigned char *data,size_t n) {
    if(p->error)return -1;
    for(size_t i=0;i<n;i++){
        unsigned char c=data[i];
        if(p->framed_eoj){
            if(p->dle){
                p->dle=0;
                if(c==0x10){
                    if(p->in_close){if(p->close_len<sizeof p->close_buf)p->close_buf[p->close_len++]=0x10;}
                    else if(p->in_open>0){if(p->open_len<sizeof p->open_buf)p->open_buf[p->open_len++]=0x10;p->in_open--;}
                    else if(append(p,0x10))return -1;
                }else if(c=='O'){
                    p->in_open=2;p->open_len=0;p->opens++;
                }else if(c=='E'){
                    p->eoj_pending=1;p->eojs++;
                }else if(c=='C'){
                    p->in_close=1;p->close_len=0;
                }else if(c=='Z'){
                    if(!p->in_close)return fail(p,"FRAMED_EOJ_UNEXPECTED_CLOSE_END");
                    p->in_close=0;p->closes++;
                    if(p->eoj_pending){
                        if(p->pending_ff){p->pending_ff=0;if(append(p,12))return -1;}
                        if((p->length||p->page) && line(p,1))return -1;
                        p->eoj_pending=0;
                        if(p->on_eoj_close && p->on_eoj_close(p->context,p->close_buf,p->close_len))
                            return fail(p,"FRAMED_EOJ_CUT_ERROR");
                    }
                }else return fail(p,"FRAMED_EOJ_UNKNOWN_DLE_TAG");
                continue;
            }
            if(c==0x10){p->dle=1;continue;}
            if(p->in_open>0){if(p->open_len<sizeof p->open_buf)p->open_buf[p->open_len++]=c;p->in_open--;continue;}
            if(p->in_close){if(p->close_len<sizeof p->close_buf)p->close_buf[p->close_len++]=c;continue;}
            /* Resolve any pending single FF before processing c:
             * - Another FF (12) starts a multi-FF literal run (e.g. 6xFF): keep verbatim in DATA.
             * - Any other byte means the prior FF was a genuine DX10 single form-feed:
             *   flush prior line, set p->page=1 (VT), and fold an immediately following CR/LF. */
            if(p->pending_ff){
                p->pending_ff=0;
                if(c==12){
                    if(append(p,12)||append(p,12))return -1;
                    continue;
                }
                if(p->length && line(p,1))return -1;
                if(p->page && line(p,1))return -1;
                p->page=1;p->pages++;
                if(c==13){p->folded_cr++;continue;}
                if(c==10)continue;
            }
            if(c==12 && (p->length==0 || p->line[p->length-1]==13)){
                p->pending_ff=1;
                continue;
            }
            if(c==13 && p->length==0){p->folded_cr++;continue;}
            if(c==10){if(line(p,0))return -1;}
            else if(append(p,c))return -1;
            continue;
        }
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
    if(p->pending_ff){p->pending_ff=0;if(append(p,12))return -1;}
    if(p->cr){p->cr=0;if(append(p,13))return -1;}
    return (p->length||p->page)?line(p,1):0;
}
