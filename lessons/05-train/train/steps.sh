#!/usr/bin/env bash
#
# Runs inside the training container; train.sh calls it. /work is the train
# folder on your computer, so everything written there survives the container.
#
#   steps.sh sample             download the sample dataset into data/
#   steps.sh prepare            or: turn your own labeled pictures in raw/ into data/
#   steps.sh train  <chip>      train on data/ (chip: artpec8 or artpec9)
#   steps.sh export <chip>      export the trained model to out/ (<chip>.tflite,
#                               <chip>.txt with its output scale, labels.txt)

set -euo pipefail

: "${EPOCHS:=30}" "${IMG_SIZE:=416}" "${BATCH:=16}" "${MODEL:=yolov5n}"

need_chip() {
	case "${1:-}" in
	artpec8 | artpec9) ;;
	*)
		echo 'Choose a chip: artpec8 or artpec9' >&2
		exit 1
		;;
	esac
}

# Each chip needs its own patched copy of YOLOv5, made in /tmp so it works
# whichever user the container runs as.
yolo_for() {
	local dir=/tmp/yolov5-$1
	if [ ! -d "$dir" ]; then
		cp -r /opt/yolov5 "$dir"
		git -C "$dir" apply "/opt/yolov5_$1.patch"
	fi
	echo "$dir"
}

case "${1:-}" in
sample)
	python /opt/sample_data.py data
	;;
prepare)
	[ ! -e data ] || {
		echo 'data/ already exists. Move or delete it first.' >&2
		exit 1
	}
	python /opt/prepare_data.py raw data
	;;
train)
	need_chip "${2:-}"
	[ -f data/dataset.yaml ] || {
		echo 'No data/dataset.yaml. Run the sample step, or add your own data first.' >&2
		exit 1
	}
	yolo=$(yolo_for "$2")
	# Start from Axis's checkpoint, already trained on COCO for this chip, so a
	# few hundred images and a short training are enough.
	weights=runs/${MODEL}_$2_coco.pt
	mkdir -p runs
	[ -f "$weights" ] || curl -fsSL -o "$weights" \
		"https://acap-ml-models.s3.amazonaws.com/yolov5/${MODEL}_$2_coco_640.pt"
	python "$yolo/train.py" --data data/dataset.yaml --weights "$weights" \
		--cfg "$yolo/models/$MODEL.yaml" --img "$IMG_SIZE" --epochs "$EPOCHS" --batch-size "$BATCH" \
		--project runs --name "$2" --exist-ok --workers 2
	;;
export)
	need_chip "${2:-}"
	yolo=$(yolo_for "$2")
	extra=()
	# The ARTPEC-8 DLPU needs one quantization scale per tensor, not per channel.
	[ "$2" = artpec8 ] && extra=(--per-tensor)
	python "$yolo/export.py" --weights "runs/$2/weights/best.pt" --include tflite --int8 \
		--img "$IMG_SIZE" --data data/dataset.yaml "${extra[@]}"
	mkdir -p out
	cp "runs/$2/weights/best-int8.tflite" "out/$2.tflite"
	python - "$2" <<'PY'
import sys, yaml
import tensorflow as tf
chip = sys.argv[1]
names = yaml.safe_load(open("data/dataset.yaml"))["names"]
names = [names[i] for i in sorted(names)] if isinstance(names, dict) else names
open("out/labels.txt", "w").write("\n".join(names) + "\n")
# The output is 8-bit: real value = (byte - zero_point) * scale. The app needs
# both numbers, so write them next to the model.
interpreter = tf.lite.Interpreter(model_path=f"out/{chip}.tflite")
inp = interpreter.get_input_details()[0]
out = interpreter.get_output_details()[0]
scale, zero_point = out["quantization"]
open(f"out/{chip}.txt", "w").write(f"{scale:.9g} {zero_point}\n")
print(f"Input {list(inp['shape'])} {inp['dtype'].__name__}, output {list(out['shape'])} {out['dtype'].__name__}")
print(f"Wrote out/{chip}.tflite, out/{chip}.txt (scale {scale:.6g}, zero point {zero_point}) and out/labels.txt ({len(names)} classes)")
PY
	;;
*)
	sed -n '3,11p' "$0" | sed 's/^# \{0,1\}//'
	exit 1
	;;
esac
