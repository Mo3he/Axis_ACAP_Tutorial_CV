"""Turn a folder of labeled pictures into the layout YOLOv5 trains on.

    python prepare_data.py raw data

raw/ holds:

- the pictures, in any common format
- one .txt label file per picture, with the same name (YOLO format, as
  makesense.ai exports it)
- classes.txt, with one class name per line, in class-number order

Pictures without a label file are kept as "nothing here" examples, which
helps the model learn what not to detect. One picture in five goes to
validation.
"""

import os
import random
import shutil
import sys

src, out = sys.argv[1], sys.argv[2]
names_file = os.path.join(src, "classes.txt")
if not os.path.exists(names_file):
    sys.exit(f"Missing {names_file}: one class name per line, in class-number order")
names = [n.strip() for n in open(names_file) if n.strip()]

# Everything that isn't a label file (or hidden) is a picture.
pictures = sorted(
    f for f in os.listdir(src) if not f.endswith(".txt") and not f.startswith(".") and os.path.isfile(os.path.join(src, f))
)
if not pictures:
    sys.exit(f"No pictures in {src}/")
random.Random(1).shuffle(pictures)
split = max(1, len(pictures) // 5)

counts = [0] * len(names)
for i, picture in enumerate(pictures):
    part = "val" if i < split else "train"
    stem = os.path.splitext(picture)[0]
    os.makedirs(f"{out}/images/{part}", exist_ok=True)
    os.makedirs(f"{out}/labels/{part}", exist_ok=True)
    shutil.copy(os.path.join(src, picture), f"{out}/images/{part}/{picture}")
    label = os.path.join(src, stem + ".txt")
    lines = [l.strip() for l in open(label)] if os.path.exists(label) else []
    lines = [l for l in lines if l]
    for line in lines:
        cls = int(line.split()[0])
        if cls >= len(names):
            sys.exit(f"{label}: class {cls}, but classes.txt has only {len(names)} names")
        counts[cls] += 1
    with open(f"{out}/labels/{part}/{stem}.txt", "w") as f:
        f.write("\n".join(lines) + ("\n" if lines else ""))

with open(f"{out}/dataset.yaml", "w") as f:
    f.write(f"path: /work/{out}\ntrain: images/train\nval: images/val\nnames:\n")
    f.writelines(f"  {i}: {n}\n" for i, n in enumerate(names))

print(f"{len(pictures) - split} training and {split} validation pictures in {out}/")
print("Objects: " + ", ".join(f"{n} {c}" for n, c in zip(names, counts)))
