/* lprip: independent offline-first C prototype, December 2026.
 * Project direction: Frederico Carlos Wilhelms.
 * Assistance: Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
 * remote headless Linux. No prt1403/TI/IBM/Burroughs code copied.
 * See README.md for scope, assumptions, source credits and protocol. */
#include "protocol.h"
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
#include <stdarg.h>
#include <ctype.h>
#include <time.h>
#include <limits.h>
#include <ncurses.h>
#include <openssl/evp.h>

#define VERSION "0.1.0-offline"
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
    int rootfd,runfd,spoolfd,journal,body,listener,fifo,lockfd;
    uint64_t captured,start,sequence,published,reports;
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
    if(!bad&&dprintf(fds[6],"{\"schema\":\"lprip/1\",\"transaction\":\"%s\",\"printer\":\"%s\",\"epoch\":\"%s\",\"sequence\":%" PRIu64 ",\"filename\":%s,\"directory\":%s,\"description\":%s,\"format\":\"%s\",\"boundary\":\"%s\",\"application_exit\":null,\"wire_start\":%" PRIu64 ",\"wire_end\":%" PRIu64 ",\"wire_bytes\":%" PRIu64 ",\"body_bytes\":%jd,\"wire_sha256\":\"%s\",\"body_sha256\":\"%s\",\"report_sha256\":\"%s\",\"host_start\":\"%s\",\"host_seal\":\"%s\",\"implementation\":\"%s\"}\n",tx,w->id,w->epoch,seq,qname,qdir,qdesc,mode,boundary,w->start,end,end-w->start,(intmax_t)body_size,wire_hash,body_hash,report_hash,w->started,ended,VERSION)<0)bad=1;
    if(!bad&&dprintf(fds[7],"%s\n",tx)<0)bad=1;
    for(size_t i=0;i<8;i++)if(fds[i]>=0&&fsync(fds[i]))bad=1;
    if(!bad&&fsync(transaction))bad=1;
    /* Publish immutable artifacts without replacement. READY is last.
     * Multi-file publication is NOT collectively atomic. */
    for(size_t i=0;i<8&&!bad;i++){
        char public_name[256];if(format(public_name,sizeof public_name,"%s%s",name,suffixes[i])||linkat(transaction,artifacts[i],destination,public_name,0))bad=1;
    }
    if(!bad&&(fsync(destination)||number_save(w->spoolfd,"boundary",end)))bad=1;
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
    if(cc==11&&write_all(w->body,"\f",1))return -1;
    return write_all(w->body,data,n)||write_all(w->body,"\n",1)?-1:0;
}
static int end_cb(void *ctx,uint64_t end) {return seal(ctx,end,NULL,NULL,1);}
static void status(worker *w,char *out,size_t n) {
    char fault[1024];json_string(fault,sizeof fault,w->fault);
    snprintf(out,n,"{\"status\":\"%s\",\"printer\":\"%s\",\"captured\":%" PRIu64 ",\"parsed\":%" PRIu64 ",\"published\":%" PRIu64 ",\"partial_record_bytes\":%zu,\"reports_this_session\":%" PRIu64 ",\"fault\":%s}\n",*w->fault?"FAULT":"READY",w->id,w->captured,w->parser.offset,w->published,w->parser.length,w->reports,fault);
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
        if(!strcmp(b,"STATUS"))status(w,reply,sizeof reply);
        else if(!strncmp(b,"RIP",3)&&(b[3]==0||b[3]=='\t')){
            char *name=NULL,*dir=NULL;if(b[3]){name=b+4;dir=strchr(name,'\t');if(dir)*dir++=0;}
            if(*w->fault)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"PRINTER_FAULT\"}\n");
            else if(w->parser.length)strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"INCOMPLETE_RECORD\"}\n");
            else if(seal(w,w->parser.offset,name,dir,0)){
                /* A publication error can leave an intent/artifact set.
                 * Stop this LP rather than claim it can safely continue. */
                snprintf(w->fault,sizeof w->fault,"publication: %s",strerror(errno));
                strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"PUBLICATION_STOPPED_RAW_RETAINED\"}\n");
            } else strcpy(reply,w->receipt);
        }else strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"UNKNOWN_COMMAND\"}\n");
    }
    (void)write_all(fd,reply,strlen(reply));close(fd);
}
static int socket_path(char out[108],const char *root,const char *id) {return format(out,108,"%s/.run/%s.sock",root,id);}
static void worker_run(int rootfd,const char *root,const char *id) {
    worker w;memset(&w,0,sizeof w);w.rootfd=rootfd;strcpy(w.root,root);strcpy(w.id,id);
    if(identifier(w.epoch))die("random epoch");
    char path[128];snprintf(path,sizeof path,".spool/%s",id);
    w.spoolfd=tree(rootfd,path);w.runfd=tree(rootfd,".run");if(w.spoolfd<0||w.runfd<0)die("create private directories");
    w.lockfd=openat(w.spoolfd,"lock",O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(w.lockfd<0||flock(w.lockfd,LOCK_EX|LOCK_NB))die("printer already owned");
    w.journal=openat(w.spoolfd,"journal.bin",O_RDWR|O_CREAT|O_APPEND|O_NOFOLLOW|O_CLOEXEC,0600);if(w.journal<0)die("journal open");
    off_t size=lseek(w.journal,0,SEEK_END);if(size<0||number_load(w.spoolfd,"boundary",0,&w.start)||number_load(w.spoolfd,"next-sequence",1,&w.sequence))die("persistent state");
    if((uint64_t)size!=w.start){errno=EIO;die("%s: RECOVERY_REQUIRED: raw tail retained; automatic crash reconciliation is not implemented",id);}
    w.captured=w.published=w.start;
    w.body=openat(w.spoolfd,"active.body",O_RDWR|O_CREAT|O_TRUNC|O_NOFOLLOW|O_CLOEXEC,0600);if(w.body<0)die("derived body open");
    lp_parser_init(&w.parser,RECORD_LIMIT,w.start,record_cb,end_cb,&w);
    char endpoint[108],fifo_name[64];if(socket_path(endpoint,root,id))die("Unix socket path exceeds 107 bytes");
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
        struct pollfd p[2]={{.fd=*w.fault?-1:w.fifo,.events=POLLIN},{.fd=w.listener,.events=POLLIN}};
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
    struct timeval tv={.tv_sec=3};setsockopt(f,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(f,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    struct sockaddr_un a;memset(&a,0,sizeof a);a.sun_family=AF_UNIX;strcpy(a.sun_path,path);
    if(connect(f,(struct sockaddr *)&a,sizeof a)||write_all(f,command,strlen(command))){close(f);return -1;}
    shutdown(f,SHUT_WR);size_t n=0;
    while(n+1<cap){ssize_t r=read(f,reply+n,cap-n-1);if(r<0&&errno==EINTR)continue;if(r<0){close(f);return -1;}if(!r)break;n+=(size_t)r;}
    close(f);reply[n]=0;return n?0:-1;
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
static int tui(const char *root,char ids[MAXLP][17],int count) {
    if(!isatty(STDIN_FILENO)||!isatty(STDOUT_FILENO)){fprintf(stderr,"ncurses TUI requires a terminal\n");return 2;}
    if(!initscr())return 1;
    cbreak();noecho();keypad(stdscr,TRUE);timeout(250);
    int selected=0;char message[8192]="",reply[8192];
    while(!stopping){erase();mvprintw(0,0,"lprip %s | j/k select | r RIP defaults | n RIP name/path | q exit",VERSION);
        for(int i=0;i<count;i++){
            if(request(root,ids[i],"STATUS\n",reply,sizeof reply))snprintf(reply,sizeof reply,"unavailable: %s",strerror(errno));
            char visible[8192];printable(visible,sizeof visible,reply);mvprintw(i+2,0,"%c %s %.*s",i==selected?'>':' ',ids[i],COLS>24?COLS-24:1,visible);
        }
        mvprintw(count+4,0,"%.*s",COLS>1?COLS-1:1,message);refresh();int key=getch();
        if(key=='q')break;
        if(key=='j'||key==KEY_DOWN)selected=(selected+1)%count;
        if(key=='k'||key==KEY_UP)selected=(selected+count-1)%count;
        if(key=='r'||key=='n'){
            char command[2048]="RIP\n";
            if(key=='n'){
                char name[241]="",dir[1024]="";echo();timeout(-1);
                mvprintw(count+6,0,"Filename/template (- for default): ");clrtoeol();getnstr(name,240);
                mvprintw(count+7,0,"Relative directory (empty for default): ");clrtoeol();getnstr(dir,1023);
                noecho();timeout(250);snprintf(command,sizeof command,"RIP\t%s\t%s\n",*name?name:"-",dir);
            }
            if(request(root,ids[selected],command,reply,sizeof reply))snprintf(message,sizeof message,"request failed: %s",strerror(errno));else printable(message,sizeof message,reply);
        }
    }endwin();return 0;
}
static void usage(void) {
    fprintf(stderr,"lprip " VERSION "\nUsage:\n  lprip serve --root DIR [--printers LP01,LP02]\n  lprip status --root DIR [--printer LP01]\n  lprip rip --root DIR [--printer LP01] [FILENAME [RELATIVE-DIRECTORY]]\n  lprip tui --root DIR [--printers LP01,LP02]\nRoot must be private (mode 0700); no SIM990 configuration is changed.\n");
}
int main(int argc,char **argv) {
    umask(0077);signal(SIGPIPE,SIG_IGN);signal(SIGTERM,stop_signal);signal(SIGINT,stop_signal);
    if(argc<2){usage();return 2;}if(!strcmp(argv[1],"--version")){puts(VERSION);return 0;}
    const char *root=getenv("LPRIP_ROOT"),*list=getenv("LPRIP_PRINTERS"),*id=getenv("LPRIP_DEFAULT_PRINTER");
    if(!list||!*list)list="LP01";
    if(!id||!*id)id="LP01";
    const char *pos[2]={NULL,NULL};int positions=0;
    for(int i=2;i<argc;i++){
        if(!strcmp(argv[i],"--root")&&i+1<argc)root=argv[++i];
        else if(!strcmp(argv[i],"--printers")&&i+1<argc)list=argv[++i];
        else if(!strcmp(argv[i],"--printer")&&i+1<argc)id=argv[++i];
        else if(positions<2)pos[positions++]=argv[i];else{usage();return 2;}
    }
    if(!root||!*root||!printer_id(id)){usage();return 2;}
    char ids[MAXLP][17];int count=ids_parse(list,ids);if(count<0){fprintf(stderr,"invalid/duplicate printer IDs\n");return 2;}
    if(!strcmp(argv[1],"serve")){
        char absolute[PATH_MAX];int r=root_open(root,absolute);if(r<0)die("private root");
        char endpoint[108];if(socket_path(endpoint,absolute,ids[0]))die("Unix socket root path too long");
        pid_t children[MAXLP]={0};int active=0;
        for(int i=0;i<count;i++){
            pid_t child=fork();if(child<0){stopping=1;break;}if(!child)worker_run(r,absolute,ids[i]);children[active++]=child;
        }
        int failed=0;
        while(active&&!stopping){
            for(int i=0;i<count;i++)if(children[i]>0){int status_code;pid_t result=waitpid(children[i],&status_code,WNOHANG);
                if(result>0){children[i]=0;active--;failed=1;stopping=1;}}
            if(!stopping){struct timespec delay={.tv_nsec=100000000};nanosleep(&delay,NULL);}
        }
        for(int i=0;i<count;i++)if(children[i]>0)kill(children[i],SIGTERM);
        for(int i=0;i<count;i++)if(children[i]>0)while(waitpid(children[i],NULL,0)<0&&errno==EINTR){}
        close(r);return failed?1:0;
    }
    if(!strcmp(argv[1],"tui"))return tui(root,ids,count);
    char command[2048],reply[8192];
    if(!strcmp(argv[1],"status"))strcpy(command,"STATUS\n");
    else if(!strcmp(argv[1],"rip")){
        for(int i=0;i<positions;i++)if(strchr(pos[i],'\t')||strchr(pos[i],'\n')||strchr(pos[i],'\r')){fprintf(stderr,"control characters in argument\n");return 2;}
        if(format(command,sizeof command,"RIP\t%s\t%s\n",positions?pos[0]:"",positions>1?pos[1]:""))return 2;
    }else{usage();return 2;}
    if(request(root,id,command,reply,sizeof reply))die("control request");
    fputs(reply,stdout);return strstr(reply,"\"ERROR\"")?1:0;
}
