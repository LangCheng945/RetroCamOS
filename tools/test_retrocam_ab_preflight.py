import io
import struct
import tempfile
from pathlib import Path
import unittest
from retrocam_ab_preflight import plan, regular

SECTOR = 512
def root(blocks=4, label=b""):
    x = bytearray(blocks * 1024)
    struct.pack_into("<I", x, 1028, blocks)
    x[1080:1082] = b"\x53\xef"
    x[1120] = 0x40
    x[1144:1144+len(label)] = label
    return bytes(x)

def disk():
    data = bytearray(44 * SECTOR)
    data[510:512] = b"\x55\xaa"
    for i, (start, count, kind) in enumerate(((1,3,12),(4,16,131),(20,16,131),(36,8,131))):
        p = 446 + 16*i
        data[p] = 0x80 if i == 0 else 0
        data[p+4] = kind
        struct.pack_into("<II", data, p+8, start, count)
    data[594:602] = b"FAT32   "
    data[1022:1024] = b"\x55\xaa"
    for start, label in ((4,b""),(20,b""),(36,b"RETRODATA")):
        data[start*SECTOR:start*SECTOR+4096] = root(label=label)
    return data

def go(data, candidate, active="A"):
    return plan(io.BytesIO(data),len(data),io.BytesIO(candidate),len(candidate),active)

class PlanTest(unittest.TestCase):
    def test_selects_only_inactive(self):
        for slot, p in (("A",3),("B",2)):
            r = go(disk(),root(),slot)
            self.assertEqual(r["target_partition"],p)
            self.assertFalse(r["writes_performed"])
            self.assertNotIn(p,r["untouched_partitions"])
    def test_rejects_bad_capacity_and_labels(self):
        for bad in (root(blocks=9),root(label=b"RETRODATA"),root()[:-1],bytes(4096)):
            with self.assertRaises(ValueError):
                go(disk(),bad)
    def test_rejects_overlap_bad_signature_and_wrong_data_label(self):
        for offset in (510,594,19160):
            bad=disk()
            bad[offset]=0
            with self.assertRaises(ValueError):
                go(bad,root())
        bad=disk()
        struct.pack_into("<I",bad,446+32+8,5)
        with self.assertRaises(ValueError):
            go(bad,root())
    def test_regular_host_files_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            a=Path(tmp)/"test.img"
            a.write_bytes(disk())
            with regular(a) as (f, st):
                r=plan(f,st.st_size,io.BytesIO(root()),4096,"A")
                self.assertEqual(r["target_partition"],3)
            link=Path(tmp)/"link"
            link.symlink_to(a)
            with self.assertRaises(ValueError):
                with regular(link):
                    pass
    def test_invalid_active(self):
        with self.assertRaises(ValueError):
            go(disk(),root(),"unknown")

if __name__ == "__main__":
    unittest.main()
