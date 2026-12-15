#!/usr/bin/env python3
"""Read-only actual-mount guard, with optional creation of ONE private directory.
Frederico Carlos Wilhelms; Academia Co-scientist / Academia.edu, GPT-6.1 Sol,
remote headless Linux. No mounts, remounts, recursive chmod or data migration.
"""
import argparse
import json
import os
from pathlib import Path
import re
import stat


def unescape(value):
    return re.sub(r'\\([0-7]{3})', lambda m: chr(int(m[1], 8)), value)


def parse_mountinfo(text):
    entries = {}
    for line in text.splitlines():
        fields = line.split()
        marker = fields.index('-')
        entries[int(fields[0])] = {
            'mount_id': int(fields[0]), 'device': fields[2],
            'mountpoint': unescape(fields[4]),
            'vfs_options': fields[5].split(','),
            'fstype': fields[marker + 1], 'source': unescape(fields[marker + 2]),
            'fs_options': fields[marker + 3].split(',')}
    return entries


def actual_mount(path):
    """Use the kernel FD mount ID, not a pathname-prefix/df inference."""
    probe = Path(path).resolve()
    while not probe.exists():
        probe = probe.parent
    fd = os.open(probe, os.O_RDONLY | os.O_DIRECTORY | os.O_CLOEXEC | os.O_NOFOLLOW)
    try:
        info = Path(f'/proc/self/fdinfo/{fd}').read_text()
        mount_id = next(int(line.split()[1]) for line in info.splitlines()
                        if line.startswith('mnt_id:'))
        entries = parse_mountinfo(Path('/proc/self/mountinfo').read_text())
        if mount_id not in entries:
            raise ValueError('mount changed during inspection; retry after investigating')
        return entries[mount_id]
    finally:
        os.close(fd)


def validate_mount(entry, mountpoint, source, fstype):
    if entry['mountpoint'] != str(Path(mountpoint).resolve()):
        raise ValueError(f"wrong mountpoint: {entry['mountpoint']}; expected {mountpoint}")
    if entry['fstype'] != fstype:
        raise ValueError(f"wrong filesystem type: {entry['fstype']}; expected {fstype}")
    if entry['source'] != source:
        try:
            device = os.stat(source)
            major, minor = map(int, entry['device'].split(':'))
            equivalent = stat.S_ISBLK(device.st_mode) and device.st_rdev == os.makedev(major, minor)
        except OSError:
            equivalent = False
        if not equivalent:
            raise ValueError(f"wrong mount source: {entry['source']}; expected {source}")
    flags = set(entry['vfs_options']) | set(entry['fs_options'])
    forbidden = flags & {'sync', 'dirsync', 'ro'}
    if forbidden or 'rw' not in entry['vfs_options'] or 'rw' not in entry['fs_options']:
        raise ValueError(f'mount must be writable and non-sync/non-dirsync; flags={sorted(flags)}')


def check_runtime(runtime, mountpoint, source, fstype, create=False):
    supplied = Path(runtime)
    if not supplied.is_absolute() or not Path(mountpoint).is_absolute():
        raise ValueError('runtime and expected mountpoint must be absolute')
    if supplied.is_symlink():
        raise ValueError('runtime directory must not be a symlink')
    path = supplied.resolve()
    mount = Path(mountpoint).resolve()
    if path == mount or mount not in path.parents:
        raise ValueError('runtime must be a private descendant, not the mount root itself')
    # Require all parents to exist: never create a replacement mountpoint/tree.
    if not path.parent.is_dir():
        raise ValueError('runtime parent must already exist')
    entry = actual_mount(path)
    validate_mount(entry, mount, source, fstype)
    if create and not path.exists():
        os.mkdir(path, 0o700)
        entry = actual_mount(path)
        validate_mount(entry, mount, source, fstype)
    if path.exists():
        info = path.stat()
        if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.geteuid() or stat.S_IMODE(info.st_mode) != 0o700:
            raise ValueError('existing runtime must be an owned directory with mode 0700; no chmod performed')
    return dict(entry, runtime=str(path), exists=path.exists(), policy='rw,non-sync,non-dirsync')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', required=True)
    parser.add_argument('--mountpoint', required=True)
    parser.add_argument('--source', required=True)
    parser.add_argument('--fstype', default='ext4')
    parser.add_argument('--create', action='store_true')
    args = parser.parse_args()
    try:
        result = check_runtime(args.runtime, args.mountpoint, args.source, args.fstype, args.create)
    except (OSError, ValueError, StopIteration) as error:
        parser.exit(1, f'RUNTIME GUARD REFUSED: {error}\n')
    print(json.dumps(result, sort_keys=True))


if __name__ == '__main__':
    main()
