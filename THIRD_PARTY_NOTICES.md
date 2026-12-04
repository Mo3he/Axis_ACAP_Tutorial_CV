# Third-party notices

The lesson packages (`.eap`) contain code from this repository and, in lessons 2 to 4, a pre-trained model with its labels file. They link at run time against libraries that are part of AXIS OS (GLib, VDO, larod, axparameter, axevent), which are not distributed here.

## Models and labels in the packages

Downloaded by each lesson's `Dockerfile` from a pinned commit of [google-coral/test_data](https://github.com/google-coral/test_data) and checked with SHA-256, with that repository's Apache-2.0 license. Where they come from and the license text are added to the package's `LICENSE`, which the camera shows.

| Component | Lessons | License |
| --- | --- | --- |
| MobileNetV2 (`mobilenet_v2_1.0_224_quant.tflite`, ImageNet) and `imagenet_labels.txt` | 2 | Apache-2.0 |
| SSD MobileNet v2 (`ssd_mobilenet_v2_coco_quant_postprocess.tflite`, COCO) and `coco_labels.txt` | 3, 4 | Apache-2.0 |

The models were trained by Google on the ImageNet and COCO datasets. See the [Coral model page](https://coral.ai/models/) for details.

## Lesson 5: YOLOv5

| Component | License | Use |
| --- | --- | --- |
| [YOLOv5](https://github.com/ultralytics/yolov5) by Ultralytics, commit `95ebf68f` | AGPL-3.0 | Training and export, downloaded into the training container |
| Axis YOLOv5 patches and COCO checkpoints for ARTPEC-8 and ARTPEC-9, from the [Axis Model Zoo](https://github.com/AxisCommunications/axis-model-zoo/blob/main/docs/yolov5.md) | AGPL-3.0 | Applied to YOLOv5; the starting point for training |
| The trained models in `lessons/05-train/app/model/` (`artpec8.tflite`, `artpec9.tflite`) | AGPL-3.0 | Included in lesson 5's package; the package's `LICENSE`, which the camera shows, says where their source is and has the AGPL text, also as `model/YOLOv5_LICENSE.txt` |
| [Hard Hats dataset](https://universe.roboflow.com/roboflow-universe-projects/hard-hats-fhbh5) by Roboflow Universe Projects, via [keremberke/hard-hat-detection](https://huggingface.co/datasets/keremberke/hard-hat-detection) | CC BY 4.0 | Sample training data, downloaded by `train.sh sample`; the models above were trained on 480 of its pictures |
| PyTorch, TensorFlow, OpenCV and other Python packages in the training container | BSD, Apache-2.0 and similar | Training only, not distributed |

## Used to build the lessons

| Component | License | Use |
| --- | --- | --- |
| [AXIS ACAP Native SDK](https://github.com/AxisCommunications/acap-native-sdk) container image | Axis license terms | Compiler, libraries and `acap-build`, downloaded at build time |

## Used to build the website (development only, not distributed)

| Component | License |
| --- | --- |
| [marked](https://github.com/markedjs/marked) | MIT |
| [Playwright](https://github.com/microsoft/playwright) | Apache-2.0 |
| [sharp](https://github.com/lovell/sharp) | Apache-2.0 |

## References

The lesson code was written for this tutorial. The VDO, larod and preprocessing patterns follow the [ACAP Native SDK examples](https://github.com/AxisCommunications/acap-native-sdk-examples) (Apache-2.0), which are recommended further reading.
