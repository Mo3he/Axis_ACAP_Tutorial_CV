#!/usr/bin/env sh
#
# Train a YOLOv5 detector for your camera's AI accelerator, in a container.
#
#   ./train.sh sample              download the sample dataset into data/
#   ./train.sh prepare             or: turn your own labeled pictures in raw/ into data/
#   ./train.sh train artpec9       train on data/ for an ARTPEC-9 camera
#   ./train.sh export artpec9      write out/artpec9.tflite and out/labels.txt
#
#   EPOCHS=30 IMG_SIZE=416 BATCH=16 ./train.sh train artpec8
#   RUNTIME=podman ./train.sh ...  force Docker or Podman (default: whichever works)
#
# Everything is written in this folder: data/, runs/ and out/.

set -eu

cd "$(dirname "$0")"
RUNTIME=${RUNTIME:-}

if [ -z "$RUNTIME" ]; then
	if command -v docker >/dev/null 2>&1 && docker info >/dev/null 2>&1; then
		RUNTIME=docker
	elif command -v podman >/dev/null 2>&1; then
		RUNTIME=podman
	else
		echo 'Error: neither Docker nor Podman is available (see Foundations lesson 0)' >&2
		exit 1
	fi
fi

image=acap-tutorial-yolov5-train
echo '==> Building the training image (the first time takes a while: it downloads about 3 GB)'
"$RUNTIME" build --tag "$image" .

# Docker on Linux runs containers as root, which would leave data/, runs/
# and out/ owned by root. Run as you instead. (Podman, and Docker Desktop on
# macOS and Windows, already map files to your user.)
user=''
if [ "$RUNTIME" = docker ] && [ "$(uname -s)" = Linux ]; then
	user="--user $(id -u):$(id -g)"
fi

# PyTorch passes pictures between processes through shared memory, and the
# container default (64 MB) is far too small for that.
# shellcheck disable=SC2086 # $user is empty or two words on purpose
exec "$RUNTIME" run --rm --shm-size=2g -v "$PWD:/work" $user -e HOME=/tmp \
	-e EPOCHS="${EPOCHS:-30}" -e IMG_SIZE="${IMG_SIZE:-416}" -e BATCH="${BATCH:-16}" \
	-e MODEL="${MODEL:-yolov5n}" -e SAMPLE_SIZE="${SAMPLE_SIZE:-600}" \
	"$image" "$@"
