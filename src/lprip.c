/* lprip: independent offline-first C prototype, December 2026.
 * Project direction: Frederico Carlos Wilhelms.
 * Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
 * remote headless Linux. No prt1403/TI/IBM/Burroughs code copied.
 * See README.md for scope, assumptions, source credits and protocol. */
#include "protocol.h"
#include "service.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/file.h>
#include <sys/random.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <limits.h>
#include <ncurses.h>
#include <openssl/evp.h>

#define VERSION "0.5.0-grouped-history"
#define MAXLP 16
#define RECORD_LIMIT (1024u*1024u)
static volatile sig_atomic_t stopping;
static void stop_signal(int sig) { (void)sig; stopping=1; }
static void die(const char *fmt, ...) {
    va_list a; va_start(a,fmt); vfprintf(stderr,fmt,a); va_end(a);
    fprintf(stderr,": %s\n",strerror(errno)); exit(1);
}
static int write_all(int fd,const void *buf,size_t n) {
    const unsigned char *p=buf;
    while(n) { ssize_t r=write(fd,p,n); if(r<0&&errno==EINTR) continue;
        if(r<=0) return -1;
        p+=r; n-=(size_t)r; }
    return 0;
}
static int format(char *out,size_t cap,const char *fmt,...) {
    va_list a; va_start(a,fmt); int n=vsnprintf(out,cap,fmt,a); va_end(a);
    if(n<0 || (size_t)n>=cap) { errno=ENAMETOOLONG; return -1; } return 0;
}
static int random_bytes(void *buf,size_t n) {
    unsigned char *p=buf;
    while(n) { ssize_t r=getrandom(p,n,0); if(r<0&&errno==EINTR) continue;
        if(r<=0)return -1;
        p+=r; n-=(size_t)r; } return 0;
}
static int identifier(char out[33]) {
    unsigned char b[16]; if(random_bytes(b,sizeof b))return -1;
    for(size_t i=0;i<sizeof b;i++)snprintf(out+2*i,3,"%02x",b[i]);
    return 0;
}
static void utc(char *out,size_t cap,const char *fmt) {
    time_t now=time(NULL); struct tm t; gmtime_r(&now,&t); strftime(out,cap,fmt,&t);
}
static int printer_id(const char *s) {
    size_t n=strlen(s); if(!n||n>16||s[0]<'A'||s[0]>'Z')return 0;
    for(size_t i=1;i<n;i++) if(!((s[i]>='A'&&s[i]<='Z')||isdigit((unsigned char)s[i])||s[i]=='_'))return 0;
    return 1;
}
static int component(const char *s) {
    size_t n=strlen(s); if(!n||n>240||!strcmp(s,".")||!strcmp(s,".."))return 0;
    for(size_t i=0;i<n;i++) if(!(isalnum((unsigned char)s[i])||s[i]=='-'||s[i]=='_'||s[i]=='.'))return 0;
    return 1;
}
/* Walk beneath an existing directory FD: no symlinks, no traversal. */
static int tree(int base,const char *path) {
    if(!path||!*path||*path=='/'||strlen(path)>=PATH_MAX){errno=EINVAL;return -1;}
    char buf[PATH_MAX]; strcpy(buf,path); int fd=dup(base); if(fd<0)return -1;
    char *save=NULL;
    for(char *s=strtok_r(buf,"/",&save);s;s=strtok_r(NULL,"/",&save)) {
        if(!component(s)){close(fd);errno=EINVAL;return -1;}
        int made=mkdirat(fd,s,0700);
        if(made<0&&errno!=EEXIST){close(fd);return -1;}
        if(made==0&&fsync(fd)){close(fd);return -1;}
        int next=openat(fd,s,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(next<0){close(fd);return -1;} close(fd); fd=next;
    }
    return fd;
}
static int root_open(const char *path,char absolute[PATH_MAX]) {
    int base=open(*path=='/'?"/":".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(base<0)return -1;
    int fd=tree(base,*path=='/'?path+1:path); close(base); if(fd<0)return -1;
    struct stat s;
    if(fstat(fd,&s)||s.st_uid!=getuid()||(s.st_mode&0077)){
        close(fd);errno=EPERM;return -1;
    }
    if(!realpath(path,absolute)){close(fd);return -1;} return fd;
}
static const char *setting(const char *id,const char *key,const char *fallback) {
    char name[96]; snprintf(name,sizeof name,"LPRIP_%s_%s",id,key);
    const char *v=getenv(name); if(v&&*v)return v;
    snprintf(name,sizeof name,"LPRIP_%s",key);v=getenv(name);
    return v&&*v?v:fallback;
}
static int json_string(char *out,size_t cap,const char *s) {
    size_t p=0; if(cap<3)return -1; out[p++]='"';
    for(const unsigned char *q=(const unsigned char *)s;*q;q++){
        if(*q=='"'||*q=='\\'){if(p+2>=cap)return -1;out[p++]='\\';out[p++]=(char)*q;}
        else if(*q<32||*q>126){if(p+6>=cap)return -1;snprintf(out+p,7,"\\u%04x",*q);p+=6;}
        else {if(p+1>=cap)return -1;out[p++]=(char)*q;}
    }
    if(p+2>cap)return -1;
    out[p++]='"';out[p]=0;return 0;
}
static void printable(char *out,size_t cap,const char *s) {
    size_t p=0; for(;*s&&p+1<cap;s++)out[p++]=(*s>=32&&*s<=126)?*s:'?';out[p]=0;
}
static int number_load(int dir,const char *name,uint64_t fallback,uint64_t *value) {
    int f=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if(f<0){if(errno==ENOENT){*value=fallback;return 0;}return -1;}
    char b[64];ssize_t n=read(f,b,sizeof b-1);int err=close(f);
    if(n<=0||err)return -1;
    b[n]=0;char *end;errno=0;
    unsigned long long x=strtoull(b,&end,10);
    if(errno||end==b||(*end!='\n'&&*end)){errno=EINVAL;return -1;}
    *value=(uint64_t)x;return 0;
}
static int number_save(int dir,const char *name,uint64_t value) {
    char tmp[96],b[64];if(format(tmp,sizeof tmp,".%s.%ld.tmp",name,(long)getpid()))return -1;
    int f=openat(dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);if(f<0)return -1;
    int n=snprintf(b,sizeof b,"%" PRIu64 "\n",value);
    int bad=write_all(f,b,(size_t)n)||fsync(f);if(close(f))bad=1;
    if(bad)return -1;
    if(renameat(dir,tmp,dir,name)||fsync(dir))return -1;
    return 0;
}
static int new_file(int dir,const char *name) {
    return openat(dir,name,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
}
static int copy_range(int src,uint64_t start,uint64_t n,int dst,char hash[65]) {
    EVP_MD_CTX *ctx=EVP_MD_CTX_new(); if(!ctx)return -1;
    unsigned char b[65536],digest[EVP_MAX_MD_SIZE];unsigned int dn=0;int bad=0;
    if(EVP_DigestInit_ex(ctx,EVP_sha256(),NULL)!=1)bad=1;
    while(n&&!bad){size_t want=n>sizeof b?sizeof b:(size_t)n;
        ssize_t r=pread(src,b,want,(off_t)start);if(r<0&&errno==EINTR)continue;
        if(r<=0||write_all(dst,b,(size_t)r)||EVP_DigestUpdate(ctx,b,(size_t)r)!=1){bad=1;break;}
        start+=(uint64_t)r;n-=(uint64_t)r;
    }
    if(!bad&&EVP_DigestFinal_ex(ctx,digest,&dn)!=1)bad=1;
    EVP_MD_CTX_free(ctx);if(bad||dn!=32)return -1;
    for(unsigned int i=0;i<dn;i++)snprintf(hash+2*i,3,"%02x",digest[i]);
    return fsync(dst);
}

typedef struct {
    char id[17],root[PATH_MAX],epoch[33],started[32];
    int rootfd,runfd,spoolfd,journal,body,listener,fifo,lockfd,held,plain_native,framed_eoj;
    uint64_t captured,start,sequence,published,reports,aborts;
    lp_parser parser;
    char fault[160],receipt[8192];
} worker;
static int expand(worker *w,const char *in,uint64_t seq,int random_fields,char *out,size_t cap) {
    char date[16],clock[16];utc(date,sizeof date,"%Y%m%d");utc(clock,sizeof clock,"%H%M%S");
    size_t p=0;
    for(size_t i=0;in[i];){
        const char *piece=NULL;char digits[32];size_t n=0;
        if(in[i]=='\\'&&in[i+1]){if(p+1>=cap)return -1;out[p++]=in[i+1];i+=2;continue;}
        if(in[i]=='{') {
            const char *end=strchr(in+i,'}');if(!end)return -1;size_t k=(size_t)(end-(in+i))+1;
            if(k==9&&!strncmp(in+i,"{printer}",k))piece=w->id;
            else if(k==6&&!strncmp(in+i,"{date}",k))piece=date;
            else if(k==6&&!strncmp(in+i,"{time}",k))piece=clock;
            else if(k==7&&!strncmp(in+i,"{epoch}",k))piece=w->epoch;
            else return -1;
            n=strlen(piece);i+=k;
        } else if(random_fields&&(in[i]=='N'||in[i]=='A'||in[i]=='X')) {
            size_t run=1;while(in[i+run]==in[i])run++;
            if(run<3){if(p+1>=cap)return -1;out[p++]=in[i++];continue;}
            if(p+run>=cap)return -1;
            if(in[i]=='N'){
                snprintf(digits,sizeof digits,"%" PRIu64,seq);size_t d=strlen(digits);if(d>run)return -1;
                memset(out+p,'0',run-d);memcpy(out+p+run-d,digits,d);p+=run;
            }else{
                const char *alphabet=in[i]=='A'?"ABCDEFGHIJKLMNOPQRSTUVWXYZ":"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
                unsigned int m=(unsigned int)strlen(alphabet),bound=256u-(256u%m);
                for(size_t k=0;k<run;k++){unsigned char r;do{if(random_bytes(&r,1))return -1;}while(r>=bound);out[p++]=alphabet[r%m];}
            }
            i+=run;continue;
        }else{if(p+1>=cap)return -1;out[p++]=in[i++];continue;}
        if(p+n>=cap)return -1;
        memcpy(out+p,piece,n);p+=n;
    }
    out[p]=0;return 0;
}
static int with_extension(char name[241],const char *ext) {
    static const char *allowed[]={".txt",".lst",".rpt",".tsv",".csv"};
    const char *dot=strrchr(name,'.');
    const char *test=dot?dot:ext;int valid=0;
    for(size_t i=0;i<sizeof allowed/sizeof *allowed;i++)if(!strcmp(test,allowed[i]))valid=1;
    if(!valid){errno=EINVAL;return -1;}
    if(!dot){size_t n=strlen(name),e=strlen(ext);if(n+e>220){errno=ENAMETOOLONG;return -1;}memcpy(name+n,ext,e+1);}
    return component(name)?0:-1;
}
static const char *suffixes[]={"",".wire",".body",".header.txt",".trailer.txt",".print.txt",".json",".READY"};
static const char *artifacts[]={"report","wire","body","header.txt","trailer.txt","print.txt","manifest.json","READY"};
static int name_available(int dir,const char *name) {
    for(size_t i=0;i<8;i++){char p[256];struct stat st;
        if(format(p,sizeof p,"%s%s",name,suffixes[i]))return -1;
        if(!fstatat(dir,p,&st,AT_SYMLINK_NOFOLLOW)){errno=EEXIST;return 0;}
        if(errno!=ENOENT)return -1;
    }return 1;
}
static int seal(worker *w,uint64_t end,const char *requested,const char *directory,int automatic) {
    if(!automatic&&end==w->start){strcpy(w->receipt,"{\"status\":\"NO_DATA\"}\n");return 0;}
    if(w->sequence==UINT64_MAX){errno=EOVERFLOW;return -1;}
    uint64_t seq=w->sequence++;
    if(number_save(w->spoolfd,"next-sequence",w->sequence))return -1;
    const char *templ=requested&&*requested&&strcmp(requested,"-")?requested:setting(w->id,"FILENAME","lp-{printer}-NNNNNN-XXXXXX");
    const char *path=directory&&*directory?directory:setting(w->id,"FILEPATH","reports/{printer}/{date}");
    char relative[PATH_MAX],name[241];
    if(expand(w,path,seq,0,relative,sizeof relative)){errno=EINVAL;return -1;}
    int destination=tree(w->rootfd,relative);if(destination<0)return -1;
    struct stat ds;if(fstat(destination,&ds)||ds.st_uid!=getuid()||(ds.st_mode&0077)){close(destination);errno=EPERM;return -1;}
    int available=0;
    for(int attempt=0;attempt<128;attempt++){
        if(expand(w,templ,seq,1,name,sizeof name)||with_extension(name,setting(w->id,"EXTENSION",".txt"))){close(destination);errno=EINVAL;return -1;}
        available=name_available(destination,name);if(available!=0)break;
    }
    if(available!=1){close(destination);errno=EEXIST;return -1;}
    char tx[33],txpath[80];if(identifier(tx)||format(txpath,sizeof txpath,"transactions/%s",tx)){close(destination);return -1;}
    int transaction=tree(w->spoolfd,txpath);if(transaction<0){close(destination);return -1;}
    int fds[8];for(size_t i=0;i<8;i++)fds[i]=-1;
    int bad=0;
    for(size_t i=0;i<8;i++)if((fds[i]=new_file(transaction,artifacts[i]))<0){bad=1;break;}
    char wire_hash[65],body_hash[65],report_hash[65];
    off_t body_size=lseek(w->body,0,SEEK_END);
    if(!bad&&(body_size<0||fsync(w->journal)||fsync(w->body)))bad=1;
    if(!bad&&copy_range(w->journal,w->start,end-w->start,fds[1],wire_hash))bad=1;
    if(!bad&&copy_range(w->body,0,(uint64_t)body_size,fds[2],body_hash))bad=1;
    const char *mode=setting(w->id,"FORMAT","raw");
    int raw=!strcmp(mode,"raw");
    if(strcmp(mode,"raw")&&strcmp(mode,"decoded")){bad=1;errno=EINVAL;}
    if(!bad&&copy_range(raw?fds[1]:fds[2],0,raw?end-w->start:(uint64_t)body_size,fds[0],report_hash))bad=1;
    char ended[32],description[256],user[96];utc(ended,sizeof ended,"%Y-%m-%dT%H:%M:%SZ");
    if(!*w->started)strcpy(w->started,ended);
    printable(description,sizeof description,setting(w->id,"DESCRIPTION","Unclassified printer output"));
    printable(user,sizeof user,setting(w->id,"USER",""));
    const char *boundary=automatic?"control_column_six_ff":"operator_snapshot";
    const char *heading=automatic?"END REPORT":"REPORT SNAPSHOT -- GUEST COMPLETION UNKNOWN";
    if(!bad){
        if(dprintf(fds[3],"================================================================\nSTART REPORT\n================================================================\nTITLE       : %s\nREPORT      : %s\nSEQUENCE    : %" PRIu64 "\nPRINTER     : %s\nOUTPUT      : %s\nCAPTURED AT : %s (host UTC)\n",description,tx,seq,w->id,name,w->started)<0)bad=1;
        if(*user&&dprintf(fds[3],"USER LABEL  : %s (environment supplied; not guest verified)\n",user)<0)bad=1;
        if(dprintf(fds[3],"----------------------------------------------------------------\nREPORT BODY FOLLOWS\n")<0)bad=1;
        if(dprintf(fds[4],"================================================================\n%s\n================================================================\nREPORT      : %s\nPRINTER     : %s\nSEALED AT   : %s (host UTC)\nBOUNDARY    : %s\nBODY BYTES  : %jd\nWIRE RANGE  : [%" PRIu64 ",%" PRIu64 ")\nNOTE        : report boundary is not application exit status\n================================================================\n",heading,tx,w->id,ended,boundary,(intmax_t)body_size,w->start,end)<0)bad=1;
    }
    if(!bad){
        struct stat a,b;if(fstat(fds[3],&a)||fstat(fds[4],&b))bad=1;
        char dummy[65];
        if(!bad&&(copy_range(fds[3],0,(uint64_t)a.st_size,fds[5],dummy)||write_all(fds[5],"\f",1)||copy_range(fds[2],0,(uint64_t)body_size,fds[5],dummy)))bad=1;
        unsigned char last=0;if(body_size>0&&pread(fds[2],&last,1,body_size-1)!=1)bad=1;
        if(!bad&&(last!=12)&&write_all(fds[5],"\f",1))bad=1;
        if(!bad&&(copy_range(fds[4],0,(uint64_t)b.st_size,fds[5],dummy)||write_all(fds[5],"\f",1)))bad=1;
    }
    char qname[600],qdir[PATH_MAX*6+3],qdesc[1600];
    if(json_string(qname,sizeof qname,name)||json_string(qdir,sizeof qdir,relative)||json_string(qdesc,sizeof qdesc,description))bad=1;
    if(!bad&&dprintf(fds[6],"{\"schema\":\"lprip/1\",\"transaction\":\"%s\",\"printer\":\"%s\",\"epoch\":\"%s\",\"sequence\":%" PRIu64 ",\"filename\":%s,\"directory\":%s,\"description\":%s,\"format\":\"%s\",\"wire_protocol\":\"%s\",\"boundary\":\"%s\",\"host_state\":\"SEALED\",\"application_exit\":null,\"wire_start\":%" PRIu64 ",\"wire_end\":%" PRIu64 ",\"wire_bytes\":%" PRIu64 ",\"body_bytes\":%jd,\"wire_sha256\":\"%s\",\"body_sha256\":\"%s\",\"report_sha256\":\"%s\",\"host_start\":\"%s\",\"host_seal\":\"%s\",\"implementation\":\"%s\"}\n",tx,w->id,w->epoch,seq,qname,qdir,qdesc,mode,w->framed_eoj?"lp01-framed-eoj/1":w->plain_native?"native-plain/1":"v1",boundary,w->start,end,end-w->start,(intmax_t)body_size,wire_hash,body_hash,report_hash,w->started,ended,VERSION)<0)bad=1;
    if(!bad&&dprintf(fds[7],"%s\n",tx)<0)bad=1;
    for(size_t i=0;i<8;i++)if(fds[i]>=0&&fsync(fds[i]))bad=1;
    if(!bad&&fsync(transaction))bad=1;
    /* Publish immutable artifacts without replacement. READY is last.
     * Multi-file publication is NOT collectively atomic. */
    for(size_t i=0;i<8&&!bad;i++){
        char public_name[256];if(format(public_name,sizeof public_name,"%s%s",name,suffixes[i])||linkat(transaction,artifacts[i],destination,public_name,0))bad=1;
    }
    if(!bad&&(fsync(destination)||number_save(w->spoolfd,"boundary",end)||number_save(w->spoolfd,"last-published",end)))bad=1;
    for(size_t i=0;i<8;i++)if(fds[i]>=0&&close(fds[i]))bad=1;
    close(transaction);close(destination);
    if(bad)return -1;
    w->start=end;w->published=end;w->reports++;w->started[0]=0;
    if(ftruncate(w->body,0)||lseek(w->body,0,SEEK_SET)<0)return -1;
    char full[PATH_MAX],quoted[PATH_MAX*6+3];
    if(format(full,sizeof full,"%s/%s/%s",w->root,relative,name)||json_string(quoted,sizeof quoted,full))return -1;
    return format(w->receipt,sizeof w->receipt,"{\"status\":\"PUBLISHED\",\"printer\":\"%s\",\"transaction\":\"%s\",\"wire_end\":%" PRIu64 ",\"path\":%s,\"boundary\":\"%s\"}\n",w->id,tx,end,quoted,boundary);
}
static int record_cb(void *ctx,unsigned char cc,const unsigned char *data,size_t n,uint64_t end) {
    (void)end;worker *w=ctx;if(!*w->started)utc(w->started,sizeof w->started,"%Y-%m-%dT%H:%M:%SZ");
    if((cc==11||(w->plain_native&&cc==12))&&write_all(w->body,"\f",1))return -1;
    return write_all(w->body,data,n)||write_all(w->body,"\n",1)?-1:0;
}
static int end_cb(void *ctx,uint64_t end) {return seal(ctx,end,NULL,NULL,1);}
/* Operator control is deliberately separate from automatic reconciliation.
 * ABORT CLOSE retains raw evidence, records an explicit disposition and HOLDS
 * the virtual printer. It never sends a guest completion/error indication. */
static int input_pending(worker *w) {
    struct pollfd p={.fd=w->fifo,.events=POLLIN};
    int r;do{r=poll(&p,1,0);}while(r<0&&errno==EINTR);
    if(r<0)return -1;
    return (p.revents&POLLIN)?1:0;
}
static int abort_close(worker *w,const char *reason) {
    if(!reason||!*reason)reason="operator request";
    if(strlen(reason)>512){errno=EINVAL;return -1;}
    w->held=1;
    if(number_save(w->spoolfd,"held",1))return -1;
    /* Bounded drain, without parsing: close queued output as aborted too.
     * An active producer must first be made quiescent by the operator. */
    size_t drained=0;
    while(drained<RECORD_LIMIT){
        unsigned char b[65536];ssize_t got=read(w->fifo,b,sizeof b);
        if(got<0&&errno==EINTR)continue;
        if(got<0&&errno==EAGAIN)break;
        if(got<0)return -1;
        if(!got)break;
        if(write_all(w->journal,b,(size_t)got))return -1;
        drained+=(size_t)got;
    }
    off_t end=lseek(w->journal,0,SEEK_END);
    if(end<0||(uint64_t)end<w->start){errno=EIO;return -1;}
    w->captured=(uint64_t)end;
    if(fsync(w->journal))return -1;
    int pending=input_pending(w);
    if(pending<0)return -1;
    if(pending){strcpy(w->receipt,"{\"status\":\"ERROR\",\"error\":\"INPUT_BUSY_RAW_RETAINED\",\"state\":\"HELD\"}\n");return 1;}
    if(w->sequence==UINT64_MAX){errno=EOVERFLOW;return -1;}
    uint64_t seq=w->sequence++;
    if(number_save(w->spoolfd,"next-sequence",w->sequence)||number_save(w->spoolfd,"last-published",w->published))return -1;
    char job[33],path[80],stamp[32];
    if(identifier(job)||format(path,sizeof path,"actions/%s",job))return -1;
    int dir=tree(w->spoolfd,path);if(dir<0)return -1;
    int wire=-1,body=-1,manifest=-1,ready=-1,bad=0;
    char wirehash[65],bodyhash[65],qreason[3075],qfault[1024];
    off_t body_size=lseek(w->body,0,SEEK_END);
    if(body_size<0||json_string(qreason,sizeof qreason,reason)||json_string(qfault,sizeof qfault,w->fault))bad=1;
    if(!bad&&(wire=new_file(dir,"wire"))<0)bad=1;
    if(!bad&&(body=new_file(dir,"body-prefix"))<0)bad=1;
    if(!bad&&(manifest=new_file(dir,"action.json"))<0)bad=1;
    if(!bad&&(copy_range(w->journal,w->start,w->captured-w->start,wire,wirehash)||copy_range(w->body,0,(uint64_t)body_size,body,bodyhash)))bad=1;
    utc(stamp,sizeof stamp,"%Y-%m-%dT%H:%M:%SZ");
    if(!bad&&dprintf(manifest,"{\"schema\":\"lprip/operator-action/1\",\"job\":\"%s\",\"printer\":\"%s\",\"sequence\":%" PRIu64 ",\"host_state\":\"ABORTED\",\"operation\":\"ABORT CLOSE\",\"reason\":%s,\"operator_uid\":%ju,\"host_closed\":\"%s\",\"wire_start\":%" PRIu64 ",\"wire_end\":%" PRIu64 ",\"wire_bytes\":%" PRIu64 ",\"wire_sha256\":\"%s\",\"derived_prefix_bytes\":%jd,\"derived_prefix_sha256\":\"%s\",\"derived_prefix_verified_complete\":false,\"fault_before\":%s,\"application_exit\":null,\"guest_status_changed\":false,\"implementation\":\"%s\"}\n",job,w->id,seq,qreason,(uintmax_t)getuid(),stamp,w->start,w->captured,w->captured-w->start,wirehash,(intmax_t)body_size,bodyhash,qfault,VERSION)<0)bad=1;
    if(!bad&&(fsync(manifest)||fsync(dir)||number_save(w->spoolfd,"boundary",w->captured)))bad=1;
    if(!bad){
        w->start=w->captured;w->started[0]=0;
        lp_parser_destroy(&w->parser);
        lp_parser_init(&w->parser,RECORD_LIMIT,w->start,record_cb,end_cb,w);w->parser.plain_native=w->plain_native;
        if(ftruncate(w->body,0)||lseek(w->body,0,SEEK_SET)<0)bad=1;
    }
    if(!bad&&(ready=new_file(dir,"READY"))<0)bad=1;
    if(!bad&&(dprintf(ready,"%s\n",job)<0||fsync(ready)||fsync(dir)))bad=1;
    int files[]={wire,body,manifest,ready};
    for(size_t i=0;i<sizeof files/sizeof *files;i++)if(files[i]>=0&&close(files[i]))bad=1;
    close(dir);
    if(bad)return -1;
    w->fault[0]=0;w->aborts++;
    return format(w->receipt,sizeof w->receipt,"{\"status\":\"ABORTED\",\"state\":\"HELD\",\"printer\":\"%s\",\"job\":\"abort-%s\",\"closed_through\":%" PRIu64 ",\"guest_status_changed\":false}\n",w->id,job,w->start);
}
static int job_token(const char *token,const char **directory,const char **file) {
    const char *id;
    if(!strncmp(token,"report-",7)){*directory="transactions";*file="manifest.json";id=token+7;}
    else if(!strncmp(token,"abort-",6)){*directory="actions";*file="action.json";id=token+6;}
    else return 0;
    if(strlen(id)!=32)return 0;
    for(size_t i=0;i<32;i++)if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='f')))return 0;
    return 1;
}
static int job_open(worker *w,const char *token) {
    const char *directory,*file;
    if(!job_token(token,&directory,&file)){errno=EINVAL;return -1;}
    (void)file;const char *id=strchr(token,'-')+1;
    /* Read only: inquiry must not create a missing job. */
    int parent=openat(w->spoolfd,directory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(parent<0)return -1;
    int dir=openat(parent,id,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);close(parent);return dir;
}
static void inquire_job(worker *w,const char *token,char *out,size_t cap) {
    const char *directory,*file;
    if(!job_token(token,&directory,&file)){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"BAD_JOB_TOKEN\"}\n");return;}
    int dir=job_open(w,token);
    if(dir<0){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"JOB_NOT_FOUND\"}\n");return;}
    int f=openat(dir,file,O_RDONLY|O_NOFOLLOW|O_CLOEXEC);struct stat st;
    char contents[8192];size_t length=0;int bad=0;
    if(f<0)bad=1;
    else if(fstat(f,&st)||!S_ISREG(st.st_mode)||st.st_size<1||(uint64_t)st.st_size>sizeof contents-512||(uint64_t)st.st_size>cap-512)bad=1;
    else while(length<(size_t)st.st_size){
        ssize_t got=read(f,contents+length,(size_t)st.st_size-length);
        if(got<0&&errno==EINTR)continue;
        if(got<=0){bad=1;break;}length+=(size_t)got;
    }
    if(f>=0)close(f);
    int present=!fstatat(dir,"READY",&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode);
    close(dir);
    if(bad||memchr(contents,0,length)){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"MANIFEST_UNAVAILABLE_OR_TOO_LARGE\"}\n");return;}
    contents[length]=0;
    if(format(out,cap,"{\"status\":\"JOB\",\"job\":\"%s\",\"ready_present\":%s,\"closed_through\":%" PRIu64 ",\"published_through\":%" PRIu64 ",\"manifest\":%s}\n",token,present?"true":"false",w->start,w->published,contents))snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"REPLY_TOO_LARGE\"}\n");
}
/* Read recorded UTC metadata, never inode times. Scan top-level JSON strings
 * only: escaped descriptions or nested fields must not impersonate a key. */
static int stamp_shape(const char *value) {
    for(size_t i=0;i<20;i++){
        char punctuation=i==4||i==7?'-':i==10?'T':i==13||i==16?':':i==19?'Z':0;
        if(punctuation?value[i]!=punctuation:!isdigit((unsigned char)value[i]))return 0;
    }
    return 1;
}
static int manifest_time(const char *json,const char *key,char stamp[21]) {
    int depth=0;size_t keylen=strlen(key);
    for(const char *p=json;*p;){
        if(*p=='{'||*p=='['){depth++;p++;continue;}
        if(*p=='}'||*p==']'){depth--;p++;continue;}
        if(*p!='\"'){p++;continue;}
        const char *start=++p;
        while(*p&&*p!='\"'){if(*p=='\\'&&p[1])p++;p++;}
        if(!*p)return 0;
        size_t length=(size_t)(p-start);p++;
        if(depth!=1||length!=keylen||memcmp(start,key,keylen))continue;
        const char *value=p;while(isspace((unsigned char)*value))value++;
        if(*value++!=':')continue;
        while(isspace((unsigned char)*value))value++;
        if(*value++!='\"'||strlen(value)<21||value[20]!='\"')continue;
        if(stamp_shape(value)){memcpy(stamp,value,20);stamp[20]=0;return 1;}
    }
    return 0;
}
static void job_time(int dir,const char *token,char stamp[21],const char **source) {
    strcpy(stamp,"unknown");*source="unknown";
    const char *directory,*file;if(dir<0||!job_token(token,&directory,&file))return;
    int fd=openat(dir,file,O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);if(fd<0)return;
    struct stat st;char json[8192];size_t used=0;int bad=fstat(fd,&st);
    if(!bad&&(!S_ISREG(st.st_mode)||st.st_size<1||(uint64_t)st.st_size>=sizeof json))bad=1;
    while(!bad&&used<(size_t)st.st_size){
        ssize_t n=read(fd,json+used,(size_t)st.st_size-used);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){bad=1;break;}used+=(size_t)n;
    }
    close(fd);if(bad||memchr(json,0,used))return;json[used]=0;
    const char *key=!strncmp(token,"abort-",6)?"host_closed":"host_seal";
    if(manifest_time(json,key,stamp))*source=key;
    else if(!strncmp(token,"report-",7)&&manifest_time(json,"host_start",stamp))*source="host_start";
}
static void list_jobs(worker *w,const char *after,char *out,size_t cap) {
    const char *unused_dir,*unused_file;
    if(*after&&!job_token(after,&unused_dir,&unused_file)){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"BAD_CURSOR\"}\n");return;}
    char jobs[32][40];size_t count=0;int more=0,bad=0;
    const char *names[]={"actions","transactions"},*prefix[]={"abort","report"};
    for(size_t kind=0;kind<2;kind++){
        int fd=openat(w->spoolfd,names[kind],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(fd<0){if(errno!=ENOENT)bad=1;continue;}
        DIR *dir=fdopendir(fd);if(!dir){close(fd);bad=1;continue;}
        struct dirent *entry;
        while((entry=readdir(dir))){
            if(strlen(entry->d_name)!=32)continue;
            char token[40];if(format(token,sizeof token,"%s-%s",prefix[kind],entry->d_name))continue;
            if(!job_token(token,&unused_dir,&unused_file)||strcmp(token,after)<=0)continue;
            struct stat st;if(fstatat(fd,entry->d_name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISDIR(st.st_mode))continue;
            size_t at=0;while(at<count&&strcmp(jobs[at],token)<0)at++;
            if(count==32){more=1;if(at==32)continue;}
            else count++;
            for(size_t i=count-1;i>at;i--)strcpy(jobs[i],jobs[i-1]);
            strcpy(jobs[at],token);
        }closedir(dir);
    }
    if(bad){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"HISTORY_READ_FAILED\"}\n");return;}
    size_t used=0;int n=snprintf(out,cap,"{\"status\":\"JOBS\",\"printer\":\"%s\",\"jobs\":[\n",w->id);
    if(n<0||(size_t)n>=cap)return;
    used=(size_t)n;
    for(size_t i=0;i<count;i++){
        int dir=job_open(w,jobs[i]);struct stat st;
        int present=dir>=0&&!fstatat(dir,"READY",&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode);
        char stamp[21];const char *source;job_time(dir,jobs[i],stamp,&source);
        if(dir>=0)close(dir);
        n=snprintf(out+used,cap-used,"%s{\"timestamp\":\"%s\",\"job\":\"%s\",\"ready_present\":%s,\"timestamp_source\":\"%s\"}",i?",\n":"",stamp,jobs[i],present?"true":"false",source);
        if(n<0||(size_t)n>=cap-used)return;
        used+=(size_t)n;
    }
    snprintf(out+used,cap-used,"\n],\"next\":\"%s\",\"ordering\":\"job_token\"}\n",more&&count?jobs[count-1]:"");
}
/* A separate chronological API leaves legacy LIST job-token cursors intact.
 * Keep only the best 32 rows per scan: history size does not grow memory use. */
typedef struct {char job[40],stamp[21];const char *source;int ready;} history_row;
static int order_desc(const char *text) {
    if(!strcasecmp(text,"desc"))return 1;
    if(!strcasecmp(text,"asc"))return 0;
    return -1;
}
static int history_cmp(const history_row *a,const history_row *b,int dates,int times) {
    int known_a=strcmp(a->stamp,"unknown")!=0,known_b=strcmp(b->stamp,"unknown")!=0;
    if(known_a!=known_b)return known_a?-1:1; /* Unknown dates always last. */
    if(known_a){
        int n=strncmp(a->stamp,b->stamp,10);if(n)return dates?-n:n;
        n=strcmp(a->stamp+11,b->stamp+11);if(n)return times?-n:n;
    }
    return strcmp(a->job,b->job); /* Stable tie-break for equal timestamps. */
}
static int history_cursor(char *out,size_t cap,const history_row *row,int dates,int times) {
    int known=strcmp(row->stamp,"unknown")!=0;
    return format(out,cap,"H1-%c%c-%c-%s-%s",dates?'D':'A',times?'D':'A',known?'K':'U',known?row->stamp:"0000-00-00T00:00:00Z",row->job);
}
static int history_after(const char *cursor,history_row *row,int dates,int times) {
    const char *dir,*file;
    if(strlen(cursor)<29||strncmp(cursor,"H1-",3)||cursor[3]!=(dates?'D':'A')||cursor[4]!=(times?'D':'A')||cursor[5]!='-'||cursor[7]!='-'||cursor[28]!='-'||!job_token(cursor+29,&dir,&file))return -1;
    memcpy(row->stamp,cursor+8,20);row->stamp[20]=0;
    if(cursor[6]=='K'){if(!stamp_shape(row->stamp))return -1;}
    else if(cursor[6]=='U'&&!strcmp(row->stamp,"0000-00-00T00:00:00Z"))strcpy(row->stamp,"unknown");
    else return -1;
    strcpy(row->job,cursor+29);return 0;
}
static void history_jobs(worker *w,char *args,char *out,size_t cap) {
    int dates=1,times=1;const char *cursor="";
    if(args&&*args){
        char *t=strchr(args,'\t');if(!t)goto bad_request;*t++=0;
        char *c=strchr(t,'\t');if(!c)goto bad_request;*c++=0;
        dates=order_desc(args);times=order_desc(t);cursor=c;
        if(dates<0||times<0||strchr(cursor,'\t'))goto bad_request;
    }
    history_row after={0},rows[32];size_t count=0;int more=0,bad=0;
    if(*cursor&&history_after(cursor,&after,dates,times)){
        snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"BAD_HISTORY_CURSOR\"}\n");return;
    }
    const char *names[]={"actions","transactions"},*prefix[]={"abort","report"};
    for(size_t kind=0;kind<2;kind++){
        int fd=openat(w->spoolfd,names[kind],O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
        if(fd<0){if(errno!=ENOENT)bad=1;continue;}
        DIR *directory=fdopendir(fd);if(!directory){close(fd);bad=1;continue;}
        for(;;){
            errno=0;struct dirent *entry=readdir(directory);
            if(!entry){if(errno)bad=1;break;}
            if(strlen(entry->d_name)!=32)continue;
            history_row row={0};const char *dir,*file;
            if(format(row.job,sizeof row.job,"%s-%s",prefix[kind],entry->d_name)||!job_token(row.job,&dir,&file))continue;
            struct stat st;if(fstatat(fd,entry->d_name,&st,AT_SYMLINK_NOFOLLOW)||!S_ISDIR(st.st_mode))continue;
            int job=job_open(w,row.job);job_time(job,row.job,row.stamp,&row.source);
            row.ready=job>=0&&!fstatat(job,"READY",&st,AT_SYMLINK_NOFOLLOW)&&S_ISREG(st.st_mode);
            if(job>=0)close(job);
            if(*cursor&&history_cmp(&row,&after,dates,times)<=0)continue;
            size_t at=0;while(at<count&&history_cmp(&rows[at],&row,dates,times)<0)at++;
            if(count==32){more=1;if(at==32)continue;}else count++;
            for(size_t i=count-1;i>at;i--)rows[i]=rows[i-1];
            rows[at]=row;
        }
        closedir(directory);
    }
    if(bad){snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"HISTORY_READ_FAILED\"}\n");return;}
    int n=snprintf(out,cap,"{\"status\":\"HISTORY\",\"printer\":\"%s\",\"grouping\":\"utc_date\",\"date_order\":\"%s\",\"time_order\":\"%s\",\"jobs\":[\n",w->id,dates?"desc":"asc",times?"desc":"asc");
    if(n<0||(size_t)n>=cap)goto too_large;
    size_t used=(size_t)n;
    for(size_t i=0;i<count;i++){
        history_row *row=&rows[i];char date[11]="unknown";
        if(strcmp(row->stamp,"unknown")){memcpy(date,row->stamp,10);date[10]=0;}
        n=snprintf(out+used,cap-used,"%s{\"timestamp\":\"%s\",\"job\":\"%s\",\"ready_present\":%s,\"timestamp_source\":\"%s\",\"date\":\"%s\"}",i?",\n":"",row->stamp,row->job,row->ready?"true":"false",row->source,date);
        if(n<0||(size_t)n>=cap-used)goto too_large;
        used+=(size_t)n;
    }
    char next[80]="";if(more&&count&&history_cursor(next,sizeof next,&rows[count-1],dates,times))goto too_large;
    n=snprintf(out+used,cap-used,"\n],\"next\":\"%s\",\"ordering\":\"utc_date_then_time_then_job\"}\n",next);
    if(n<0||(size_t)n>=cap-used)goto too_large;
    return;
 bad_request:snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"BAD_HISTORY_ORDER_OR_REQUEST\"}\n");return;
 too_large:snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"HISTORY_REPLY_TOO_LARGE\"}\n");
}
static void status(worker *w,char *out,size_t n) {
    char fault[1024];json_string(fault,sizeof fault,w->fault);
    snprintf(out,n,"{\"status\":\"%s\",\"printer\":\"%s\",\"wire_protocol\":\"%s\",\"captured\":%" PRIu64 ",\"parsed\":%" PRIu64 ",\"published\":%" PRIu64 ",\"closed_through\":%" PRIu64 ",\"unresolved_wire_bytes\":%" PRIu64 ",\"held\":%s,\"input_pending\":%s,\"partial_record_bytes\":%zu,\"reports_this_session\":%" PRIu64 ",\"aborts_this_session\":%" PRIu64 ",\"fault\":%s}\n",*w->fault?"FAULT":w->held?"HELD":"READY",w->id,w->framed_eoj?"lp01-framed-eoj/1":w->plain_native?"native-plain/1":"v1",w->captured,w->parser.offset,w->published,w->start,w->captured-w->start,w->held?"true":"false",input_pending(w)>0?"true":"false",w->parser.length,w->reports,w->aborts,fault);
}
static void handle_client(worker *w,int fd) {
    char b[2048],reply[8192];size_t used=0;int complete=0;
    for(int ticks=0;ticks<10&&!complete;ticks++){
        struct pollfd p={.fd=fd,.events=POLLIN};if(poll(&p,1,100)<=0)continue;
        ssize_t n=read(fd,b+used,sizeof b-1-used);if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        used+=(size_t)n;b[used]=0;if(memchr(b,'\n',used))complete=1;
        if(used==sizeof b-1)break;
    }
    if(!complete||memchr(b,0,used)){strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"BAD_REQUEST\"}\n");}
    else {
        *strchr(b,'\n')=0;
        char *args=strchr(b,'\t');if(args)*args++=0;
        if(!strcmp(b,"STATUS")||(!strcmp(b,"INQUIRE")&&(!args||!*args)))status(w,reply,sizeof reply);
        else if(!strcmp(b,"LIST"))list_jobs(w,args?args:"",reply,sizeof reply);
        else if(!strcmp(b,"HISTORY"))history_jobs(w,args,reply,sizeof reply);
        else if(!strcmp(b,"INQUIRE"))inquire_job(w,args,reply,sizeof reply);
        else if(!strcmp(b,"ABORT CLOSE")||!strcmp(b,"ABORT CLOSE QUIET")){
            if(args&&strlen(args)>512)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"REASON_TOO_LONG\"}\n");
            else {
                int r=abort_close(w,args);
                if(r<0){snprintf(w->fault,sizeof w->fault,"abort close: %s",strerror(errno));strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"ABORT_CLOSE_FAILED_RAW_RETAINED\",\"state\":\"HELD\"}\n");}
                else strcpy(reply,w->receipt);
            }
        }else if(!strcmp(b,"RESUME")){
            int pending=input_pending(w);
            if(*w->fault||w->captured!=w->start||w->parser.length||w->parser.error)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"UNRESOLVED_JOB_ABORT_CLOSE_REQUIRED\"}\n");
            else if(pending)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"INPUT_NOT_QUIET\"}\n");
            else if(number_save(w->spoolfd,"held",0))strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"RESUME_STATE_WRITE_FAILED\"}\n");
            else {w->held=0;strcpy(reply,"{\"status\":\"READY\",\"guest_status_changed\":false}\n");}
        }else if(!strcmp(b,"RIP")||!strcmp(b,"FINISH")||!strcmp(b,"COMPLETE")||!strcmp(b,"RIP QUIET")||!strcmp(b,"FINISH QUIET")||!strcmp(b,"COMPLETE QUIET")){
            char *name=args,*dir=NULL;if(name){dir=strchr(name,'\t');if(dir)*dir++=0;}
            if(*w->fault)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"PRINTER_FAULT\"}\n");
            else if(w->held)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"PRINTER_HELD\"}\n");
            else if(w->parser.length)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"INCOMPLETE_RECORD\"}\n");
            else if(seal(w,w->parser.offset,name,dir,0)){
                /* Publication errors can leave visible artifacts: retain them. */
                snprintf(w->fault,sizeof w->fault,"publication: %s",strerror(errno));
                strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"PUBLICATION_STOPPED_RAW_RETAINED\"}\n");
            } else strcpy(reply,w->receipt);
        }else strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"UNKNOWN_COMMAND\"}\n");
    }
    (void)write_all(fd,reply,strlen(reply));close(fd);
}
static int socket_path(char out[108],const char *root,const char *id) {return format(out,108,"%s/.run/%s.sock",root,id);}
static void worker_run(int rootfd,const char *root,const char *id,int native) {
    worker w;memset(&w,0,sizeof w);w.plain_native=native==2;w.framed_eoj=native==3;w.rootfd=rootfd;strcpy(w.root,root);strcpy(w.id,id);
    if(identifier(w.epoch))die("random epoch");
    char path[128];snprintf(path,sizeof path,".spool/%s",id);
    w.spoolfd=tree(rootfd,path);w.runfd=tree(rootfd,".run");if(w.spoolfd<0||w.runfd<0)die("create private directories");
    w.lockfd=openat(w.spoolfd,"lock",O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(w.lockfd<0||flock(w.lockfd,LOCK_EX|LOCK_NB))die("printer already owned");
    w.journal=openat(w.spoolfd,"journal.bin",O_RDWR|O_CREAT|O_APPEND|O_NOFOLLOW|O_CLOEXEC,0600);if(w.journal<0)die("journal open");
    off_t size=lseek(w.journal,0,SEEK_END);if(size<0||number_load(w.spoolfd,"boundary",0,&w.start)||number_load(w.spoolfd,"next-sequence",1,&w.sequence))die("persistent state");
    if((uint64_t)size<w.start){errno=EIO;die("%s: checkpoint exceeds journal; manual investigation required",id);}
    uint64_t held=0;
    if(number_load(w.spoolfd,"held",0,&held)||held>1||number_load(w.spoolfd,"last-published",w.start,&w.published)||w.published>w.start)die("operator state");
    w.held=(int)held;w.captured=(uint64_t)size;
    if(w.captured!=w.start)strcpy(w.fault,"RECOVERY_REQUIRED: raw tail quarantined; operator ABORT CLOSE available");
    int body_flags=O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC;
    if(!*w.fault)body_flags|=O_TRUNC;
    w.body=openat(w.spoolfd,"active.body",body_flags,0600);if(w.body<0)die("derived body open");
    lp_parser_init(&w.parser,RECORD_LIMIT,w.start,record_cb,end_cb,&w);w.parser.plain_native=w.plain_native;
    char endpoint[108],fifo_name[64];if(socket_path(endpoint,root,native?"collector-LP01":id))die("Unix socket path exceeds 107 bytes");
    snprintf(fifo_name,sizeof fifo_name,"%s.fifo",id);
    if(mkfifoat(w.runfd,fifo_name,0600)&&errno!=EEXIST)die("FIFO create");
    struct stat fs;if(fstatat(w.runfd,fifo_name,&fs,AT_SYMLINK_NOFOLLOW)||!S_ISFIFO(fs.st_mode)||fs.st_uid!=getuid())die("unsafe FIFO");
    w.fifo=openat(w.runfd,fifo_name,O_RDWR|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);if(w.fifo<0)die("FIFO open");
    w.listener=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(w.listener<0)die("socket");
    struct sockaddr_un address;memset(&address,0,sizeof address);address.sun_family=AF_UNIX;strcpy(address.sun_path,endpoint);
    /* Locked, private namespace. Only a stale socket may be removed. */
    struct stat ss;if(!lstat(endpoint,&ss)){if(!S_ISSOCK(ss.st_mode)||ss.st_uid!=getuid()){errno=EPERM;die("unsafe existing endpoint");}if(unlink(endpoint))die("stale socket unlink");}
    else if(errno!=ENOENT)die("socket stat");
    if(bind(w.listener,(struct sockaddr *)&address,sizeof address)||listen(w.listener,8))die("control bind/listen");
    while(!stopping){
        struct pollfd p[2]={{.fd=(*w.fault||w.held)?-1:w.fifo,.events=POLLIN},{.fd=w.listener,.events=POLLIN}};
        int ready=poll(p,2,100);if(ready<0){if(errno==EINTR)continue;die("poll");}
        /* Capture one bounded chunk, then service control: no EOF job heuristic. */
        if(p[0].revents&POLLIN){unsigned char buffer[65536];ssize_t n=read(w.fifo,buffer,sizeof buffer);
            if(n>0){
                if(write_all(w.journal,buffer,(size_t)n))snprintf(w.fault,sizeof w.fault,"journal write: %s",strerror(errno));
                else {w.captured+=(uint64_t)n;
                    if(lp_parser_feed(&w.parser,buffer,(size_t)n))snprintf(w.fault,sizeof w.fault,"%s: %s",w.parser.error,strerror(errno));}
            }else if(n<0&&errno!=EAGAIN&&errno!=EINTR)snprintf(w.fault,sizeof w.fault,"FIFO read: %s",strerror(errno));
        }
        if(p[1].revents&POLLIN){int client=accept4(w.listener,NULL,NULL,SOCK_CLOEXEC);
            if(client>=0){struct ucred peer;socklen_t len=sizeof peer;
                if(!getsockopt(client,SOL_SOCKET,SO_PEERCRED,&peer,&len)&&peer.uid==getuid())handle_client(&w,client);else close(client);}}
    }
    if(fsync(w.journal))fprintf(stderr,"%s: journal sync failed\n",id);
    lp_parser_destroy(&w.parser);close(w.listener);unlink(endpoint);close(w.fifo);close(w.body);close(w.journal);close(w.lockfd);close(w.runfd);close(w.spoolfd);close(rootfd);_exit(*w.fault?1:0);
}
static int request(const char *root,const char *id,const char *command,char *reply,size_t cap) {
    char resolved[PATH_MAX],path[108];if(!realpath(root,resolved)||socket_path(path,resolved,id))return -1;
    int f=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(f<0)return -1;
    struct timeval tv={.tv_sec=25};setsockopt(f,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(f,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    struct sockaddr_un a;memset(&a,0,sizeof a);a.sun_family=AF_UNIX;strcpy(a.sun_path,path);
    if(connect(f,(struct sockaddr *)&a,sizeof a)){close(f);return -1;}
    struct ucred peer;socklen_t len=sizeof peer;
    if(getsockopt(f,SOL_SOCKET,SO_PEERCRED,&peer,&len)||peer.uid!=getuid()){close(f);errno=EPERM;return -1;}
    if(write_all(f,command,strlen(command))){close(f);return -1;}
    shutdown(f,SHUT_WR);size_t n=0;
    while(n+1<cap){ssize_t r=read(f,reply+n,cap-n-1);if(r<0&&errno==EINTR)continue;if(r<0){close(f);return -1;}if(!r)break;n+=(size_t)r;}
    close(f);if(n+1==cap){errno=EMSGSIZE;return -1;}reply[n]=0;return n?0:-1;
}
static int ids_parse(const char *list,char ids[MAXLP][17]) {
    if(strlen(list)>MAXLP*17)return -1;
    char b[MAXLP*18];strcpy(b,list);char *save=NULL;int count=0;
    for(char *s=strtok_r(b,",",&save);s;s=strtok_r(NULL,",",&save)){
        if(count==MAXLP||!printer_id(s))return -1;
        for(int i=0;i<count;i++)if(!strcmp(ids[i],s))return -1;
        strcpy(ids[count++],s);
    }return count?count:-1;
}
static size_t tui_lines(const char *text,size_t *top,int first_row) {
    size_t starts[8193],ends[8193],lines=0,pos=0,length=strlen(text);
    int width=COLS>2?COLS-1:1,rows=LINES>first_row+1?LINES-first_row-1:1;
    while(pos<length&&lines<8193){
        starts[lines]=pos;size_t n=0;
        while(pos<length&&text[pos]!='\n'&&n<(size_t)width){pos++;n++;}
        ends[lines++]=pos;if(pos<length&&text[pos]=='\n')pos++;
    }
    if(*top>=lines)*top=lines?lines-1:0;
    for(int row=0;row<rows&&*top+(size_t)row<lines;row++){
        size_t at=*top+(size_t)row;
        mvaddnstr(row+first_row,0,text+starts[at],(int)(ends[at]-starts[at]));
    }
    return lines;
}
static void tui_view(const char *text,const char *title) {
    size_t top=0;
    while(!stopping){
        erase();mvprintw(0,0,"%s | j/k scroll | q return",title);
        size_t lines=tui_lines(text,&top,2);
        refresh();int key=getch();if(key=='q'||key==27)break;
        if((key=='j'||key==KEY_DOWN)&&top+1<lines)top++;
        if((key=='k'||key==KEY_UP)&&top)top--;
    }
}
/* These fields come from HISTORY's fixed ASCII response, not arbitrary job
 * descriptions. Reject escapes/controls instead of decoding them for curses. */
static int history_field(const char *json,const char *key,char *out,size_t cap) {
    char pattern[64];if(format(pattern,sizeof pattern,"\"%s\":\"",key))return -1;
    const char *p=strstr(json,pattern);if(!p)return -1;p+=strlen(pattern);
    const char *end=strchr(p,'\"');if(!end||(size_t)(end-p)>=cap)return -1;
    for(const char *s=p;s<end;s++)if((unsigned char)*s<32||(unsigned char)*s>126||*s=='\\')return -1;
    memcpy(out,p,(size_t)(end-p));out[end-p]=0;return 0;
}
static int history_text_add(char *out,size_t cap,size_t *used,const char *fmt,...) {
    va_list args;va_start(args,fmt);int n=vsnprintf(out+*used,cap-*used,fmt,args);va_end(args);
    if(n<0||(size_t)n>=cap-*used)return -1;
    *used+=(size_t)n;return 0;
}
static int history_text(const char *reply,char *text,size_t cap,char next[80],int dates,int times) {
    char value[32];size_t used=0;text[0]=0;
    if(history_field(reply,"status",value,sizeof value)||strcmp(value,"HISTORY")||history_field(reply,"next",next,80))return -1;
    if(history_field(reply,"date_order",value,sizeof value)||strcmp(value,dates?"desc":"asc"))return -1;
    if(history_field(reply,"time_order",value,sizeof value)||strcmp(value,times?"desc":"asc"))return -1;
    history_row after;if(*next&&history_after(next,&after,dates,times))return -1;
    const char *p=strstr(reply,"\"jobs\":[\n");if(!p)return -1;
    char previous[11]="";size_t count=0;
    while((p=strstr(p,"{\"timestamp\":"))){
        char row[256],stamp[21],token[40],date[11]="unknown";const char *dir,*file;
        size_t n=strcspn(p,"\n");if(n>=sizeof row||++count>32)return -1;
        memcpy(row,p,n);row[n]=0;p+=n;
        if(history_field(row,"timestamp",stamp,sizeof stamp)||history_field(row,"job",token,sizeof token)||!job_token(token,&dir,&file))return -1;
        if(strcmp(stamp,"unknown")){
            if(strlen(stamp)!=20||!stamp_shape(stamp))return -1;
            memcpy(date,stamp,10);date[10]=0;
        }
        if(strcmp(date,previous)){
            if(history_text_add(text,cap,&used,"\n=== %s%s ===\n",strcmp(date,"unknown")?date:"Unknown date",strcmp(date,"unknown")?" UTC":""))return -1;
            strcpy(previous,date);
        }
        if(history_text_add(text,cap,&used,"%-20s  %-39s  %s\n",stamp,token,strstr(row,"\"ready_present\":true")?"READY":"-"))return -1;
    }
    if(!count)return history_text_add(text,cap,&used,"No jobs in this page.\n");
    return 0;
}
static void tui_history(const char *root,const char *id,int *dates,int *times) {
    char cursor[80]="",next[80]="",text[8192]="",note[128]="";size_t top=0;
    unsigned page=1;int reload=1;
    while(!stopping){
        if(reload){
            char command[256],reply[8192];next[0]=0;
            snprintf(command,sizeof command,"HISTORY\t%s\t%s\t%s\n",*dates?"DESC":"ASC",*times?"DESC":"ASC",cursor);
            if(request(root,id,command,reply,sizeof reply))snprintf(text,sizeof text,"History request failed: %s\n",strerror(errno));
            else if(history_text(reply,text,sizeof text,next,*dates,*times)){
                next[0]=0;char safe[8192];printable(safe,sizeof safe,reply);
                snprintf(text,sizeof text,"History unavailable (matching client/server required):\n%.7900s",safe);
            }
            reload=0;clearok(stdscr,TRUE);
        }
        erase();mvprintw(0,0,"History %s | UTC | dates %s | within %s",id,*dates?"DESC":"ASC",*times?"DESC":"ASC");
        mvaddnstr(1,0,"d dates | t within | n next | b first | r refresh | j/k scroll | q back",COLS>1?COLS-1:1);
        mvprintw(2,0,"Page %u%s | %.*s",page,*next?"; more available":"; last page",COLS>40?COLS-40:1,note);
        size_t lines=tui_lines(text,&top,3);refresh();int key=getch();
        if(key=='q'||key==27)break;
        if((key=='j'||key==KEY_DOWN)&&top+1<lines)top++;
        if((key=='k'||key==KEY_UP)&&top)top--;
        if(key=='d'||key=='t'||key=='b'||key=='r'||key==KEY_HOME){
            if(key=='d')*dates=!*dates;
            if(key=='t')*times=!*times;
            cursor[0]=0;note[0]=0;page=1;top=0;reload=1;
        }
        if(key=='n'||key==KEY_NPAGE){
            if(*next){strcpy(cursor,next);page++;top=0;note[0]=0;reload=1;}
            else strcpy(note,"End of history");
        }
    }
}
static int tui_quiet(int row) {
    char value[16]="";echo();timeout(-1);
    mvprintw(row,0,"Guest output flushed/quiet at intended boundary? Type QUIET: ");clrtoeol();
    int result=getnstr(value,15);noecho();timeout(250);
    return result!=ERR&&!strcmp(value,"QUIET");
}
static int tui(const char *root,char ids[MAXLP][17],int count) {
    if(!isatty(STDIN_FILENO)||!isatty(STDOUT_FILENO)){fprintf(stderr,"ncurses TUI requires a terminal\n");return 2;}
    if(!initscr())return 1;
    cbreak();noecho();keypad(stdscr,TRUE);timeout(250);
    int selected=0,native[MAXLP]={0},history_dates=1,history_times=1;char message[65536]="",reply[65536],detail[256]="";
    while(!stopping){erase();mvprintw(0,0,"lprip %s | j/k LP | r/n finish | a ABORT CLOSE | u resume | h history | i inquire | q exit",VERSION);
        for(int i=0;i<count;i++){
            if(request(root,ids[i],"STATUS\n",reply,sizeof reply))snprintf(reply,sizeof reply,"unavailable: %s",strerror(errno));
            native[i]=strstr(reply,"\"input_mode\":\"native\"")?(strstr(reply,"\"native_mode\":\"plain\"")?2:1):0;
            if(i==selected){const char *tail=native[i]?strstr(reply,"\"pending_native_bytes\":"):NULL;snprintf(detail,sizeof detail,"%s%.180s",native[i]==2?"Plain/operator cuts: ":native[i]?"Native: ":"",tail?tail:native[i]?"backend unavailable; inquire for details":"");}
            char visible[65536];printable(visible,sizeof visible,reply);mvprintw(i+2,0,"%c %s %.*s",i==selected?'>':' ',ids[i],COLS>24?COLS-24:1,visible);
        }
        mvprintw(count+3,0,"%.*s",COLS>1?COLS-1:1,detail);
        mvprintw(count+4,0,"%.*s",COLS>1?COLS-1:1,message);refresh();int key=getch();
        if(key=='q')break;
        if(key=='j'||key==KEY_DOWN)selected=(selected+1)%count;
        if(key=='k'||key==KEY_UP)selected=(selected+count-1)%count;
        if(key=='h'){tui_history(root,ids[selected],&history_dates,&history_times);continue;}
        if(key=='a'||key=='u'||key=='i'){
            char command[2048]="RESUME\n",value[513]="";int send=1;
            if(key!='u'){
                echo();timeout(-1);
                const char *prompt=key=='a'?"Type ABORT CLOSE to confirm: ":"Job token (empty = current status): ";
                mvprintw(count+6,0,"%s",prompt);clrtoeol();getnstr(value,512);
                if(key=='a'){
                    if(strcmp(value,"ABORT CLOSE"))send=0;
                    else {mvprintw(count+7,0,"Reason: ");clrtoeol();getnstr(value,512);snprintf(command,sizeof command,"ABORT CLOSE%s\t%s\n",native[selected]==1?" QUIET":"",value);if(native[selected]==1&&!tui_quiet(count+8))send=0;}
                }else snprintf(command,sizeof command,"INQUIRE\t%s\n",value);
                noecho();timeout(250);
            }
            if(send){
                if(request(root,ids[selected],command,reply,sizeof reply))snprintf(message,sizeof message,"request failed: %s",strerror(errno));
                else if(key=='i')tui_view(reply,"Host job inquiry");
                else printable(message,sizeof message,reply);
            }else strcpy(message,"ABORT CLOSE canceled");
        }
        if(key=='r'||key=='n'){
            char command[2048];snprintf(command,sizeof command,"RIP%s\n",native[selected]==1?" QUIET":"");
            if(key=='n'){
                char name[241]="",dir[1024]="";echo();timeout(-1);
                mvprintw(count+6,0,"Filename/template (- for default): ");clrtoeol();getnstr(name,240);
                mvprintw(count+7,0,"Relative directory (empty for default): ");clrtoeol();getnstr(dir,1023);
                noecho();timeout(250);snprintf(command,sizeof command,"RIP%s\t%s\t%s\n",native[selected]==1?" QUIET":"",*name?name:"-",dir);
            }
            if(native[selected]==1&&!tui_quiet(count+8)){strcpy(message,"Native finish canceled: quiet boundary not confirmed");continue;}
            if(request(root,ids[selected],command,reply,sizeof reply))snprintf(message,sizeof message,"request failed: %s",strerror(errno));else printable(message,sizeof message,reply);
        }
    }endwin();return 0;
}
static void usage(void) {
    fprintf(stderr,"lprip " VERSION "\nUsage:\n  lprip serve --root DIR [--printers LP01,LP02] [--native-source ABS --native-from beginning|end [--native-mode plain|normalized] [--quiet]]\n  lprip status --root DIR [--printer LP01]\n  lprip rip|finish|complete --root DIR [--printer LP01] [--quiet] [FILENAME [RELATIVE-DIRECTORY]]\n  lprip ABORT CLOSE --root DIR [--printer LP01] [--quiet] [REASON]\n  lprip resume --root DIR [--printer LP01]\n  lprip list --root DIR [--printer LP01] [AFTER-JOB-TOKEN]\n  lprip history --root DIR [--printer LP01] [--date-order desc|asc] [--time-order desc|asc] [CURSOR]\n  lprip inquire --root DIR [--printer LP01] [JOB-TOKEN]\n  lprip tui --root DIR [--printers LP01,LP02]\nNative ENV: LPRIP_LP01_NATIVE_SOURCE, LPRIP_LP01_NATIVE_FROM, LPRIP_LP01_NATIVE_MODE=plain|normalized.\nPlain is the default: passive column-1 framing and manual cuts, no QUIET gate.\nLegacy normalized mode retains per-disposition/start-at-end --quiet requirements.\nRoot must be private (mode 0700); host controls do not change guest status.\n");
}
int main(int argc,char **argv) {
    umask(0077);signal(SIGPIPE,SIG_IGN);signal(SIGTERM,stop_signal);signal(SIGINT,stop_signal);
    if(argc<2){usage();return 2;}if(!strcmp(argv[1],"--version")){puts(VERSION);return 0;}
    const char *root=getenv("LPRIP_ROOT"),*list=getenv("LPRIP_PRINTERS"),*id=getenv("LPRIP_DEFAULT_PRINTER");
    if(!list||!*list)list="LP01";
    if(!id||!*id)id="LP01";
    lp_native_config native={.source=getenv("LPRIP_LP01_NATIVE_SOURCE"),.from=getenv("LPRIP_LP01_NATIVE_FROM"),.mode=getenv("LPRIP_LP01_NATIVE_MODE"),.quiet=0};
    if(!native.mode||!*native.mode)native.mode="plain";
    const char *q=getenv("LPRIP_LP01_NATIVE_QUIET");
    if(q&&*q&&strcmp(q,"0")&&strcmp(q,"1")){fprintf(stderr,"LPRIP_LP01_NATIVE_QUIET must be 0 or 1\n");return 2;}
    native.quiet=q&&!strcmp(q,"1");
    const char *pos[2]={NULL,NULL};int positions=0,quiet=0,native_options=0;
    int history_dates=1,history_times=1,history_options=0;
    for(int i=2;i<argc;i++){
        if(!strcmp(argv[i],"--root")&&i+1<argc)root=argv[++i];
        else if(!strcmp(argv[i],"--printers")&&i+1<argc)list=argv[++i];
        else if(!strcmp(argv[i],"--printer")&&i+1<argc)id=argv[++i];
        else if(!strcmp(argv[i],"--native-source")&&i+1<argc){native.source=argv[++i];native_options=1;}
        else if(!strcmp(argv[i],"--native-from")&&i+1<argc){native.from=argv[++i];native_options=1;}
        else if(!strcmp(argv[i],"--native-mode")&&i+1<argc){native.mode=argv[++i];native_options=1;}
        else if(!strcmp(argv[i],"--date-order")&&i+1<argc){history_dates=order_desc(argv[++i]);history_options=1;}
        else if(!strcmp(argv[i],"--time-order")&&i+1<argc){history_times=order_desc(argv[++i]);history_options=1;}
        else if(!strcmp(argv[i],"--quiet"))quiet=1;
        else if(!strncmp(argv[i],"--",2)){usage();return 2;}
        else if(positions<2)pos[positions++]=argv[i];else{usage();return 2;}
    }
    if(!root||!*root||!printer_id(id)){usage();return 2;}
    if(history_dates<0||history_times<0||(history_options&&strcasecmp(argv[1],"history"))){fprintf(stderr,"history ordering must be asc|desc and is history-only\n");return 2;}
    if(native_options&&strcmp(argv[1],"serve")){fprintf(stderr,"native source/from/mode options are serve-only\n");return 2;}
    char ids[MAXLP][17];int count=ids_parse(list,ids);if(count<0){fprintf(stderr,"invalid/duplicate printer IDs\n");return 2;}
    if(!strcmp(argv[1],"serve")){
        char absolute[PATH_MAX];int r=root_open(root,absolute);if(r<0)die("private root");
        char endpoint[108];if(socket_path(endpoint,absolute,ids[0]))die("Unix socket root path too long");
        if(positions){close(r);usage();return 2;}
        native.quiet=native.quiet||quiet;
        int result=lp_service_run(r,absolute,ids,count,&native,worker_run,&stopping);
        close(r);return result;
    }
    if(!strcasecmp(argv[1],"tui"))return tui(root,ids,count);
    char command[2048],reply[65536];
    for(int i=0;i<positions;i++)if(strchr(pos[i],'\t')||strchr(pos[i],'\n')||strchr(pos[i],'\r')){fprintf(stderr,"control characters in argument\n");return 2;}
    if(!strcasecmp(argv[1],"status")&&!positions)strcpy(command,"STATUS\n");
    else if(!strcasecmp(argv[1],"rip")||!strcasecmp(argv[1],"finish")||!strcasecmp(argv[1],"complete")){
        if(format(command,sizeof command,"RIP%s\t%s\t%s\n",quiet?" QUIET":"",positions?pos[0]:"",positions>1?pos[1]:""))return 2;
    }else if(!strcasecmp(argv[1],"abort")&&positions>=1&&!strcasecmp(pos[0],"close")){
        if(positions>1&&strlen(pos[1])>512){fprintf(stderr,"reason exceeds 512 bytes\n");return 2;}
        if(format(command,sizeof command,"ABORT CLOSE%s\t%s\n",quiet?" QUIET":"",positions>1?pos[1]:""))return 2;
    }else if(!strcasecmp(argv[1],"resume")&&!positions)strcpy(command,"RESUME\n");
    else if(!strcasecmp(argv[1],"history")&&positions<2){
        if(format(command,sizeof command,"HISTORY\t%s\t%s\t%s\n",history_dates?"DESC":"ASC",history_times?"DESC":"ASC",positions?pos[0]:""))return 2;
    }
    else if((!strcasecmp(argv[1],"list")||!strcasecmp(argv[1],"inquire"))&&positions<2){
        if(format(command,sizeof command,"%s\t%s\n",!strcasecmp(argv[1],"list")?"LIST":"INQUIRE",positions?pos[0]:""))return 2;
    }else{usage();return 2;}
    if(request(root,id,command,reply,sizeof reply))die("control request");
    fputs(reply,stdout);return strstr(reply,"\"status\":\"ERROR\"")||strstr(reply,"\"status\":\"FAULT\"")?1:0;
}
