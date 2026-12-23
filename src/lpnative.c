/* Read-only native regular-file sidecar. No guest changes, EOF job heuristic,
 * replay/reconciliation, source writes, rotation following or automatic RIP.
 * Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu,
 * GPT-6.1 Sol, remote headless Linux. See deployment/NATIVE.md. */
#include "native.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/file.h>
#include <sys/random.h>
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
#include <stdarg.h>
#include <limits.h>
#include <time.h>
#include <openssl/evp.h>
#define LINE_LIMIT (1024u*1024u-1)
#define WIRE_LIMIT (3u*1024u*1024u)
#define REPLY_LIMIT 65536
static volatile sig_atomic_t stopping;
static void stop_signal(int sig) {(void)sig;stopping=1;}
static void die(const char *s) {perror(s);exit(1);}
static int fmt(char *b,size_t cap,const char *f,...) {
    va_list a;va_start(a,f);int n=vsnprintf(b,cap,f,a);va_end(a);
    if(n<0||(size_t)n>=cap){errno=ENAMETOOLONG;return -1;}return 0;
}
static int putall(int fd,const void *data,size_t n) {
    const unsigned char *p=data;
    while(n){ssize_t r=write(fd,p,n);if(r<0&&errno==EINTR)continue;if(r<=0)return -1;p+=r;n-=(size_t)r;}return 0;
}
static int quote(char *out,size_t cap,const char *s) {
    size_t n=0;if(cap<3)return -1;out[n++]='"';
    for(const unsigned char *p=(const unsigned char *)s;*p;p++){
        if(*p=='"'||*p=='\\'){if(n+2>=cap)return -1;out[n++]='\\';out[n++]=(char)*p;}
        else if(*p<32||*p>126){if(n+6>=cap)return -1;snprintf(out+n,7,"\\u%04x",*p);n+=6;}
        else {if(n+1>=cap)return -1;out[n++]=(char)*p;}
    }
    if(n+2>cap)return -1;
    out[n++]='"';out[n]=0;return 0;
}
static int private_dir(int fd) {
    struct stat s;return fstat(fd,&s)||!S_ISDIR(s.st_mode)||s.st_uid!=getuid()||(s.st_mode&0777)!=0700?-1:0;
}
static int child_dir(int parent,const char *name) {
    if(mkdirat(parent,name,0700)&&errno!=EEXIST)return -1;
    int fd=openat(parent,name,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd>=0&&private_dir(fd)){close(fd);errno=EPERM;return -1;}return fd;
}
static int endpoint(char *out,size_t cap,const char *root,int native,int managed) {
    return fmt(out,cap,"%s/.run/%s",root,managed?(native?"adapter-LP01.sock":"collector-LP01.sock"):(native?"native-LP01.sock":"LP01.sock"));
}
static int request(const char *path,const char *command,char *reply,size_t cap,int timeout) {
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
    struct timeval tv={.tv_sec=timeout};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    struct sockaddr_un a;memset(&a,0,sizeof a);a.sun_family=AF_UNIX;
    if(strlen(path)>=sizeof a.sun_path){close(fd);errno=ENAMETOOLONG;return -1;}strcpy(a.sun_path,path);
    if(connect(fd,(struct sockaddr *)&a,sizeof a)){close(fd);return -1;}
    struct ucred peer;socklen_t size=sizeof peer;
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size)||peer.uid!=getuid()){close(fd);errno=EPERM;return -1;}
    if(putall(fd,command,strlen(command))||shutdown(fd,SHUT_WR)){close(fd);return -1;}
    size_t used=0;
    for(;;){if(used+1==cap){close(fd);errno=EMSGSIZE;return -1;}
        ssize_t n=read(fd,reply+used,cap-used-1);if(n<0&&errno==EINTR)continue;
        if(n<0){close(fd);return -1;}if(!n)break;used+=(size_t)n;
    }
    close(fd);reply[used]=0;return used?0:-1;
}
static int number(const char *json,const char *key,uint64_t *value) {
    char needle[80];if(fmt(needle,sizeof needle,"\"%s\":",key))return -1;
    const char *p=strstr(json,needle);if(!p)return -1;p+=strlen(needle);
    if(*p<'0'||*p>'9')return -1;
    char *end;errno=0;unsigned long long n=strtoull(p,&end,10);
    if(errno||(*end!=','&&*end!='}'))return -1;
    *value=(uint64_t)n;return 0;
}
static int64_t milliseconds(void) {struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
typedef struct {
    int rootfd,source,raw,intent,events,fifo,listener,lock,sessionfd,noatime,managed,held,plain,framed_eoj;
    char root[PATH_MAX],path[PATH_MAX],session[33],archive[PATH_MAX],control[108],collector[108],fault[160];
    dev_t device;ino_t inode;
    uint64_t start,offset,last_cut,base,expected_closed,sent,intended,cuts,aborts;
    unsigned char *pending;size_t length,capacity;
    EVP_MD_CTX *hash;
    ln_parser parser;
} sidecar;
static int snapshot(sidecar *s,char *out,size_t cap,const char *state,const char *receipt) {
    if(cap<128)return -1;
    strcpy(out,"{\"status\":\"ERROR\",\"error\":\"SNAPSHOT_FAILED\"}\n");
    EVP_MD_CTX *copy=EVP_MD_CTX_new();unsigned char bytes[EVP_MAX_MD_SIZE];unsigned int count=0;char hash[65];
    if(!copy)return -1;
    int ok=EVP_MD_CTX_copy_ex(copy,s->hash)==1&&EVP_DigestFinal_ex(copy,bytes,&count)==1;EVP_MD_CTX_free(copy);
    if(!ok||count!=32)return -1;
    for(size_t i=0;i<32;i++)snprintf(hash+2*i,3,"%02x",bytes[i]);
    char path[PATH_MAX*6+3],archive[PATH_MAX*6+3],fault[1024];
    if(quote(path,sizeof path,s->path)||quote(archive,sizeof archive,s->archive)||quote(fault,sizeof fault,s->fault))return -1;
    return fmt(out,cap,"{\"schema\":\"lprip/native-sidecar/1\",\"managed\":%s,\"native_mode\":\"%s\",\"controls_interpreted\":%s,\"held\":%s,\"aborts\":%" PRIu64 ",\"status\":\"%s\",\"session\":\"%s\",\"printer\":\"LP01\",\"source\":%s,\"source_device\":%ju,\"source_inode\":%ju,\"source_noatime\":%s,\"native_capture_start\":%" PRIu64 ",\"native_captured_through\":%" PRIu64 ",\"native_prefix_sha256\":\"%s\",\"report_source_start\":%" PRIu64 ",\"archive\":%s,\"wire_intent_bytes\":%" PRIu64 ",\"wire_accepted_by_fifo\":%" PRIu64 ",\"wire_buffered_bytes\":%zu,\"pending_native_bytes\":%zu,\"pending_cr\":%s,\"pending_page\":%s,\"folded_cr\":%" PRIu64 ",\"inserted_lf\":%" PRIu64 ",\"pages\":%" PRIu64 ",\"cuts\":%" PRIu64 ",\"fault\":%s,\"guest_status_changed\":false,\"application_exit\":null,\"collector_receipt\":%s}\n",s->managed?"true":"false",s->framed_eoj?"framed-eoj":s->plain?"plain":"normalized",s->plain?"false":"true",s->held?"true":"false",s->aborts,state,s->session,path,(uintmax_t)s->device,(uintmax_t)s->inode,s->noatime?"true":"false",s->start,s->offset,hash,s->last_cut,archive,s->intended,s->sent,s->length,s->parser.length,s->parser.cr?"true":"false",s->parser.page?"true":"false",s->parser.folded_cr,s->parser.inserted_lf,s->parser.pages,s->cuts,fault,receipt?receipt:"null");
}
static int event(sidecar *s,const char *state,const char *receipt) {
    char buffer[REPLY_LIMIT],metadata[128];
    if(snapshot(s,buffer,sizeof buffer,state,receipt)||fmt(metadata,sizeof metadata,"{\"host_uid\":%ju,\"host_unix_seconds\":%jd,",(uintmax_t)getuid(),(intmax_t)time(NULL)))return -1;
    return putall(s->events,metadata,strlen(metadata))||putall(s->events,buffer+1,strlen(buffer)-1)||fdatasync(s->events)?-1:0;
}
static void fault(sidecar *s,const char *reason) {
    if(!*s->fault){snprintf(s->fault,sizeof s->fault,"%s",reason);if(event(s,"FAULT",NULL))fprintf(stderr,"sidecar: fault event could not be synced\n");}
}
static int source_state(sidecar *s,struct stat *current) {
    struct stat path;
    if(fstat(s->source,current)||lstat(s->path,&path)){fault(s,"SOURCE_PATH_UNAVAILABLE");return -1;}
    if(!S_ISREG(path.st_mode)||path.st_dev!=s->device||path.st_ino!=s->inode||current->st_dev!=s->device||current->st_ino!=s->inode){fault(s,"SOURCE_IDENTITY_CHANGED_NO_FOLLOW");return -1;}
    if(current->st_size<0||(uint64_t)current->st_size<s->offset){fault(s,"SOURCE_SIZE_REGRESSED_NO_REPLAY");return -1;}return 0;
}
static int queue_record(void *context,unsigned char cc,const unsigned char *data,size_t n) {
    sidecar *s=context;size_t needed=s->length+n+2;
    if(needed>WIRE_LIMIT){errno=EOVERFLOW;return -1;}
    if(needed>s->capacity){size_t cap=needed*2;if(cap>WIRE_LIMIT)cap=WIRE_LIMIT;
        void *p=realloc(s->pending,cap);if(!p)return -1;s->pending=p;s->capacity=cap;}
    s->pending[s->length++]=cc;if(n)memcpy(s->pending+s->length,data,n);s->length+=n;s->pending[s->length++]='\n';return 0;
}
static int queue_eoj_close(void *context,const unsigned char *close_bytes,size_t close_len) {
    (void)close_bytes;(void)close_len;
    sidecar *s=context;size_t needed=s->length+7;
    if(needed>WIRE_LIMIT){errno=EOVERFLOW;return -1;}
    if(needed>s->capacity){size_t cap=needed*2;if(cap>WIRE_LIMIT)cap=WIRE_LIMIT;
        void *p=realloc(s->pending,cap);if(!p)return -1;s->pending=p;s->capacity=cap;}
    static const unsigned char end_rec[7]={12,12,12,12,12,12,'\n'};
    memcpy(s->pending+s->length,end_rec,7);s->length+=7;s->cuts++;s->last_cut=s->offset;return 0;
}
static int flush_wire(sidecar *s) {
    if(s->intended>UINT64_MAX-s->length){fault(s,"WIRE_INTENT_OFFSET_OVERFLOW");return -1;}
    size_t at=0;
    while(at<s->length){ssize_t n=write(s->intent,s->pending+at,s->length-at);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){fault(s,"WIRE_INTENT_WRITE_FAILED");return -1;}
        at+=(size_t)n;s->intended+=(uint64_t)n;
    }
    if(s->length&&fdatasync(s->intent)){fault(s,"WIRE_INTENT_SYNC_FAILED");return -1;}
    if(s->sent>UINT64_MAX-s->length||s->base>UINT64_MAX-s->sent-s->length){fault(s,"WIRE_OFFSET_OVERFLOW");return -1;}
    at=0;int64_t deadline=milliseconds()+3000;
    while(at<s->length){ssize_t n=write(s->fifo,s->pending+at,s->length-at);
        if(n>0){at+=(size_t)n;s->sent+=(uint64_t)n;continue;}
        if(n<0&&errno==EINTR)continue;
        if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)&&milliseconds()<deadline&&!stopping){struct pollfd p={.fd=s->fifo,.events=POLLOUT};poll(&p,1,50);continue;}
        fault(s,"FIFO_DELIVERY_UNCERTAIN_NO_REPLAY");return -1;
    }
    s->length=0;return 0;
}
static int collector_state(sidecar *s,int initial,int *caught) {
    char reply[16384];uint64_t captured,closed;
    if(request(s->collector,"STATUS\n",reply,sizeof reply,3)){if(!initial)fault(s,"COLLECTOR_UNAVAILABLE_NO_RECONNECT");return -1;}
    if(!strstr(reply,s->held?"\"status\":\"HELD\"":"\"status\":\"READY\"")||number(reply,"captured",&captured)||number(reply,"closed_through",&closed)){if(!initial)fault(s,"COLLECTOR_NOT_READY");return -1;}
    if(initial&&s->plain&&!strstr(reply,"\"wire_protocol\":\"native-plain/1\""))return -1;
    if(initial&&s->framed_eoj&&!strstr(reply,"\"wire_protocol\":\"lp01-framed-eoj/1\""))return -1;
    if(initial){uint64_t partial;if(number(reply,"partial_record_bytes",&partial)||partial||captured!=closed||!strstr(reply,"\"input_pending\":false"))return -1;s->base=captured;s->expected_closed=closed;}
    else if((!s->framed_eoj&&closed!=s->expected_closed)||(s->framed_eoj&&closed<s->expected_closed)||captured<s->base||captured>s->base+s->sent){fault(s,"COLLECTOR_CHANGED_OR_FOREIGN_PRODUCER");return -1;}
    if(s->framed_eoj&&closed>s->expected_closed)s->expected_closed=closed;
    if(caught)*caught=captured==s->base+s->sent&&strstr(reply,"\"partial_record_bytes\":0")!=NULL;
    return 0;
}
static int capture(sidecar *s) {
    struct stat info;if(source_state(s,&info))return -1;
    if((uint64_t)info.st_size==s->offset)return 0;
    unsigned char data[65536];uint64_t remaining=(uint64_t)info.st_size-s->offset;
    size_t want=remaining>sizeof data?sizeof data:(size_t)remaining;
    ssize_t n=pread(s->source,data,want,(off_t)s->offset);
    if(n<0&&errno==EINTR)return 0;
    if(n<=0){fault(s,"SOURCE_READ_FAILED");return -1;}
    size_t at=0;
    while(at<(size_t)n){ssize_t r=write(s->raw,data+at,(size_t)n-at);
        if(r<0&&errno==EINTR)continue;
        if(r<=0){fault(s,"NATIVE_ARCHIVE_WRITE_FAILED");return -1;}
        if(EVP_DigestUpdate(s->hash,data+at,(size_t)r)!=1){fault(s,"NATIVE_HASH_FAILED");return -1;}
        s->offset+=(uint64_t)r;at+=(size_t)r;
    }
    if(fdatasync(s->raw)){fault(s,"NATIVE_ARCHIVE_SYNC_FAILED");return -1;}
    if(ln_feed(&s->parser,data,(size_t)n)){fault(s,s->parser.error);return -1;}
    if(flush_wire(s))return -1;
    if(event(s,"CAPTURED",NULL)){fault(s,"EVENT_SYNC_FAILED");return -1;}return 1;
}
static void dispose(sidecar *s,const char *args,char *reply,size_t cap,int aborting) {
    struct stat info;
    if(*s->fault){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"SIDECAR_FAULT\"}\n");return;}
    if(s->held){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"PRINTER_HELD_RESUME_REQUIRED\"}\n");return;}
    if(aborting&&args&&strlen(args)>512){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"REASON_TOO_LONG\"}\n");return;}
    if(source_state(s,&info)){snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(!s->plain&&(uint64_t)info.st_size!=s->offset){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"SOURCE_NOT_CAUGHT_UP\"}\n");return;}
    if(!aborting&&s->offset==s->last_cut&&s->sent==s->expected_closed-s->base){snprintf(reply,cap,"{\"status\":\"NO_DATA\"}\n");return;}
    if(ln_flush(&s->parser)||flush_wire(s)){if(!*s->fault)fault(s,"SNAPSHOT_FLUSH_FAILED");snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(source_state(s,&info)){snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(!s->plain&&(uint64_t)info.st_size!=s->offset){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"SOURCE_NOT_QUIET_RETRY_AFTER_QUIESCING\"}\n");return;}
    int caught=0;int64_t deadline=milliseconds()+8000;
    while(!caught&&!stopping&&milliseconds()<deadline){
        if(collector_state(s,0,&caught))break;
        if(!caught)poll(NULL,0,20);
    }
    if(!caught){if(!*s->fault)fault(s,"COLLECTOR_FENCE_TIMEOUT");snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(source_state(s,&info)){snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(!s->plain&&(uint64_t)info.st_size!=s->offset){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"SOURCE_NOT_QUIET_RETRY_AFTER_QUIESCING\"}\n");return;}
    char command[2048],receipt[16384];
    if(fmt(command,sizeof command,"%s%s%s\n",aborting?"ABORT CLOSE":"RIP",args&&*args?"\t":"",args?args:"")){fault(s,"BAD_FINISH_ARGUMENTS");snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(request(s->collector,command,receipt,sizeof receipt,3)){fault(s,"DISPOSITION_RESULT_UNCERTAIN_INQUIRE_DO_NOT_RETRY");snapshot(s,reply,cap,"FAULT",NULL);return;}
    receipt[strcspn(receipt,"\r\n")]=0;
    uint64_t end;
    if(!strstr(receipt,aborting?"\"status\":\"ABORTED\"":"\"status\":\"PUBLISHED\"")||number(receipt,aborting?"closed_through":"wire_end",&end)||end!=s->base+s->sent){fault(s,"DISPOSITION_NOT_CONFIRMED_INQUIRE");snapshot(s,reply,cap,"FAULT",receipt);return;}
    const char *state=aborting?"ABORTED":"PUBLISHED";
    if(aborting){s->aborts++;s->held=1;}else s->cuts++;
    s->expected_closed=end;
    if(event(s,state,receipt)){fault(s,"PUBLICATION_RECEIPT_LOG_UNCERTAIN");snapshot(s,reply,cap,"FAULT",receipt);return;}
    snapshot(s,reply,cap,state,receipt);s->last_cut=s->offset;
}
static void resume(sidecar *s,char *reply,size_t cap) {
    struct stat info;
    if(*s->fault){snprintf(reply,cap,"{\"status\":\"ERROR\",\"error\":\"SIDECAR_FAULT\"}\n");return;}
    if(source_state(s,&info)||collector_state(s,0,NULL)){snapshot(s,reply,cap,"FAULT",NULL);return;}
    if(s->held){
        char receipt[16384];
        if(request(s->collector,"RESUME\n",receipt,sizeof receipt,3)||!strstr(receipt,"\"status\":\"READY\"")){
            fault(s,"RESUME_NOT_CONFIRMED_INQUIRE");snapshot(s,reply,cap,"FAULT",NULL);return;
        }
        s->held=0;
        if(event(s,"RESUMED",receipt)){fault(s,"RESUME_EVENT_SYNC_FAILED");snapshot(s,reply,cap,"FAULT",receipt);return;}
        snapshot(s,reply,cap,"FOLLOWING",receipt);
    }else snapshot(s,reply,cap,"FOLLOWING",NULL);
}
static void serve_client(sidecar *s,int fd) {
    struct timeval tv={.tv_sec=3};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    char command[2048],reply[REPLY_LIMIT];size_t used=0;int complete=0;
    while(used+1<sizeof command){ssize_t n=read(fd,command+used,sizeof command-used-1);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        used+=(size_t)n;
        if(memchr(command,'\n',used)){complete=1;break;}
    }
    command[used]=0;
    if(!complete||memchr(command,0,used))strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"BAD_REQUEST\"}\n");
    else {char *end=strchr(command,'\n');*end=0;char *args=strchr(command,'\t');if(args)*args++=0;
        if(!strcmp(command,"STATUS")){if(snapshot(s,reply,sizeof reply,*s->fault?"FAULT":s->held?"HELD":"FOLLOWING",NULL))strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"STATUS_FAILED\"}\n");}
        else if(!strcmp(command,"FINISH")||!strcmp(command,"FINISH QUIET")){
            if(!s->plain&&!strcmp(command,"FINISH"))strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"NORMALIZED_MODE_REQUIRES_QUIET\"}\n");
            else dispose(s,args,reply,sizeof reply,0);
        }
        else if(!strcmp(command,"ABORT CLOSE")||!strcmp(command,"ABORT CLOSE QUIET")){
            if(!s->plain&&!strcmp(command,"ABORT CLOSE"))strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"NORMALIZED_MODE_REQUIRES_QUIET\"}\n");
            else dispose(s,args,reply,sizeof reply,1);
        }
        else if(!strcmp(command,"RESUME"))resume(s,reply,sizeof reply);
        else if(!strcmp(command,"STOP")){stopping=1;strcpy(reply,"{\"status\":\"STOPPING\",\"report_closed\":false}\n");}
        else strcpy(reply,"{\"status\":\"ERROR\",\"error\":\"UNKNOWN_COMMAND\"}\n");
    }
    putall(fd,reply,strlen(reply));close(fd);
}
static int new_file(int dir,const char *name) {return openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);}
static int run(const char *root,const char *source,const char *from,int quiet,int managed,const char *mode) {
    sidecar s;memset(&s,0,sizeof s);s.managed=managed;s.plain=!strcmp(mode,"plain");s.framed_eoj=!strcmp(mode,"framed-eoj");
    if((!s.plain&&!s.framed_eoj&&strcmp(mode,"normalized"))||((s.plain||s.framed_eoj)&&!managed)){
        fprintf(stderr,"mode must be normalized, or plain|framed-eoj managed by lprip serve\n");return 2;
    }
    if(!source||*source!='/'||!from||(strcmp(from,"beginning")&&strcmp(from,"end"))||(!s.plain&&!s.framed_eoj&&!strcmp(from,"end")&&!quiet)){fprintf(stderr,"run requires absolute --source, --from beginning|end; normalized end-start also requires --quiet\n");return 2;}
    s.rootfd=open(root,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(s.rootfd<0||private_dir(s.rootfd)||!realpath(root,s.root))die("private runtime root");
    if(strlen(source)>=sizeof s.path)die("source path too long");
    strcpy(s.path,source);
    struct stat named;
    if(lstat(source,&named)||!S_ISREG(named.st_mode)){errno=EINVAL;die("source must be an existing regular file, not a symlink/device/FIFO");}
    int flags=O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC;
    s.source=open(source,flags|O_NOATIME);s.noatime=s.source>=0;
    if(s.source<0&&errno==EPERM)s.source=open(source,flags);
    if(s.source<0)die("read-only source open");
    struct stat original;if(fstat(s.source,&original)||!S_ISREG(original.st_mode)||original.st_size<0||original.st_dev!=named.st_dev||original.st_ino!=named.st_ino){errno=EINVAL;die("source must be an existing regular file");}
    char resolved[PATH_MAX];if(!realpath(source,resolved))die("source identity");
    if(!strncmp(resolved,s.root,strlen(s.root))&&(resolved[strlen(s.root)]=='/'||!resolved[strlen(s.root)])){fprintf(stderr,"source must be outside the sidecar runtime tree\n");return 2;}
    s.device=original.st_dev;s.inode=original.st_ino;s.start=!strcmp(from,"end")?(uint64_t)original.st_size:0;s.offset=s.start;s.last_cut=s.start;
    if(endpoint(s.collector,sizeof s.collector,s.root,0,managed)||endpoint(s.control,sizeof s.control,s.root,1,managed))die("socket path");
    if(collector_state(&s,1,NULL)){fprintf(stderr,"LP01 must be READY, quiet, and have no unclosed bytes/partial record\n");return 1;}
    int native=child_dir(s.rootfd,".native");if(native<0)die("native archive directory");
    int lp=child_dir(native,"LP01");close(native);if(lp<0)die("native LP01 directory");
    s.lock=openat(lp,"owner.lock",O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(s.lock<0||flock(s.lock,LOCK_EX|LOCK_NB))die("native sidecar already owned");
    unsigned char random[16];if(getrandom(random,sizeof random,0)!=(ssize_t)sizeof random)die("session identifier");
    for(size_t i=0;i<16;i++)snprintf(s.session+2*i,3,"%02x",random[i]);
    if(mkdirat(lp,s.session,0700))die("new session directory");
    s.sessionfd=openat(lp,s.session,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);close(lp);if(s.sessionfd<0)die("session directory");
    if(fmt(s.archive,sizeof s.archive,"%s/.native/LP01/%s",s.root,s.session))die("archive path");
    s.raw=new_file(s.sessionfd,"native.bin");s.intent=new_file(s.sessionfd,"v1-intent.bin");s.events=new_file(s.sessionfd,"events.jsonl");
    if(s.raw<0||s.intent<0||s.events<0)die("session evidence files");
    s.hash=EVP_MD_CTX_new();if(!s.hash||EVP_DigestInit_ex(s.hash,EVP_sha256(),NULL)!=1)die("native SHA-256");
    if(s.framed_eoj)ln_init_framed_eoj(&s.parser,LINE_LIMIT,queue_record,queue_eoj_close,&s);
    else if(s.plain)ln_init_plain(&s.parser,LINE_LIMIT,queue_record,&s);
    else ln_init(&s.parser,LINE_LIMIT,queue_record,&s);
    int runfd=openat(s.rootfd,".run",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(runfd<0||private_dir(runfd))die("collector run directory");
    s.fifo=openat(runfd,"LP01.fifo",O_WRONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);close(runfd);
    struct stat fifo;if(s.fifo<0||fstat(s.fifo,&fifo)||!S_ISFIFO(fifo.st_mode)||fifo.st_uid!=getuid())die("LP01 FIFO");
    s.listener=socket(AF_UNIX,SOCK_STREAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);if(s.listener<0)die("native control socket");
    struct sockaddr_un address;memset(&address,0,sizeof address);address.sun_family=AF_UNIX;strcpy(address.sun_path,s.control);
    /* Never unlink an unexplained stale endpoint or auto-reconcile a prior run. */
    if(bind(s.listener,(struct sockaddr *)&address,sizeof address)||listen(s.listener,8))die("native control bind (investigate existing endpoint)");
    if(fsync(s.sessionfd)||event(&s,"STARTED",NULL))die("initial evidence sync");
    int64_t checked=0;
    while(!stopping){int activity=0;
        if(!*s.fault){if(milliseconds()-checked>=500){collector_state(&s,0,NULL);checked=milliseconds();}
            if(!*s.fault){if(s.held){struct stat current;source_state(&s,&current);}else activity=capture(&s);}}
        struct pollfd p={.fd=s.listener,.events=POLLIN};int ready=poll(&p,1,activity>0?0:100);
        if(ready<0&&errno!=EINTR){fault(&s,"CONTROL_POLL_FAILED");break;}
        if(ready>0&&(p.revents&POLLIN)){int client=accept4(s.listener,NULL,NULL,SOCK_CLOEXEC);
            if(client>=0){struct ucred peer;socklen_t size=sizeof peer;
                if(!getsockopt(client,SOL_SOCKET,SO_PEERCRED,&peer,&size)&&peer.uid==getuid())serve_client(&s,client);else close(client);}}
    }
    if(event(&s,"STOPPED",NULL))fprintf(stderr,"sidecar: final event sync failed\n");
    close(s.listener);unlink(s.control);close(s.fifo);ln_destroy(&s.parser);free(s.pending);EVP_MD_CTX_free(s.hash);
    close(s.raw);close(s.intent);close(s.events);close(s.sessionfd);close(s.lock);close(s.source);close(s.rootfd);return *s.fault?1:0;
}
/* User-facing native serve/tui are aliases of the same owning lprip service,
 * not another follower or another terminal implementation. */
static int frontend(int argc,char **argv) {
    const char *configured=getenv("LPRIP_LP01_NATIVE_SOURCE");int has_source=configured&&*configured;
    for(int i=2;i+1<argc;i++)if(!strcmp(argv[i],"--source"))has_source=1;
    if(!strcmp(argv[1],"serve")&&!has_source){fprintf(stderr,"native serve requires --source ABS or LPRIP_LP01_NATIVE_SOURCE\n");return 2;}
    char exe[PATH_MAX];ssize_t n=readlink("/proc/self/exe",exe,sizeof exe-1);
    if(n<0||(size_t)n>=sizeof exe-1)return 1;
    exe[n]=0;char *slash=strrchr(exe,'/');if(!slash||(size_t)(slash-exe)+7>=sizeof exe)return 1;
    strcpy(slash+1,"lprip");
    char **args=calloc((size_t)argc+1,sizeof *args);if(!args)return 1;
    args[0]=exe;
    for(int i=1;i<argc;i++){
        args[i]=argv[i];
        if(!strcmp(argv[i],"--source"))args[i]="--native-source";
        else if(!strcmp(argv[i],"--from"))args[i]="--native-from";
        else if(!strcmp(argv[i],"--mode"))args[i]="--native-mode";
    }
    execv(exe,args);perror("exec sibling lprip");free(args);return 1;
}
int main(int argc,char **argv) {
    umask(0077);signal(SIGPIPE,SIG_IGN);signal(SIGTERM,stop_signal);signal(SIGINT,stop_signal);
    if(argc>1&&(!strcmp(argv[1],"serve")||!strcmp(argv[1],"tui")))return frontend(argc,argv);
    if(argc<2){fprintf(stderr,"lpnative serve --source ABS --from beginning|end | tui | run --source ABS --from beginning|end [--quiet] | status | finish [--quiet] [NAME [DIRECTORY]] | abort [--quiet] [REASON] | resume | stop; --root DIR or LPRIP_ROOT\n");return 2;}
    if(!strcmp(argv[1],"--version")){puts("0.3.0-plain-column1");return 0;}
    const char *root=getenv("LPRIP_ROOT"),*source=NULL,*from=NULL,*mode=NULL,*positions[2]={NULL,NULL};int quiet=0,count=0,managed=0;
    for(int i=2;i<argc;i++){
        if(!strcmp(argv[i],"--root")&&i+1<argc)root=argv[++i];
        else if(!strcmp(argv[i],"--source")&&i+1<argc)source=argv[++i];
        else if(!strcmp(argv[i],"--from")&&i+1<argc)from=argv[++i];
        else if(!strcmp(argv[i],"--mode")&&i+1<argc)mode=argv[++i];
        else if(!strcmp(argv[i],"--quiet"))quiet=1;
        else if(!strcmp(argv[i],"--managed"))managed=1;
        else if(count<2)positions[count++]=argv[i];else return 2;
    }
    if(!root||!*root){fprintf(stderr,"runtime root required\n");return 2;}
    if(!strcasecmp(argv[1],"run")){if(count)return 2;return run(root,source,from,quiet,managed,mode?mode:managed?"plain":"normalized");}
    if(managed||source||from||mode){fprintf(stderr,"source/from/managed are run-only options\n");return 2;}
    char path[108],command[2048],reply[REPLY_LIMIT];if(endpoint(path,sizeof path,root,1,0))die("native socket path");
    for(int i=0;i<count;i++)if(strpbrk(positions[i],"\r\n\t"))return 2;
    if(!strcasecmp(argv[1],"status")&&!count)strcpy(command,"STATUS\n");
    else if(!strcasecmp(argv[1],"stop")&&!count)strcpy(command,"STOP\n");
    else if(!strcasecmp(argv[1],"finish")){if(fmt(command,sizeof command,"FINISH%s\t%s\t%s\n",quiet?" QUIET":"",count?positions[0]:"",count>1?positions[1]:""))return 2;}
    else if(!strcasecmp(argv[1],"abort")&&count<2){if(fmt(command,sizeof command,"ABORT CLOSE%s\t%s\n",quiet?" QUIET":"",count?positions[0]:""))return 2;}
    else if(!strcasecmp(argv[1],"resume")&&!count)strcpy(command,"RESUME\n");
    else {fprintf(stderr,"invalid command; plain mode cuts are operator snapshots; normalized mode requires --quiet\n");return 2;}
    if(request(path,command,reply,sizeof reply,20))die("native control request (inquire before retrying finish)");
    fputs(reply,stdout);return strstr(reply,"\"status\":\"ERROR\"")||strstr(reply,"\"status\":\"FAULT\"")?1:0;
}
