#!/usr/bin/env python3
"""Single bounded legacy Drive worker pass (only systemd timer invokes it)."""
import argparse
import json
import os
from pathlib import Path
import re
from retrocam_drive_queue import Queue, LegacyProxy, TOKEN, atomic, bounded_file, jpeg_bytes, response, short_url

NAME = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,120}\.(?:jpg|jpeg)\Z", re.I)

def step(camera, upload, base, limit=3):
    spool = camera / "drive-queue"
    for d in ("inbox", "public", "receipts"):
        (spool / d).mkdir(parents=True, mode=0o700, exist_ok=True)
    q = Queue(spool / "receipts")
    # Rotate failed jobs through a deterministic cursor without ever deleting originals.
    cursor = spool / ".cursor"
    inquiries = sorted((spool / "inbox").glob("*.request"))
    prior = bounded_file(cursor, 128).decode().strip() if cursor.exists() else ""
    visits = [r for r in inquiries if r.name > prior] + [r for r in inquiries if r.name <= prior]
    total = 0
    with q.locked():
        for req in visits[:limit]:
            key = req.stem
            if not TOKEN.fullmatch(key):
                continue
            atomic(cursor, (req.name + "\n").encode())
            try:
                filename = bounded_file(req, 128).decode("ascii").strip()
                if not NAME.fullmatch(filename):
                    continue
                original = camera / "photos" / filename
                if req.is_symlink() or original.is_symlink():
                    continue
                receipt_path = q.path / (key + ".json")
                if receipt_path.exists():
                    ack = json.loads(bounded_file(receipt_path, 8192))
                else:
                    ack = response(upload(key, jpeg_bytes(original)), key)
                    ack["photo"] = filename
                    atomic(receipt_path, (json.dumps(ack) + "\n").encode())
                if ack.get("photo") != filename or ack.get("id") != key:
                    continue
                if ack.get("public_link_confirmed") is True and base:
                    atomic(spool / "public" / (key + ".url"), (short_url(base, key) + "\n").encode())
                req.unlink()
                total += 1
            except (OSError, ValueError, TypeError):
                # Queue survives offline/errors. Subsequent jobs continue next pass.
                continue
    return total

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--camera", type=Path, default=Path("/data/camera"))
    p.add_argument("--config", type=Path, default=Path("/data/retrocam-drive.json"))
    p.add_argument("--secret", type=Path, default=Path("/data/retrocam-drive.secret"))
    args = p.parse_args()
    try:
        cfg = json.loads(bounded_file(args.config, 4096))
        if not isinstance(cfg, dict) or cfg.get("allow_link_sharing") is not True:
            p.exit()
        base = cfg.get("public_base")
        if base is not None:
            short_url(base, "23456789AB")
        step(args.camera, LegacyProxy(cfg["proxy"], args.secret), base)
    except (OSError, ValueError, TypeError, KeyError):
        p.exit(1, "RetroCam Drive worker configuration/queue error\n")
