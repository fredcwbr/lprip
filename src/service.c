/* Serve-managed native backend and public control routing, December 2026.
 * Backend workers remain independent so adapter -> collector byte fences cannot
 * deadlock a collector waiting on the adapter. Public raw RIP is refused on a
 * native channel without explicit QUIET. Same-UID/private control namespace.
 * No auto-restart, source replay, source writes, guest status or driver changes.
 * Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu;
 * GPT-6.1 Sol, remote headless Linux. */
#include "service.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <limits.h>
#define LIMIT 65536
#define CHILDREN 17
static int64_t now_ms(void) {struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;}
static int path(char out[108],const char *root,const char *id) {
    int n=snprintf(out,108,"%s/.run/%s.sock",root,id);
    if(n<0||n>=108){errno=ENAMETOOLONG;return -1;}return 0;
}
static int putall(int fd,const char *text,size_t n) {
    while(n){ssize_t r=write(fd,text,n);if(r<0&&errno==EINTR)continue;if(r<=0)return -1;text+=r;n-=(size_t)r;}return 0;
}
static int rpc(const char *root,const char *id,const char *command,char *out,size_t cap,int seconds) {
    char p[108];if(path(p,root,id))return -1;
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
    struct timeval tv={.tv_sec=seconds};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    struct sockaddr_un a;memset(&a,0,sizeof a);a.sun_family=AF_UNIX;strcpy(a.sun_path,p);
    if(connect(fd,(struct sockaddr *)&a,sizeof a)){close(fd);return -1;}
    struct ucred peer;socklen_t size=sizeof peer;
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size)||peer.uid!=getuid()){close(fd);errno=EPERM;return -1;}
    if(putall(fd,command,strlen(command))||shutdown(fd,SHUT_WR)){close(fd);return -1;}
    size_t used=0;
    for(;;){if(used+1==cap){close(fd);errno=EMSGSIZE;return -1;}
        ssize_t n=read(fd,out+used,cap-used-1);if(n<0&&errno==EINTR)continue;
        if(n<0){close(fd);return -1;}if(!n)break;used+=(size_t)n;
    }
    close(fd);out[used]=0;return used?0:-1;
}
/* No unlink of unexplained existing public endpoints. Only endpoints this
 * instance actually bound are removed on its orderly shutdown. */
static int listen_at(const char *p) {
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
    struct sockaddr_un a;memset(&a,0,sizeof a);a.sun_family=AF_UNIX;strcpy(a.sun_path,p);
    if(bind(fd,(struct sockaddr *)&a,sizeof a)){close(fd);return -1;}
    if(listen(fd,8)){close(fd);unlink(p);return -1;}return fd;
}
static void error(char *out,size_t cap,const char *why) {snprintf(out,cap,"{\"status\":\"ERROR\",\"error\":\"%s\"}\n",why);}
static int is_status(const char *command) {
    return !strcmp(command,"STATUS")||!strcmp(command,"INQUIRE")||!strcmp(command,"INQUIRE\t");
}
static int verb_is(const char *command,const char *verb) {
    size_t n=strlen(verb);return !strncmp(command,verb,n)&&(!command[n]||command[n]=='\t');
}
static void route(const char *root,char *command,int native_interface,int plain,char *out,size_t cap) {
    if(native_interface){
        if(strcmp(command,"STATUS")&&!verb_is(command,"FINISH QUIET")&&!verb_is(command,"ABORT CLOSE QUIET")&&strcmp(command,"RESUME")&&!(plain&&(verb_is(command,"FINISH")||verb_is(command,"ABORT CLOSE")))){
            error(out,cap,!strcmp(command,"STOP")?"MANAGED_BY_LPRIP_SERVE_STOP_SERVER_INSTEAD":"UNKNOWN_OR_UNCONFIRMED_NATIVE_COMMAND");return;
        }
        char request[2048];int n=snprintf(request,sizeof request,"%s\n",command);
        if(n<0||(size_t)n>=sizeof request){error(out,cap,"COMMAND_TOO_LONG");return;}
        if(rpc(root,"adapter-LP01",request,out,cap,20))error(out,cap,"NATIVE_REQUEST_UNCERTAIN_INQUIRE_DO_NOT_REPEAT_DISPOSITION");
        return;
    }
    if(is_status(command)){
        char core[16384],native[LIMIT];
        if(rpc(root,"collector-LP01","STATUS\n",core,sizeof core,3)){error(out,cap,"COLLECTOR_UNAVAILABLE");return;}
        if(rpc(root,"adapter-LP01","STATUS\n",native,sizeof native,3)){
            snprintf(out,cap,"{\"status\":\"FAULT\",\"input_mode\":\"native\",\"error\":\"NATIVE_UNAVAILABLE\",\"collector\":%s}\n",core);return;
        }
        core[strcspn(core,"\r\n")]=0;native[strcspn(native,"\r\n")]=0;
        char *comma=strchr(core,','),*last=strrchr(core,'}');
        if(!comma||!last){error(out,cap,"BAD_BACKEND_STATUS");return;}*last=0;
        const char *state=(strstr(core,"\"status\":\"FAULT\"")||strstr(native,"\"status\":\"FAULT\""))?"FAULT":strstr(core,"\"status\":\"HELD\"")?"HELD":"READY";
        int n=snprintf(out,cap,"{\"status\":\"%s\"%s,\"input_mode\":\"native\",\"native\":%s}\n",state,comma,native);
        if(n<0||(size_t)n>=cap)error(out,cap,"STATUS_TOO_LARGE");
        return;
    }
    char *args=strchr(command,'\t');if(args)*args++=0;
    const char *verb=NULL;
    if(!strcmp(command,"RIP QUIET")||!strcmp(command,"FINISH QUIET")||!strcmp(command,"COMPLETE QUIET"))verb="FINISH QUIET";
    else if(!strcmp(command,"ABORT CLOSE QUIET"))verb="ABORT CLOSE QUIET";
    else if(!strcmp(command,"RESUME"))verb="RESUME";
    else if(!strcmp(command,"RIP")||!strcmp(command,"FINISH")||!strcmp(command,"COMPLETE")||!strcmp(command,"ABORT CLOSE")){
        if(!plain){error(out,cap,"NATIVE_QUIET_CONFIRMATION_REQUIRED");return;}
        verb=!strcmp(command,"ABORT CLOSE")?"ABORT CLOSE":"FINISH";
    }
    char request[2048];
    if(verb){
        int n=snprintf(request,sizeof request,"%s%s%s\n",verb,args?"\t":"",args?args:"");
        if(n<0||(size_t)n>=sizeof request){error(out,cap,"COMMAND_TOO_LONG");return;}
        if(rpc(root,"adapter-LP01",request,out,cap,20))error(out,cap,"NATIVE_REQUEST_UNCERTAIN_INQUIRE_DO_NOT_REPEAT_DISPOSITION");
    }else if(!strcmp(command,"LIST")||!strcmp(command,"INQUIRE")||!strcmp(command,"HISTORY")){
        int n=snprintf(request,sizeof request,"%s%s%s\n",command,args?"\t":"",args?args:"");
        if(n<0||(size_t)n>=sizeof request){error(out,cap,"COMMAND_TOO_LONG");return;}
        if(rpc(root,"collector-LP01",request,out,cap,!strcmp(command,"HISTORY")?20:3))error(out,cap,"COLLECTOR_UNAVAILABLE");
    }else error(out,cap,"UNKNOWN_COMMAND");
}
static void client(const char *root,int fd,int native_interface,int plain) {
    struct ucred peer;socklen_t size=sizeof peer;
    if(getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&peer,&size)||peer.uid!=getuid()){close(fd);return;}
    struct timeval tv={.tv_sec=3};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    char command[2048],reply[LIMIT];size_t used=0;int complete=0;
    while(used+1<sizeof command){ssize_t n=read(fd,command+used,sizeof command-used-1);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        used+=(size_t)n;
        if(memchr(command,'\n',used)){complete=1;break;}}
    command[used]=0;
    if(!complete||memchr(command,0,used))error(reply,sizeof reply,"BAD_REQUEST");
    else {*strchr(command,'\n')=0;route(root,command,native_interface,plain,reply,sizeof reply);}
    putall(fd,reply,strlen(reply));close(fd);
}
static int wait_ready(const char *root,const char *id,const char *state,pid_t *pid,volatile sig_atomic_t *stop) {
    int64_t until=now_ms()+15000;
    while(!*stop&&now_ms()<until){
        int code;if(waitpid(*pid,&code,WNOHANG)>0){*pid=0;return -1;}
        char reply[LIMIT];
        if(!rpc(root,id,"STATUS\n",reply,sizeof reply,3)&&strstr(reply,state))return 0;
        poll(NULL,0,50);
    }return -1;
}
int lp_service_run(int rootfd,const char *root,char ids[][17],int count,
                   const lp_native_config *native,lp_worker_start worker,
                   volatile sig_atomic_t *stop) {
    int managed=native->source&&*native->source,plain=native->mode&&!strcmp(native->mode,"plain"),framed_eoj=native->mode&&!strcmp(native->mode,"framed-eoj"),has_lp01=0,failed=0,owner=-1;
    int listener[2]={-1,-1};char public_path[2][108],exe[PATH_MAX];pid_t children[CHILDREN]={0};
    for(int i=0;i<count;i++)if(!strcmp(ids[i],"LP01"))has_lp01=1;
    if(managed){
        if(!has_lp01||*native->source!='/'||!native->from||(!plain&&!framed_eoj&&strcmp(native->mode,"normalized"))||(strcmp(native->from,"beginning")&&strcmp(native->from,"end"))||(!plain&&!framed_eoj&&!strcmp(native->from,"end")&&!native->quiet)){
            fprintf(stderr,"native service requires LP01, absolute source, mode=plain|normalized|framed-eoj, explicit from=beginning|end; normalized end-start also requires QUIET\n");return 2;
        }
        ssize_t n=readlink("/proc/self/exe",exe,sizeof exe-1);
        if(n<0||(size_t)n>=sizeof exe-1)return 1;
        exe[n]=0;char *slash=strrchr(exe,'/');if(!slash)return 1;
        if((size_t)(slash-exe)+10>=sizeof exe)return 1;
        strcpy(slash+1,"lpnative");if(access(exe,X_OK)){perror("sibling lpnative executable");return 1;}
        if(path(public_path[0],root,"LP01")||path(public_path[1],root,"native-LP01"))return 1;
        char p[108];if(path(p,root,"collector-LP01")||path(p,root,"adapter-LP01"))return 1;
    }
    if(mkdirat(rootfd,".run",0700)&&errno!=EEXIST){perror("service .run");return 1;}
    int run=openat(rootfd,".run",O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);struct stat st;
    if(run<0||fstat(run,&st)||st.st_uid!=getuid()||(st.st_mode&0777)!=0700){if(run>=0)close(run);return 1;}
    owner=openat(run,"serve.lock",O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);close(run);
    if(owner<0||fstat(owner,&st)||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||flock(owner,LOCK_EX|LOCK_NB)){
        perror("service already owned or unsafe lock");if(owner>=0)close(owner);return 1;
    }
    for(int i=0;i<count;i++){
        children[i]=fork();
        if(children[i]<0){children[i]=0;failed=1;goto done;}
        if(!children[i])worker(rootfd,root,ids[i],managed&&!strcmp(ids[i],"LP01")?(framed_eoj?3:plain?2:1):0);
    }
    if(managed){
        int i=0;while(strcmp(ids[i],"LP01"))i++;
        if(wait_ready(root,"collector-LP01","\"status\":\"READY\"",&children[i],stop)){fprintf(stderr,"native collector failed/not READY; investigate retained state\n");failed=1;goto done;}
        children[count]=fork();
        if(children[count]<0){children[count]=0;failed=1;goto done;}
        if(!children[count]){
            if(native->quiet)execl(exe,exe,"run","--managed","--root",root,"--source",native->source,"--from",native->from,"--mode",native->mode,"--quiet",(char *)NULL);
            else execl(exe,exe,"run","--managed","--root",root,"--source",native->source,"--from",native->from,"--mode",native->mode,(char *)NULL);
            perror("exec native adapter");_exit(127);
        }
        if(wait_ready(root,"adapter-LP01","\"status\":\"FOLLOWING\"",&children[count],stop)){fprintf(stderr,"native adapter failed/not FOLLOWING\n");failed=1;goto done;}
        for(int j=0;j<2;j++)if((listener[j]=listen_at(public_path[j]))<0){perror("native public endpoint (existing endpoint not removed)");failed=1;goto done;}
        fprintf(stderr,"LP01 native adapter managed by lprip serve; %s\n",framed_eoj?"experimental lp01-framed-eoj/1 DLE-escaped operation-aware EOJ+CLOSE":plain?"plain column-1 input, operator cuts only":"normalized input, cuts require QUIET confirmation");
    }
    while(!*stop){
        int active=0;
        for(int i=0;i<count+managed;i++)if(children[i]>0){int code;
            if(waitpid(children[i],&code,WNOHANG)>0){children[i]=0;failed=1;*stop=1;fprintf(stderr,"service child exited; stopping owned children without automatic restart\n");}
            else active++;
        }
        if(!active||*stop)break;
        struct pollfd p[2]={{.fd=listener[0],.events=POLLIN},{.fd=listener[1],.events=POLLIN}};
        int n=poll(p,2,100);
        if(n<0&&errno!=EINTR){failed=1;break;}
        for(int j=0;j<2;j++)if(p[j].revents&POLLIN){int fd=accept4(listener[j],NULL,NULL,SOCK_CLOEXEC);if(fd>=0)client(root,fd,j,plain||framed_eoj);}
    }
done:
    /* Adapter first: stop following and retain its pending tail; never seal on
     * service shutdown. Collector stays alive until adapter has stopped. */
    if(children[count]>0){kill(children[count],SIGTERM);while(waitpid(children[count],NULL,0)<0&&errno==EINTR){}children[count]=0;}
    for(int i=0;i<count;i++)if(children[i]>0)kill(children[i],SIGTERM);
    for(int i=0;i<count;i++)if(children[i]>0)while(waitpid(children[i],NULL,0)<0&&errno==EINTR){}
    for(int j=0;j<2;j++)if(listener[j]>=0){close(listener[j]);unlink(public_path[j]);}
    close(owner);return failed?1:0;
}
