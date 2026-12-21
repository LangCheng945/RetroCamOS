#!/usr/bin/env python3
"""Verify the MBR and filesystem signatures of a completed RetroCam OS image."""
import argparse
import pathlib
import struct


def read_at(image, offset, size):
    image.seek(offset)
    value = image.read(size)
    if len(value) != size:
        raise ValueError("Unexpected end of image")
    return value


def verify(path):
    disk_size = path.stat().st_size
    with path.open("rb") as image:
        mbr = read_at(image, 0, 512)
        if mbr[-2:] != b"\x55\xaa":
            raise ValueError("Invalid MBR signature")
        if mbr[446] != 0x80 or mbr[494:510] != bytes(16):
            raise ValueError("Expected one boot partition and three partitions total")
        previous_end = 512
        for index, kind in enumerate((0x0C, 0x83, 0x83)):
            entry = mbr[446 + index * 16:462 + index * 16]
            sector, sectors = struct.unpack_from("<II", entry, 8)
            start, end = sector * 512, (sector + sectors) * 512
            if entry[4] != kind or start < previous_end or sectors == 0 or end > disk_size:
                raise ValueError(f"Invalid partition {index + 1}")
            if index == 0:
                boot = read_at(image, start, 512)
                if boot[-2:] != b"\x55\xaa" or boot[82:90] != b"FAT32   ":
                    raise ValueError("Missing FAT32 boot volume")
            else:
                superblock = read_at(image, start + 1024, 1024)
                if superblock[56:58] != b"\x53\xef" or not (superblock[96] & 0x40):
                    raise ValueError(f"Partition {index + 1} lacks an ext4 superblock")
                if index == 2 and superblock[120:136].rstrip(b"\0") != b"RETRODATA":
                    raise ValueError("Missing RETRODATA label")
            print(f"Partition {index + 1}: {sectors} sectors at LBA {sector}")
            previous_end = end


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=pathlib.Path)
    args = parser.parse_args()
    try:
        verify(args.image)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
