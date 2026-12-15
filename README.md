# ESP32-C3 Edge Web Controller (C3Rover)

基于 **ESP32-C3 SuperMini** 的嵌入式边缘终端远程控制与状态遥测原型系统。设备以 Wi-Fi SoftAP（WPA2-PSK）模式运行内置轻量 HTTP `WebServer`，手机/PC 浏览器连接热点后即可通过响应式 H5 界面或键盘 `WASD` 下发实时运动指令、切换状态机、触发整活动作与四路电机自检。

---

## 默认热点与自定义方式

- **默认 Wi-Fi 名称（SSID）**：`DesktopRobot-C3`
- **默认 Wi-Fi 密码（WPA2-PSK）**：`123456789`
- **控制页地址**：`http://192.168.4.1/`（请使用 HTTP，勿使用 HTTPS）

> **自定义热点名称与密码**：拉取代码后，在编译烧录前直接修改 `desktop-robot.ino` 顶部的 `AP_SSID` 与 `AP_PASS` 常量即可（WPA2 密码长度需 ≥ 8 位）：
> ```cpp
> constexpr char AP_SSID[] = "DesktopRobot-C3";
> constexpr char AP_PASS[] = "123456789";
> ```

---

## 核心特性

- **ESP32-C3 SuperMini 射频稳连调优**：
  - 采用 **WPA2-PSK + 纯 `802.11b/g` + `20MHz` 带宽 + 信道 6 + `8.5 dBm`** 发射功率（规避 SuperMini 陶瓷天线高功率自激与 Open 热点兼容性断连）。
  - 固件在 `setup()` 最首行即硬拉低 `GPIO0~3`，最大限度抑制 `GPIO2` 启动引脚上电瞬时抖动与电池欠压重启。
- **工业级控制安全机制（心跳看门狗 + 序号防重放 + 断连锁存）**：
  - **700ms 心跳看门狗**：拖动摇杆或按键盘时每帧携带单调递增会话号 `sid` 与序号 `seq`；超过 `700ms` 未收到合法新帧或 Wi-Fi 客户端断开，立即切断电机输出。
  - **防陈旧指令重放**：服务端丢弃一切 `sid <= blockedMaxSid` 或乱序 `seq <= lastMoveSeq` 的滞后旧包，松手瞬间立即作废当前会话。
  - **断连安全锁存（Failsafe Latch）**：触发超时、断连或急停后进入锁定状态，网络恢复后**绝不自动续跑旧动作**，必须重新发起新一次拖动（带 `arm=1` 与新 `sid`）才可解锁；前端超时时立即清空待发队列并强制脱手。
- **软启动斜坡与三挡限速**：内置平滑加减速斜坡（`0 → 100%` 约 `220ms`）与最小起步占空比映射（急停仍瞬时归零），前端支持 **慢 50% / 中 75% / 快 100%** 三挡速度切换，降低 18650 电池起步压降。
- **拟人化 OLED 互动眼动与整活动作**：
  - SSD1306 OLED（分页 `yield()` 防阻塞 Wi-Fi）与网页双端同步显示：摇杆实时跟眼、自动眨眼、急停/锁定 `X_X` 晕眩眼、整活 `^_^` 跳动表情。
  - 支持休眠 / 小范围搜索 / 随意探索三种状态机，以及一键「转圈舞 / 摇头卖萌 / 扭一扭」整活动作。
- **实时遥测与硬件自检**：网页顶部实时显示上次 `ResetReason`（遇 `BROWNOUT` 自动高亮）、OLED 状态、连接数、往返延迟（`ms`），并提供一键 **四路 100% 满功率逐脚电机自检**（`/api/selftest`）。

---

## 硬件接线概览

| 模块 | 引脚 / 接口 | 说明 |
| :--- | :--- | :--- |
| 主控芯片 | ESP32-C3 SuperMini (4MB Flash) | Wi-Fi SoftAP + 内置 HTTP 服务 |
| 双路 H 桥驱动 | `GPIO3 / GPIO2`（左电机 `INT1 / INT2`）<br>`GPIO1 / GPIO0`（右电机 `INT3 / INT4`） | 4 路 PWM/GPIO 差速驱动控制 |
| 0.96" OLED (SSD1306) | `SDA=GPIO8`, `SCL=GPIO9`（支持自动反序探测） | I2C `0x3C` / `0x3D`，400kHz |

> **硬件稳定性提示**：
> - `GPIO2` 为 ESP32-C3 启动引脚，若重新打板/改线，建议将电机控制脚避开 `GPIO2/8/9`；
> - 电机与 ESP32 共用 18650 升压 5V 供电时，建议并联 `470uF~1000uF` 电解电容并在电机两端并 `0.1uF` 瓷片电容，抑制有刷电机 EMI 干扰与启动压降。

---

## HTTP API 说明

| 接口 | 方法 | 参数 | 说明 |
| :--- | :--- | :--- | :--- |
| `/` | `GET` | 无 | 返回内嵌 H5 移动端/PC 控制页 |
| `/api/status` | `GET` | 无 | 返回 JSON：`mode`, `modeName`, `remote`, `locked`, `speed`, `emote`, `selftest`, `dizzy`, `motorOutput`, `oled`, `resetReason`, `stations`, `uptime` |
| `/api/move` | `GET` | `x`, `y`, `sid`, `seq`, 可选 `arm=1`, `release=1` | 带会话序号与解锁标志的运动控制/心跳帧 |
| `/api/mode` | `GET` | `value` (`1=sleep`, `2=search`, `3=explore`) | 切换运行状态机并重置控制状态 |
| `/api/speed` | `GET` | `level` (`1=慢`, `2=中`, `3=快`) | 切换三挡速度上限 |
| `/api/emote` | `GET` | `name` (`spin` / `shake` / `wiggle`) | 触发一次性整活动作 |
| `/api/selftest` | `GET` | 无 | 逐路 100% 满功率硬件自检（`G3 → G2 → G0 → G1`） |
| `/api/stop` | `GET` | 无 | 一键紧急停止并进入安全锁止状态 |

---

## 编译与烧录

推荐使用 `arduino-cli`（ESP32 Core 3.x）。注意 Arduino 要求**工程目录名与主 `.ino` 文件名一致**（`desktop-robot/desktop-robot.ino`）：

```bash
# 克隆并重命名为与主 .ino 一致的目录名
git clone https://github.com/wangshilei862-bot/C3Rover.git desktop-robot
cd desktop-robot

# 编译固件
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .

# 烧录固件（将 <PORT> 替换为实际串口号，如 COM5 或 /dev/ttyACM0）
arduino-cli upload -p <PORT> --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .
```

### 连接使用步骤
1. 上电后手机/电脑连接 Wi-Fi 热点 **`DesktopRobot-C3`**，输入密码 **`123456789`**（若系统提示无互联网，请选择保持连接）。
2. 浏览器访问 `http://192.168.4.1/`（仅一台设备连接，避免多设备抢占或切换热点）。
3. 拖动摇杆或使用电脑键盘 `W/A/S/D`（方向键）控制运动，`空格` 或「紧急停止」按钮立即停机并锁定；断联 `0.7s` 自动安全锁死，重连后需重新拖动摇杆解锁。

---

## 目录结构

```text
.
├── desktop-robot.ino   # ESP32-C3 主固件：WPA2 SoftAP、心跳看门狗、安全锁存、软启动、自检与 API
├── web_ui.h            # 内嵌 PROGMEM H5 控制端（会话序号心跳、防重放脱手、三挡速、整活、WASD）
├── display.h           # SSD1306 OLED I2C 驱动（摇杆跟眼、眨眼、晕眩/跳舞表情、分页 yield）
├── docs/               # 硬件接线示意图（SVG）
└── README.md           # 项目说明文档
```
