# Camera home (480 × 320)

The live camera screen keeps its bottom navigation, a separate status line,
and a letterboxed preview at left. The thumb rail contains the 116 × 80
Capture button and separate Palm and Face controls. The viewfinder outline
uses muted brass and the shutter uses red copper against the charcoal screen.
Source and filter information stay outside the photo. Actual camera messages
take priority over the fallback “Camera unavailable”; a valid frame alone
does not imply a successful capture.

The sizing keeps the source aspect ratio, not necessarily a 1:1 pixel scale:
even a 320 × 240 source is resampled to fit the viewport. Preview rendering
and face geometry share the same center. Capture and printing are unchanged.

[Neon Medium design exploration](https://antigravity.google.com/remote/c/c49c608f-227f-455f-bb47-9917e9d1d167)
informed the visual hierarchy and palette. Its suggested coordinates were not adopted.

Re-run the existing SDL simulator exercises and inspect a 480 × 320 render
with live/simulated preview, no camera, and Face enabled before hardware rollout.
