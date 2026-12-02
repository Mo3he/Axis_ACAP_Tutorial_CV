# Third-party notices

The lesson packages (`.eap`) contain code from this repository and, in lessons 2 to 4, a pre-trained model with its labels file. They link at run time against libraries that are part of AXIS OS (GLib, VDO, larod, axparameter, axevent), which are not distributed here.

## Models and labels in the packages

Downloaded by each lesson's `Dockerfile` from a pinned commit of [google-coral/test_data](https://github.com/google-coral/test_data) and checked with SHA-256.

| Component | Lessons | License |
| --- | --- | --- |
| MobileNetV2 (`mobilenet_v2_1.0_224_quant.tflite`, ImageNet) and `imagenet_labels.txt` | 2 | Apache-2.0 |
| SSD MobileNet v2 (`ssd_mobilenet_v2_coco_quant_postprocess.tflite`, COCO) and `coco_labels.txt` | 3, 4 | Apache-2.0 |

The models were trained by Google on the ImageNet and COCO datasets. See the [Coral model page](https://coral.ai/models/) for details.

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
