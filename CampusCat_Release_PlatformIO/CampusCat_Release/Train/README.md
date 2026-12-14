# Keras YOLOv2 学习资料

[keras-yolo2](keras-yolo2/) 收录了 Ngoc Anh Huynh 的 [experiencor/keras-yolo2](https://github.com/experiencor/keras-yolo2) 源码，版本为 [`8bc3fcdc123a`](https://github.com/experiencor/keras-yolo2/tree/8bc3fcdc123a5d6b9624ed4188e07b876b79dac5)。原项目采用 [MIT 许可证](keras-yolo2/LICENSE)。

建议先读 [逐步实现 YOLOv2 的笔记本](keras-yolo2/Yolo%20Step-by-Step.ipynb)，再对照 [训练配置](keras-yolo2/config.json) 和 [训练入口](keras-yolo2/train.py) 了解数据标注、锚框和训练流程。环境依赖和示例见[原项目说明](keras-yolo2/README.md)。

此目录用于学习目标检测。CampusCat 的 K210 端加载 [voc20_detect.kmodel](../K210/voc20_detect.kmodel)，目前尚未确认该模型的训练来源。
