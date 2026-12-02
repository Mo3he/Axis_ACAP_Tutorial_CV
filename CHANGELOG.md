# Changelog

## 1.0.0

- Computer vision lessons 1 to 4: read video frames, classify with MobileNetV2, detect objects with SSD MobileNet v2, and turn detections into a stateful camera event.
- Every lesson runs on the ARTPEC-9 and ARTPEC-8 DLPU, with a CPU fallback on other cameras.
- `tools/screenshots.mjs` draws the detector's boxes on a camera snapshot, straight to WebP.
- `tools/devtest.sh` checks every lesson on real cameras before a release.
