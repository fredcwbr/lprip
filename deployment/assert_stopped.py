#!/usr/bin/env python3
"""Read-only pre-build safety check; never stop, unlink or reconcile anything.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu; GPT-6.1 Sol.
Do not launch another host process while the operator-approved build proceeds.
"""
import fcntl
import os
from pathlib import Path
import stat
import sys

def check(root):
    root=Path(root)
    endpoints=list((root/'.run').glob('*.sock'))
    if endpoints:
        raise RuntimeError('Control endpoints exist (live OR unexplained stale): '+', '.join(map(str,endpoints)))
    locks=[root/'.run/serve.lock',*root.glob('.spool/*/lock'),*root.glob('.native/*/owner.lock')]
    for path in locks:
        try:fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_CLOEXEC)
        except FileNotFoundError:continue
        try:
            s=os.fstat(fd)
            if not stat.S_ISREG(s.st_mode) or s.st_uid!=os.geteuid():
                raise RuntimeError('Unsafe ownership/lock: '+str(path))
            try:fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
            except BlockingIOError:raise RuntimeError('Host process still owns '+str(path)) from None
        finally:os.close(fd)

if __name__=='__main__':
    if len(sys.argv)!=2:raise SystemExit('Usage: assert_stopped.py RUNTIME')
    try:check(sys.argv[1])
    except (OSError,RuntimeError) as e:raise SystemExit('BUILD REFUSED: '+str(e)+'; no process stopped or file removed')
    print('No runtime endpoints or held host locks observed; keep host processes stopped throughout build.')
