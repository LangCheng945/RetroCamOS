"""End-to-end filesystem path and process contract with no network."""
import json
import tempfile
import unittest
from pathlib import Path
from retrocam_drive_worker import step

class WorkerTest(unittest.TestCase):
    def test_persist_retry_and_public_receipt(self):
        with tempfile.TemporaryDirectory() as tmp:
            camera = Path(tmp)
            photos = camera / "photos"
            inbox = camera / "drive-queue" / "inbox"
            photos.mkdir()
            inbox.mkdir(parents=True)
            key = "23456789AB"
            photo = photos / f"P{key}.jpg"
            photo.write_bytes(b"\xff\xd8photo\xff\xd9")
            req = inbox / f"{key}.request"
            req.write_text(photo.name + "\n")
            public = camera / "drive-queue" / "public" / f"{key}.url"
            def offline(key, jpeg):
                raise OSError("offline")
            self.assertEqual(step(camera, offline, "https://example.invalid/p"), 0)
            self.assertTrue(req.exists())
            self.assertFalse(public.exists())
            def upload(key, jpeg):
                self.assertEqual(jpeg, photo.read_bytes())
                return json.dumps({"id":key, "ok":True,"fileId":"fake-123456","publicLink":True}).encode()
            self.assertEqual(step(camera, upload, "https://example.invalid/p"), 1)
            self.assertFalse(req.exists())
            self.assertEqual(public.read_text().strip(),"https://example.invalid/p/" + key)
            self.assertTrue(photo.exists())
            req.write_text(photo.name + "\n")
            self.assertEqual(step(camera, lambda *_: self.fail("unexpected upload"), "https://example.invalid/p"),1)

if __name__ == "__main__":
    unittest.main()
