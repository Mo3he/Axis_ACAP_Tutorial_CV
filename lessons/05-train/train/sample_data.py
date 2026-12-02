"""Download the sample dataset and write it in the layout YOLOv5 trains on.

The sample is "Hard Hats" by Roboflow Universe Projects (CC BY 4.0), from
https://universe.roboflow.com/roboflow-universe-projects/hard-hats-fhbh5,
via the Hugging Face copy keremberke/hard-hat-detection. One file, pinned to
a fixed revision, holds 2001 labeled 640x640 pictures; a random subset of
them is used so training on a laptop CPU stays short.

    python sample_data.py data        (SAMPLE_SIZE=600 by default)
"""

import io
import os
import random
import sys
import urllib.request

import pyarrow.parquet as pq
from PIL import Image

URL = (
    "https://huggingface.co/datasets/keremberke/hard-hat-detection/resolve/"
    "69498661997070221a50fd4783c184eaf1880503/full/test/0000.parquet"
)
NAMES = ["hardhat", "no-hardhat"]

out = sys.argv[1] if len(sys.argv) > 1 else "data"
size = int(os.environ.get("SAMPLE_SIZE", "600"))
cache = os.path.join(out, "hard-hat-test.parquet")
os.makedirs(out, exist_ok=True)
if not os.path.exists(cache):
    print("Downloading the sample dataset (115 MB)...")
    urllib.request.urlretrieve(URL, cache + ".part")
    os.rename(cache + ".part", cache)

rows = pq.read_table(cache).to_pylist()
random.Random(1).shuffle(rows)
rows = rows[:size]
split = int(len(rows) * 0.8)

counts = [0] * len(NAMES)
for i, row in enumerate(rows):
    part = "train" if i < split else "val"
    os.makedirs(f"{out}/images/{part}", exist_ok=True)
    os.makedirs(f"{out}/labels/{part}", exist_ok=True)
    image = Image.open(io.BytesIO(row["image"]["bytes"])).convert("RGB")
    w, h = image.size
    image.save(f"{out}/images/{part}/{i:04d}.webp", quality=90)
    # YOLO labels: one line per object, "class x_center y_center width height",
    # all as fractions of the picture. The source boxes are x, y, w, h in pixels.
    lines = []
    for (x, y, bw, bh), cls in zip(row["objects"]["bbox"], row["objects"]["category"]):
        lines.append(f"{cls} {(x + bw / 2) / w:.6f} {(y + bh / 2) / h:.6f} {bw / w:.6f} {bh / h:.6f}")
        counts[cls] += 1
    with open(f"{out}/labels/{part}/{i:04d}.txt", "w") as f:
        f.write("\n".join(lines) + "\n" if lines else "")

with open(f"{out}/dataset.yaml", "w") as f:
    f.write(f"path: /work/{out}\ntrain: images/train\nval: images/val\nnames:\n")
    f.writelines(f"  {i}: {n}\n" for i, n in enumerate(NAMES))

print(f"{split} training and {len(rows) - split} validation pictures in {out}/")
print("Objects: " + ", ".join(f"{n} {c}" for n, c in zip(NAMES, counts)))
