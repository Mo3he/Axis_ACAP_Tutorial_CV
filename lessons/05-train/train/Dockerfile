# Train a YOLOv5 detector for the ARTPEC-8 or ARTPEC-9 AI accelerator.
# Runs natively on x86-64 and ARM computers (no emulation), on the CPU.
FROM docker.io/library/python:3.11-slim-bookworm

RUN apt-get update && \
    apt-get install -y --no-install-recommends git curl libgl1 libglib2.0-0 && \
    rm -rf /var/lib/apt/lists/*

# YOLOv5 at the commit Axis tested, with Axis's patches for each chip kept
# next to it and applied when you choose a chip (see steps.sh).
ARG YOLOV5_COMMIT=95ebf68f92196975e53ebc7e971d0130432ad107
ARG AXIS=https://acap-ml-models.s3.amazonaws.com/yolov5
WORKDIR /opt
RUN git clone --quiet https://github.com/ultralytics/yolov5 && \
    git -C yolov5 checkout --quiet "$YOLOV5_COMMIT" && \
    curl -fsSL -o yolov5_artpec8.patch "$AXIS/yolov5_artpec8.patch" && \
    curl -fsSL -o yolov5_artpec9.patch "$AXIS/yolov5_artpec9.patch" && \
    curl -fsSL -o YOLOv5_LICENSE.txt "$AXIS/YOLOv5_LICENSE.txt"

# CPU-only PyTorch keeps the image small; the constraints file stops later
# installs from swapping it for the much larger GPU build. TensorFlow 2.13 is
# the newest the patched YOLOv5 exports with, and it needs NumPy 1.x.
RUN pip install --no-cache-dir --index-url https://download.pytorch.org/whl/cpu \
        torch==2.1.2 torchvision==0.16.2 && \
    pip freeze >/tmp/installed.txt && \
    grep -E '^(torch|torchvision)==' /tmp/installed.txt >/tmp/constraints.txt && \
    pip install --no-cache-dir -c /tmp/constraints.txt \
        numpy==1.24.3 "tensorflow-cpu==2.13.1; platform_machine == 'x86_64'" \
        "tensorflow==2.13.1; platform_machine == 'aarch64'" opencv-python-headless==4.8.1.78 \
        pandas==2.1.4 pyarrow==14.0.2 gitpython matplotlib Pillow psutil PyYAML \
        requests scipy thop tqdm seaborn py-cpuinfo && \
    pip install --no-cache-dir --no-deps ultralytics==8.0.232

# YOLOv5 checks its requirements when it starts, and would install
# opencv-python (it doesn't recognize the headless build) with NumPy 2, which
# breaks TensorFlow. Everything it needs is already here.
ENV YOLO_AUTOINSTALL=false

COPY steps.sh sample_data.py prepare_data.py /opt/
WORKDIR /work
ENTRYPOINT ["/opt/steps.sh"]
