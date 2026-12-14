# CampusCat 项目目录

项目按 A–E 成员职责归档，取消 Week 和 submissions 目录层级。阶段、日期和提交记录写在各自文档与证据索引中。

| 目录 | 内容 |
| --- | --- |
| [A/](A/) | 赵振翔：需求分析与驱动测试 |
| [B/](B/) | 曾崇豪：固件与接口实现 |
| [C/](C/) | 刘营鑫：仿真与 AI 实验 |
| [D/](D/) | 团队文档、成员信息与版本管理 |
| [E/](E/) | 现场调研与实物测试计划 |

## 固件入口

ESP32 固件位于 [B/CampusCatFeederESP32/](B/CampusCatFeederESP32/)，来自 `firmware/feeder-v1` 分支。Arduino 工程目录名与主 `.ino` 文件同名。

- [工程说明](B/CampusCatFeederESP32/README.md)：依赖、接线、编译和台架操作。
- [主程序](B/CampusCatFeederESP32/CampusCatFeederESP32.ino)：识别、称重和投喂控制。
- [安全策略测试](B/CampusCatFeederESP32/tests/safety_policy_test.cpp)：主机侧回归入口。
- [舵机台架程序](B/CampusCatFeederESP32/bench/ServoBenchESP32/ServoBenchESP32.ino)：独立台架入口。
- [原有验证报告](B/CampusCatFeederESP32/VALIDATION.md)：历史验证结果与未验证项。

## 提交约定

文档、数据和证据分别放入对应成员目录的 `docs/`、`data/` 和 `evidence/`。固件源码集中维护在 B 的工程目录，其他成员通过路径引用。

为每次修改创建独立分支，再提交 PR 合入 `main`。证据索引填写实际文件路径；提交号、测试结果和实测数据按实际情况记录。
