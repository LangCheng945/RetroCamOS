#!/usr/bin/env python3
"""Opt-in RetroCam legacy Drive adapter, with durable /data spooling."""
import argparse
import base64
import contextlib
import fcntl
import json
import os
from pathlib import Path
import re
import tempfile
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener

TOKEN = re.compile(r"[23456789ABCDEFGHJKLMNPQRSTUVWXYZ]{10}\Z")
DRIVE_ID = re.compile(r"[A-Za-z0-9_-]{8,160}\Z")
LIMIT = 1_000_000

def token(s):
    if not TOKEN.fullmatch(s):
        raise ValueError("invalid legacy photo ID")
    return s

def short_url(base, key):
    if not base or any(c.isspace() or ord(c) < 32 for c in base):
        raise ValueError("invalid short-link base")
    u = urlsplit(base)
    if u.scheme != "https" or not u.hostname or u.username or u.password or u.query or u.fragment:
        raise ValueError("invalid short-link base")
    return base.rstrip("/") + "/" + token(key)

def bounded_file(path, limit):
    with path.open("rb") as f:
        data = f.read(limit + 1)
    if len(data) > limit:
        raise ValueError("file too large")
    return data

def jpeg_bytes(path):
    data = bounded_file(path, LIMIT)
    if len(data) < 4 or not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
        raise ValueError("not a complete JPEG")
    return data

def response(raw, expected):
    obj = json.loads(raw)
    if (not isinstance(obj, dict) or obj.get("ok") is not True or obj.get("id") != expected
        or not isinstance(obj.get("fileId"), str) or not DRIVE_ID.fullmatch(obj["fileId"])):
        raise ValueError("Drive acknowledgment invalid")
    # The legacy duplicate response omits publicLink. Never infer readability.
    link_access = obj.get("publicLink")
    return {"id": expected, "drive_file_id": obj["fileId"],
            "public_link_confirmed": link_access is True, "duplicate": obj.get("duplicate") is True}

def atomic(path, data):
    fd, tmp = tempfile.mkstemp(dir=path.parent, prefix=".retrocam-")
    try:
        with os.fdopen(fd, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, path)
        dfd = os.open(path.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(dfd)
        finally:
            os.close(dfd)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)

class Queue:
    def __init__(self, path):
        self.path = path
        path.mkdir(mode=0o700, parents=True, exist_ok=True)

    @contextlib.contextmanager
    def locked(self):
        fd = os.open(self.path / ".worker.lock", os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX)
            yield
        finally:
            os.close(fd)

    def enqueue(self, key, original, base=None):
        key = token(key)
        data = jpeg_bytes(original)
        with self.locked():
            dest = self.path / (key + ".jpg")
            if dest.exists() and jpeg_bytes(dest) != data:
                raise ValueError("photo ID already bound to another JPEG")
            link = self.path / (key + ".link")
            if base:
                candidate = (short_url(base, key) + "\n").encode()
                if link.exists() and bounded_file(link, 8192) != candidate:
                    raise ValueError("photo ID already bound to another URL")
                if not link.exists():
                    atomic(link, candidate)
            if not dest.exists():
                atomic(dest, data)

    def link_state(self, key):
        key = token(key)
        with self.locked():
            jpeg = self.path / (key + ".jpg")
            link = self.path / (key + ".link")
            done = self.path / (key + ".json")
            receipt = json.loads(bounded_file(done, 8192)) if done.exists() else None
            return {"id": key,
                    "url": bounded_file(link, 8192).decode().strip() if jpeg.exists() and link.exists() else None,
                    "upload_confirmed": receipt is not None,
                    "public_link_confirmed": bool(receipt and receipt["public_link_confirmed"])}

    def process_one(self, upload):
        # Preserve originals and acknowledgment separately; never mark on failure.
        with self.locked():
            for dest in sorted(self.path.glob("*.jpg")):
                key = dest.stem
                if not TOKEN.fullmatch(key):
                    continue
                done = self.path / (key + ".json")
                if done.exists():
                    continue
                receipt = response(upload(key, jpeg_bytes(dest)), key)
                atomic(done, (json.dumps(receipt, sort_keys=True) + "\n").encode())
                return receipt
        return None

class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *_args, **_kwargs):
        return None

class LegacyProxy:
    def __init__(self, url, secret_path):
        u = urlsplit(url)
        if u.scheme != "https" or not u.hostname or u.username or u.password or u.fragment:
            raise ValueError("a direct HTTPS legacy proxy URL is required")
        meta = secret_path.stat()
        if meta.st_uid != os.getuid() or meta.st_mode & 0o077:
            raise ValueError("secret file must be private and owned by the worker")
        self.secret = bounded_file(secret_path, 4096).decode().strip()
        if not self.secret:
            raise ValueError("empty upload secret")
        self.url = url
        self.opener = build_opener(NoRedirect())

    def __call__(self, key, jpeg):
        data = json.dumps({"secret": self.secret, "id": key,
                           "jpegBase64": base64.b64encode(jpeg).decode("ascii")}).encode()
        req = Request(self.url, data=data, headers={"Content-Type": "application/json"})
        with self.opener.open(req, timeout=15) as result:
            if result.status != 200:
                raise ValueError("proxy did not acknowledge upload")
            data = result.read(8193)
        if len(data) > 8192:
            raise ValueError("proxy response too large")
        return data

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--queue", type=Path, default=Path("/data/camera/drive-queue"))
    cmd = parser.add_subparsers(dest="action", required=True)
    add = cmd.add_parser("enqueue")
    add.add_argument("id"); add.add_argument("jpeg", type=Path)
    add.add_argument("--public-base")
    state = cmd.add_parser("link-state")
    state.add_argument("id")
    send = cmd.add_parser("upload-one")
    send.add_argument("--proxy", required=True)
    send.add_argument("--secret-file", required=True, type=Path)
    send.add_argument("--allow-link-sharing", action="store_true",
                      help="acknowledge the legacy backend may share original photos with anyone holding the link")
    args = parser.parse_args()
    if args.action == "upload-one" and not args.allow_link_sharing:
        parser.error("legacy uploads require explicit --allow-link-sharing")
    try:
        q = Queue(args.queue)
        if args.action == "enqueue":
            q.enqueue(args.id, args.jpeg, args.public_base)
        elif args.action == "link-state":
            print(json.dumps(q.link_state(args.id)))
        else:
            print("acknowledged" if q.process_one(LegacyProxy(args.proxy, args.secret_file)) else "queue empty")
    except (OSError, ValueError, TypeError, OverflowError):
        # Do not log URLs, secrets, account identifiers, photos, or response bodies.
        parser.exit(1, "RetroCam Drive operation failed; queued originals retained\n")

if __name__ == "__main__":
    main()
