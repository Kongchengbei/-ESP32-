# ESP32 驱动工程验证报告

日期：2026-10-13

工程目录：`02_驱动工程/CampusCatFeederESP32/`

## 工具和依赖

- Arduino CLI 1.5.1，Espressif Arduino-ESP32 core 3.3.12，板型 FQBN `esp32:esp32:esp32`（ESP32 Dev Module）。
- HUSKYLENS Arduino 库基于官方仓库 commit `6051643d783190bf5118e61f42554db4b79568a2`，`library.properties` version 1.0.1。为通过现代编译器并保持正确的 byte-swap 实现，随包源代码包含本地兼容修补，详见 `CampusCatFeederESP32/ThirdPartyNotices.md`。
- Context7 MCP 工具在本次环境中不可用。核对 Arduino-ESP32 LEDC API、DFRobot SEN0305 Serial 9600 UART 示例与固定版本官方源代码；链接列在 README。

## 自动化验证

主 sketch 目标编译成功：

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all CampusCatFeederESP32
```

报告输出：335,047 bytes Flash（25%，最大 1,310,720）；24,376 bytes 全局 RAM（7%，剩余 303,304 / 最大 327,680）。

独立舵机 bench sketch 目标编译成功：

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all CampusCatFeederESP32/bench/ServoBenchESP32
```

报告输出：278,471 bytes Flash（21%）；22,328 bytes 全局 RAM（6%，剩余 305,352 / 最大 327,680）。

纯主机安全策略测试通过：

```sh
g++ -std=c++17 -Wall -Wextra -Werror CampusCatFeederESP32/tests/safety_policy_test.cpp -o /tmp/campuscat-safety-test
/tmp/campuscat-safety-test
```

上述命令从 `02_驱动工程/` 执行；CLI 需要预先安装 `esp32:esp32@3.3.12`。

它覆盖 `millis()` 回绕期限、配置门限参数化、不同投粮验收窗、布防按钮短按/中段/长按动作、按键必须释放才能布防和投喂期间禁止配置命令。它不执行 ESP32 外设、HUSKYLENS 协议或传感器模拟。

## 未验证项与边界

- 没有连接实体 ESP32、HUSKYLENS、HX711、负载传感器、舵机或挡门；没有烧录、实时串口通信、出粮、供电稳定性或长期运行测试。
- 500 ms 关门是软件主循环期限，不是独立硬件定时器保证。故障时软件会发关闭 PWM，但舵机掉电或机构卡住时无法保证物理闭合。
- 食盆被猫触碰、吃粮或台面震动都会改变称重读数。需要按 README 的顺序在空载、少量粮、人工扰动和断开通信条件下逐步验收；猫识别是否可靠、重量窗口是否适合实际安装都未现场确认。
- HUSKYLENS Object Recognition 的类别 ID 必须由用户在设备上学习并查看；类别识别不提供单只猫身份或置信度保证。项目没有部署训练模型，也未实现 Wi-Fi、MQTT、RFID 或远程看板。
