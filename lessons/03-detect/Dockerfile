# Computer vision 3: detect objects with SSD MobileNet v2 (COCO) on the AI accelerator.
# Build it with ./build.sh in this folder, or with the two commands in the lesson.
ARG ARCH=aarch64
ARG SDK_VERSION=12.10.0
ARG UBUNTU_VERSION=24.04

FROM docker.io/axisecp/acap-native-sdk:${SDK_VERSION}-${ARCH}-ubuntu${UBUNTU_VERSION}

# A pretrained, 8-bit quantized SSD MobileNet v2 object detector (COCO, 80
# classes, numbered up to 90) from Google's Coral test data. Pinned to a commit and checked by SHA-256 so every
# build uses exactly the same model.
ARG MODEL_BASE=https://raw.githubusercontent.com/google-coral/test_data/104342d2d3480b3e66203073dac24f4e2dbb4c41
WORKDIR /opt/app/model
RUN curl -fsSL -o model.tflite "$MODEL_BASE/ssd_mobilenet_v2_coco_quant_postprocess.tflite" && \
    curl -fsSL -o labels.txt "$MODEL_BASE/coco_labels.txt" && \
    printf '%s\n' "42fb3d70ffb7bb37dd518f730f7be784b831c2078f30c497d0019cc2e987fa26  model.tflite" "dc183f003fc753c4c43fae6fdf7f387559449573f13fa32e517fb7453fd380f1  labels.txt" >SHA256SUMS && \
    sha256sum -c SHA256SUMS && rm SHA256SUMS

WORKDIR /opt/app
COPY app/ ./
# The manifest has placeholder vendor details. Set your own with
# VENDOR="Your Company" VENDOR_ID=<your Developer Mode vendorId> ./build.sh
ARG VENDOR
ARG VENDOR_ID
RUN if [ -n "$VENDOR" ]; then \
        jq --arg v "$VENDOR" '.acapPackageConf.setup.vendor = $v' manifest.json > m.tmp && mv m.tmp manifest.json; \
    fi && \
    if [ -n "$VENDOR_ID" ]; then \
        jq --arg id "$VENDOR_ID" '.acapPackageConf.setup.vendorId = $id' manifest.json > m.tmp && mv m.tmp manifest.json; \
    fi
# -a adds extra files (the model and labels) to the package.
RUN . /opt/axis/acapsdk/environment-setup* && \
    acap-build . -a model/model.tflite -a model/labels.txt
