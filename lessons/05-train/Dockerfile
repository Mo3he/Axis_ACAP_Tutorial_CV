# Computer vision 5: run your own YOLOv5 detector on the AI accelerator.
# Build it with ./build.sh in this folder, or with the two commands in the lesson.
ARG ARCH=aarch64
ARG SDK_VERSION=12.10.0
ARG UBUNTU_VERSION=24.04

FROM docker.io/axisecp/acap-native-sdk:${SDK_VERSION}-${ARCH}-ubuntu${UBUNTU_VERSION}

WORKDIR /opt/app
COPY app/ ./
# The camera shows the package's LICENSE file, so the models' source, the
# training data's credit and the models' license are added to it, after the
# app's own license.
RUN { cat LICENSE; \
      printf '\n\n==== Third-party software in this package ====\n\n'; \
      printf '%s\n' \
        "model/artpec8.tflite, model/artpec9.tflite: YOLOv5n hard hat detectors, trained" \
        "for this tutorial from YOLOv5 by Ultralytics with Axis's patches for ARTPEC-8 and" \
        "ARTPEC-9. They are licensed under the GNU AGPL 3.0, below." \
        "" \
        "Their source: the training kit in lessons/05-train/train of" \
        "https://github.com/Mo3he/Axis_ACAP_Tutorial_CV, which builds them from" \
        "https://github.com/ultralytics/yolov5 (commit 95ebf68f92196975e53ebc7e971d0130432ad107)" \
        "and https://github.com/AxisCommunications/axis-model-zoo/blob/main/docs/yolov5.md" \
        "" \
        "Training data: the Hard Hats dataset by Roboflow Universe Projects," \
        "https://universe.roboflow.com/roboflow-universe-projects/hard-hats-fhbh5," \
        "licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/)." \
        ""; \
      cat model/YOLOv5_LICENSE.txt; } > LICENSE.full && \
    mv LICENSE.full LICENSE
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
# -a adds extra files to the package: every file in app/model/, which holds
# the trained models (one per chip), their output scales and the labels.
RUN . /opt/axis/acapsdk/environment-setup* && \
    set -- && for f in model/*; do set -- "$@" -a "$f"; done && \
    acap-build . "$@"
