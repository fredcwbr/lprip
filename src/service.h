/* Host-only service integration; no simulator/guest interfaces changed.
 * Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu,
 * GPT-6.1 Sol, remote headless Linux. */
#ifndef LPRIP_SERVICE_H
#define LPRIP_SERVICE_H
#include <signal.h>
typedef struct {
    const char *source,*from,*mode;
    int quiet;
} lp_native_config;
typedef void (*lp_worker_start)(int,const char *,const char *,int);
int lp_service_run(int rootfd,const char *root,char ids[][17],int count,
                   const lp_native_config *native,lp_worker_start worker,
                   volatile sig_atomic_t *stopping);
#endif
