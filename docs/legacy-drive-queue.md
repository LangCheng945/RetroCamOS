# Legacy RetroCam Drive queue (standalone)
Port of the 836-member handoff archive's v4.11 WiFiSetup and cloud/RetroCamGoogleDrive/Code.gs behavior. It retains original JPEGs, uses the original 10-character ID alphabet and JSON envelope, and persists a confirmed receipt only on an exact successful acknowledgment. Backend duplicate detection makes interrupted receipt writes retryable. No URL, token, secret, account or Drive ID is embedded.

`python3 -B tools/retrocam_drive_queue.py enqueue PHOTO_ID /path/to/original.jpg --public-base https://example.invalid/p` queues locally. `link-state PHOTO_ID` returns a stable locally recorded URL separately from upload and public readiness; that URL may be printed before an upload. The historical short-link page handles pending state, but availability of its live instance is unverified. An explicit publicLink acknowledgment is required to report public readiness. A legacy duplicate acknowledgement may confirm upload without confirming public readability.

Network operation is a separately invoked `upload-one --proxy HTTPS_URL --secret-file PRIVATE_FILE --allow-link-sharing`. The last flag is mandatory because the existing Apps Script can make original photos readable to anyone with the link. No redirects are followed, no new sharing policy is set by this client, and no network operation is started by enqueue or link-state. Do not enable it until the owner has approved the endpoint and photo sharing. Use a private 0600 secret file outside the queue. No systemd/startup, Buildroot or camera integration is included. The worker requires a Python 3 runtime with Unix fcntl, HTTPS and CA trust, which has not been packaged in production here. Limit per legacy API is 1,000,000 bytes and originals are not deleted after upload.

Host-only mocked test: `python3 -B tools/test_retrocam_drive_queue.py`. An operator/scheduler should bound retries and handle files requiring attention before enabling background use. No live endpoint has been contacted in this port.

## Optional Pi image packaging

The integration branch offers `scripts/build-os.sh full_cloud`, an alternate
512 MiB rootfs budget with Python 3 and SSL enabled. Existing `min` and
`full` build profiles are unchanged. Python and timer are only packaged in
the SSL-enabled variant. The target image cross-build and size are pending
verification; no card should be written from this branch yet.

At runtime the camera hands off an atomic request at
`/data/camera/drive-queue/inbox/<ID>.request` containing only one JPEG
basename relative to `/data/camera/photos`. For a **simulated** worker pass,
run the host mock tests, not the timer. For a later separately approved
production run, configure `/data/retrocam-drive.json` with `proxy`,
`public_base` (match camera RETROCAM_CLOUD_BASE), and explicit
`allow_link_sharing: true`. Use `/data/retrocam-drive.secret` only on-device
in mode 0600 owned by uid 320. Never put these values in Git or an image.
Deliberately start `retrocam-drive.timer`; it is not enabled by install.
Service user can only write the queue; it does not write or delete photos.
An upload receipt is recorded in its own file; a public URL marker is created
only when the server explicitly confirms public-link readiness. Do not enable
live uploads or sharing as part of testing.

`cd tools && PYTHONDONTWRITEBYTECODE=1 python3 -m unittest test_retrocam_drive_queue test_retrocam_drive_worker`
