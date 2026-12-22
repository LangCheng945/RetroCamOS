"""Host contract test. Do not contact Google Drive or any remote URL."""
import pathlib
import tempfile
import unittest
from retrocam_drive_queue import Queue

class QueueTest(unittest.TestCase):
    def test_restart_retry_receipt_and_stable_link(self):
        key = "23456789AB"
        with tempfile.TemporaryDirectory() as tmp:
            tmp = pathlib.Path(tmp)
            path = tmp / "original.jpg"
            path.write_bytes(b"\xff\xd8original\xff\xd9")
            queue = tmp / "queue"
            Queue(queue).enqueue(key, path, "https://example.invalid/p")
            first = Queue(queue).link_state(key)
            assert first["url"] == "https://example.invalid/p/23456789AB"
            assert not first["upload_confirmed"]
            def offline(k, im):
                assert k == key and im == path.read_bytes()
                raise OSError("offline")
            self.assertRaises(OSError, Queue(queue).process_one, offline)
            self.assertFalse(Queue(queue).link_state(key)["upload_confirmed"])
            self.assertRaises(ValueError, Queue(queue).process_one,
                              lambda *_: b'{"ok":true,"id":"23456789AC","fileId":"test-file-id"}')
            receipt = Queue(queue).process_one(
                lambda *_: b'{"ok":true,"id":"23456789AB","fileId":"test-file-id","duplicate":true}')
            self.assertTrue(receipt["duplicate"])
            after = Queue(queue).link_state(key)
            self.assertEqual(after["url"], first["url"])
            self.assertTrue(after["upload_confirmed"])
            self.assertFalse(after["public_link_confirmed"])
            self.assertIsNone(Queue(queue).process_one(lambda *_: self.fail("duplicate upload")))
            self.assertRaises(ValueError, Queue(queue).enqueue, key, path, "https://example.invalid/different")
            path.write_bytes(b"\xff\xd8different\xff\xd9")
            self.assertRaises(ValueError, Queue(queue).enqueue, key, path)

if __name__ == "__main__":
    unittest.main()
