#!/usr/bin/env python3
"""Read-only RetroCam Pi4 A/B layout and inactive-slot capacity preflight."""
import argparse
from contextlib import contextmanager
import json
import os
import stat
import struct

SECTOR = 512
def read_at(f, offset, size):
    f.seek(offset)
    data = f.read(size)
    if len(data) != size:
        raise ValueError("truncated input")
    return data

@contextmanager
def regular(path):
    # Reject links and devices before open; also verify the opened descriptor.
    before = os.lstat(path)
    if not stat.S_ISREG(before.st_mode):
        raise ValueError("only regular files are supported")
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "rb") as f:
        after = os.fstat(f.fileno())
        if not stat.S_ISREG(after.st_mode) or (before.st_dev, before.st_ino) != (after.st_dev, after.st_ino):
            raise ValueError("file changed during open")
        yield f, after

def ext4(f, start, length):
    if length < 2048:
        raise ValueError("ext4 partition too small for superblock")
    sb = read_at(f, start + 1024, 1024)
    if sb[56:58] != b"\x53\xef" or not sb[96] & 0x40:
        raise ValueError("expected ext4 superblock and extent feature")
    exp = struct.unpack_from("<I", sb, 24)[0]
    if exp > 6:
        raise ValueError("invalid ext4 block size")
    n = struct.unpack_from("<I", sb, 4)[0]
    if sb[96] & 0x80:
        n |= struct.unpack_from("<I", sb, 336)[0] << 32
    size = n * (1024 << exp)
    if not size or size > length:
        raise ValueError("filesystem extends beyond its container")
    return size, sb[120:136].rstrip(b"\0")

def layout(f, image_size):
    mbr = read_at(f, 0, SECTOR)
    if mbr[510:512] != b"\x55\xaa":
        raise ValueError("missing MBR")
    out = []
    end = SECTOR
    for i, typ in enumerate((0x0c, 0x83, 0x83, 0x83)):
        e = mbr[446+16*i:462+16*i]
        start, count = struct.unpack_from("<II", e, 8)
        start *= SECTOR
        length = count * SECTOR
        if (e[0], e[4]) != (0x80 if i == 0 else 0, typ) or not length or start < end or start + length > image_size:
            raise ValueError(f"invalid or overlapping partition p{i+1}")
        if i == 0:
            vbr = read_at(f, start, SECTOR)
            if vbr[510:512] != b"\x55\xaa" or vbr[82:90] != b"FAT32   ":
                raise ValueError("p1 lacks expected FAT32 signature")
        else:
            _, label = ext4(f, start, length)
            if (label == b"RETRODATA") != (i == 3):
                raise ValueError("RETRODATA must be p4 only")
        out.append((start, length))
        end = start + length
    if out[1][1] != out[2][1]:
        raise ValueError("A/B slots must have the same capacity")
    return out

def plan(disk, disk_bytes, replacement, replacement_bytes, active):
    if active not in ("A", "B"):
        raise ValueError("active slot must be A or B (explicit operator input)")
    parts = layout(disk, disk_bytes)
    inactive = "B" if active == "A" else "A"
    idx = 2 if inactive == "B" else 1
    offset, capacity = parts[idx]
    if replacement_bytes <= 0 or replacement_bytes % SECTOR or replacement_bytes > capacity:
        raise ValueError("replacement image is unaligned or does not fit inactive slot")
    fs_bytes, label = ext4(replacement, 0, replacement_bytes)
    if label == b"RETRODATA":
        raise ValueError("replacement cannot be a user-data filesystem")
    return {"mode": "dry-run", "writes_performed": False, "active_assumption": active,
            "target_slot": inactive, "target_partition": idx + 1, "target_offset_bytes": offset,
            "target_capacity_bytes": capacity, "replacement_bytes": replacement_bytes,
            "replacement_filesystem_bytes": fs_bytes, "untouched_partitions": [1, 3 if idx == 1 else 2, 4],
            "not_verified": ["version", "authenticity", "kernel ABI", "boot configuration", "bootability"]}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--disk-image", required=True, help="regular A/B image (never a device)")
    p.add_argument("--candidate-rootfs", required=True, help="regular replacement ext4 file")
    p.add_argument("--active", required=True, choices=("A", "B"))
    a = p.parse_args()
    try:
        with regular(a.disk_image) as (disk, ds), regular(a.candidate_rootfs) as (root, rs):
            if (ds.st_dev, ds.st_ino) == (rs.st_dev, rs.st_ino):
                raise ValueError("inputs must be distinct regular files")
            print(json.dumps(plan(disk, ds.st_size, root, rs.st_size, a.active), indent=2))
    except (OSError, ValueError) as e:
        p.exit(1, f"{e}\n")

if __name__ == "__main__":
    main()
