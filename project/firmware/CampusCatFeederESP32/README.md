# CampusCatFeederESP32

ESP32-WROOM-32E 展示样机的 Arduino IDE 工程。ESP32 读取食盆 HX711、通过 UART 读取 HUSKYLENS SEN0305，并以有限时长驱动 FS90 挡粮门。HUSKYLENS K210 使用设备内置的 Object Recognition 功能；工程不训练或部署自定义模型。实际猫类的学习与类别 ID 需先在 HUSKYLENS 上设置。

此工程是供台架验证的原型控制程序。它不能证明机构安全、舵机扭矩、供电余量、猫识别准确率或实际出粮稳定性。首次上粮前完成本 README 的台架验收。通电后不会自动布防或投喂。GPIO27 按键没有 LED 或蜂鸣器等布防反馈；先连接 USB 查看预检日志，确认实体按钮操作和硬件状态，再切换到充电宝演示。

## 工程与依赖

- 主 sketch：`CampusCatFeederESP32.ino`；Arduino IDE 2.x 打开此目录或此 `.ino`。
- 板卡：ESP32-WROOM-32E 完整开发板；Arduino IDE Boards Manager 安装 `esp32 by Espressif Systems`，目标 core 固定为 **3.3.12**。选择 `ESP32 Dev Module`，CPU 为 ESP32。
- 官方 HUSKYLENS Arduino API 文件已随工程放在 `src/HUSKYLENS/`，来自 [HuskyLens/HUSKYLENSArduino](https://github.com/HuskyLens/HUSKYLENSArduino) commit `6051643d783190bf5118e61f42554db4b79568a2`（`library.properties` version 1.0.1）。无需再安装同名库。
- HX711 采样与舵机 PWM 在本工程实现；没有额外运行时库依赖。舵机 PWM 使用 Arduino-ESP32 3.x `ledcAttach()` / `ledcWrite()` API。
- USB 串口终端设为 115200 baud、换行可选。HUSKYLENS 独占 `Serial2`，9600 baud、8N1。

### 安装及编译

Arduino IDE 2.x：Boards Manager 安装 Espressif ESP32 core 3.3.12，选择 `ESP32 Dev Module`，打开工程主 `.ino`，编译并上传。首次烧录用电脑 Type-C 数据线；拔电脑后换充电宝独立供电。ESP32 USB 串口只用于配置、查看状态；演示断开电脑后可用 GPIO27 实体按键布防。

命令行（已安装 arduino-cli 且配置 Espressif package index）：

```sh
arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core install esp32:esp32@3.3.12 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli compile --fqbn esp32:esp32:esp32 --warnings all CampusCatFeederESP32
```

注意 `CampusCatFeederESP32` 文件夹名必须与主 `.ino` 同名。独立台架舵机脚本在 `bench/ServoBenchESP32/ServoBenchESP32.ino`，需单独打开和上传到同一块 ESP32。先断粮、拆开舵机与闸门连杆，再烧录和检查。

纯主机安全策略回归：从工程目录运行 `g++ -std=c++17 -Wall -Wextra -Werror tests/safety_policy_test.cpp -o /tmp/campuscat-safety-test && /tmp/campuscat-safety-test`。这不替代 Arduino-ESP32 目标编译或实物台架验证。

## 接线

| 模块 | ESP32 / 电源 |
|---|---|
| HX711 DOUT | GPIO32 |
| HX711 SCK | GPIO33 |
| HUSKYLENS TX | GPIO16 / ESP32 RX2 |
| HUSKYLENS RX | GPIO17 / ESP32 TX2 |
| FS90 信号 | GPIO26 |
| 常开瞬时按键一端 | GPIO27 |
| 常开瞬时按键另一端 | GND |

HX711 使用兼容 3.3 V 逻辑的模块，接 ESP32 3V3/GND。负载传感器四线依传感器资料接 HX711 E+/E-/A+/A-。HUSKYLENS 按其 UART 接口资料接独立 USB 5 V 供电，TX/RX 交叉；ESP32、HUSKYLENS、舵机共地。舵机单独走充电宝 5 V 支路，不能从 ESP32 GPIO 或 3V3 脚取电。按键 GPIO27 只接 GND，禁止连 5 V。

ESP32 Type-C 烧录/调试时由电脑供电；展示时由充电宝供电。HUSKYLENS 与舵机分别由独立 5 V 分支供电。避免同时把电脑 USB 和外部 5 V 接到 ESP32，除非具体开发板明确允许。给舵机电源加合适去耦；电容不能替代具备足够峰值电流的电源。

## 上电安全与实体按钮

GPIO27 配置内部上拉，40 ms 去抖。上电默认失能，舵机先输出关闭位置脉冲。按键按下沿立即解除布防并关门；释放时若按住至少 2 秒，且标定、HX711、HUSKYLENS、类别 ID 等预检通过，才为本次开机布防。短按少于 1 秒是停机；按住 1–2 秒也停机但不布防。故障锁存期间按键不能清故障。USB `arm` 可用于调试，但要求实体按键已释放；上电/复位后仍需再次布防。

启动时保持按键按下不会自动布防。投粮过程中按键停止会立即关门并锁存故障，检查机构后通过 USB `resetfault` 清除；然后仍需再次布防。若断开电脑后触发了故障锁存，需要重新连接 USB 查看/复位，之后再拔线展示。

## USB 串口命令

每条命令回车提交，不区分大小写。

| 命令 | 行为 |
|---|---|
| `help` | 列出命令 |
| `status` | 查看状态、标定参数、猫 ID、重量与本次开机额度 |
| `observe` / `observe off` | 失能状态下只读打印每条 HUSKYLENS 结果的 ID、中心坐标和框宽高；此模式不投粮，故障或布防时拒绝观察 |
| `tare` | 空食盆且静止时取当前 HX711 原始读数为零点，并清除有效标定状态 |
| `cal <known_grams>` | 先 `tare`，再将已知砝码置于食盆上，输入砝码克数；系数保存到 ESP32 NVS |
| `catid <1..255>` | 保存 HUSKYLENS 屏幕当前 Object Recognition 已学习猫类别对应的 ID；工程没有默认猫 ID |
| `arm` | 满足预检后仅为本次上电布防 |
| `disarm` | 解除布防并尝试关门 |
| `resetfault` | 仅清故障，不会布防；需先查明并处理故障 |

`tare` 和 `cal` 修改标定后会解除布防。不要把示例值当作实测系数；砝码标定后应使用另一个已知质量检查误差，并再次开机检查参数仍可读。NVS 中保存零点、比例系数和 cat ID；布防状态不保存。

## 识别及投粮限制

启动或失联恢复时程序请求 HUSKYLENS 切换到 `ALGORITHM_OBJECT_RECOGNITION`。在 HUSKYLENS 屏幕确认模式并在设备上学习猫类别；学习结果中的类别 ID 由用户通过 `catid` 配置。配置前可在 USB 终端输入 `observe` 观察 ID、中心坐标及框宽高，输入 `observe off` 停止；它不输出 confidence 字段（官方结果协议未提供此工程所用 API 的置信度）。识别必须连续命中 3 次。这里配置的是“猫”这个类别 ID，不识别某一只具体猫；类别配置不等于识别准确率保证，现场视野、光照及背景需测试。

默认策略：识别确认后，如果食盆重量低于 40 g 且其余条件通过，则短暂开门。固件在主循环检查 500 ms 软件期限，到期后发关门脉冲；任务调度和通信可能延后检查，因此这不是硬件级精准定时保证。等待重量稳定后，只接受 1–30 g 增量，超时或不合理增量锁定故障。标定后的软件重量范围为 -20 至 1000 g；这只是软件异常值判断，不代表硬件过载保护。每次启动最多 4 次投喂、累计开门 2 秒、舵机切换不超过 10 次，投喂后冷却 120 秒。每次启动须重新按键布防。限制值集中在 `src/FeederConfig.h`，机械联动前须依台架结果调整。

舵机角度由关闭脉宽 900 µs、开启脉宽 1650 µs 表达（50 Hz）；固件只接受 500–2400 µs 范围。该边界不是 FS90 的安全极限值或机械保证值。先脱开闸门连杆验证舵机方向和行程，再连接轻载挡门逐步检查夹粮、卡滞、舵机过热及断电位置。需要变更时只调整 `SERVO_CLOSED_US` / `SERVO_OPEN_US` 并重新烧录，勿直接增大脉宽来克服卡门。

HX711 数据超过 2 秒未更新、运行中 HUSKYLENS 连续 3 次请求失败、投喂验证不稳定、标定后的软件重量超出 -20..1000 g 或资源额度耗尽时，程序关闭门并锁定。HUSKYLENS 离线会每 5 秒尝试重新握手和请求 Object Recognition 模式，但错误锁定后不会自动布防。舵机供电断开、机械卡死或舵机本身失效时，软件不能保证闸门物理闭合；限位、弹簧复位或独立硬件关断需由后续机械安全设计解决。

此版没有实现 Wi-Fi、MQTT 或远程看板；ESP32-WROOM-32E 芯片的无线能力不代表应用功能已经接入。

## 台架验收顺序

1. 断开粮仓与挡门连杆，只接控制板、HX711/HUSKYLENS 及舵机，先烧录后上电，确认开机为 `LOCKED` 且舵机向关闭位置动作。
2. 单舵机检查可先烧录 `bench/ServoBenchESP32/ServoBenchESP32.ino`。输入 `open` 会立即发开启脉冲，主循环按 500 ms 软件期限关闭；输入 `close` 随时关闭。期限不是硬件级精准定时保证。更换脉宽时保持脱开连杆。该脚本不检查电流，不适合挂载粮仓。
3. HX711 空盆静置时输入 `tare`，加已知质量后输入 `cal <克数>`；再换独立砝码检验误差，且开机重启后 `status` 确认标定持久化。至少五个连续样本的跨度应小于 3 g 才认定稳定；该标准需按传感器安装实测调整。
4. 在 HUSKYLENS 上选 Object Recognition、学习猫类别并观察屏幕 ID。串口配置同一 ID，用目标和非目标各做多轮检查，确认只有目标类别连续命中才进入投粮状态。未通过则保持 disarmed。
5. 用空粮仓和低阻力挡门进行少量测试，称量食盆出粮前后差值；检查关门时间、1–30 g 判定窗、冷却、每次启动额度、通信断开时故障锁定。人工扰动食盆会影响重量判断，测试时不能把食盆或台面振动当作算法已识别。
6. 整机同时运行视觉和舵机，记录 5 V 电压、复位/掉电、舵机温升及结构夹粮。5 分钟展示前完成连续试运行。所有上述步骤待用户实物台架验证，本仓库交付没有进行现场硬件测试。

进食时猫可能碰动或取走食物，使重量下降或波动。本程序将稳定窗口或增量验证失败锁定为故障，不能把它视为猫在位检测，也不能证明出粮量准确。禁止在未完成台架和机械验收的情况下让猫接触开放原型。

## 文件及依赖来源

- 主控制逻辑：`CampusCatFeederESP32.ino`
- GPIO、超时、阈值和额度：`src/FeederConfig.h`
- HX711 时钟/数据采集：`src/Hx711Reader.*`
- LEDC 舵机 PWM：`src/ServoGate.*`
- 官方 HUSKYLENS 库：`src/HUSKYLENS/`（固定 commit 同上）
- 独立舵机台架脚本：`bench/ServoBenchESP32/ServoBenchESP32.ino`
- 编译和主机策略验证记录：`VALIDATION.md`（同内容另存于 `02_驱动工程/验证报告_ESP32驱动.md`）

文档核对来源：Arduino-ESP32 [LEDC API](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/ledc.html)（当前文档标记 core 3.3.12）；DFRobot [SEN0305 UART 示例](https://wiki.dfrobot.com/sen0305/docs/22762)（Serial 9600）；[HUSKYLENS Arduino API](https://github.com/HuskyLens/HUSKYLENSArduino)。当前环境未提供 Context7 MCP callable，因此核对了上述官方文档和固定 Git commit；以实际依赖文档为准。
