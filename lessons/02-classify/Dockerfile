# Computer vision 2: classify what the camera sees with MobileNetV2 on the AI accelerator.
# Build it with ./build.sh in this folder, or with the two commands in the lesson.
ARG ARCH=aarch64
ARG SDK_VERSION=12.10.0
ARG UBUNTU_VERSION=24.04

FROM docker.io/axisecp/acap-native-sdk:${SDK_VERSION}-${ARCH}-ubuntu${UBUNTU_VERSION}

# A pretrained, 8-bit quantized MobileNetV2 (ImageNet, 1000 classes) from
# Google's Coral test data. Pinned to a commit and checked by SHA-256 so every
# build uses exactly the same model.
ARG MODEL_BASE=https://raw.githubusercontent.com/google-coral/test_data/104342d2d3480b3e66203073dac24f4e2dbb4c41
WORKDIR /opt/app/model
RUN curl -fsSL -o model.tflite "$MODEL_BASE/mobilenet_v2_1.0_224_quant.tflite" && \
    curl -fsSL -o labels.txt "$MODEL_BASE/imagenet_labels.txt" && \
    curl -fsSL -o LICENSE-models.txt "$MODEL_BASE/LICENSE" && \
    printf '%s\n' "7aad0c74c5e3c06e5eb3c827e13304fdd68a83da6087d92ee169c24ff9fd4776  model.tflite" "b8aaeb5630c62626a7d124a05c0e14230a7ffdd2136a31d0190a4fb71c1d82f1  labels.txt" "f9946796a8a5bd5981565142fa42e3b0cc36aef6f80e86beaf5905b3c0fef1b5  LICENSE-models.txt" >SHA256SUMS && \
    sha256sum -c SHA256SUMS && rm SHA256SUMS

WORKDIR /opt/app
COPY app/ ./
# The camera shows the package's LICENSE file, so the model's source and
# license are added to it, after the app's own license.
RUN { cat LICENSE; \
      printf '\n\n==== Third-party software in this package ====\n\n'; \
      printf '%s\n' "model/: MobileNetV2, 8-bit quantized, trained on ImageNet, with its ImageNet labels, by Google, from the Coral test data." \
        "Source: https://github.com/google-coral/test_data/tree/${MODEL_BASE##*/}" \
        "License: Apache License 2.0, below."; \
      echo; cat model/LICENSE-models.txt; } > LICENSE.full && \
    mv LICENSE.full LICENSE && rm model/LICENSE-models.txt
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
