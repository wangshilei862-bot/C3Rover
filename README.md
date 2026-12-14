# ESP32-C3 Edge Web Controller

基于 **ESP32-C3** 的嵌入式边缘终端远程控制与状态遥测原型系统。设备以 Wi-Fi SoftAP 模式运行内置轻量 HTTP `WebServer`，手机/PC 浏览器连接热点后即可通过响应式 H5 控制界面下发实时运动指令、切换状态机并查看运行状态。

---

## 核心特性

- **零外部依赖 SoftAP + 内置 WebServer**：设备开机自动建立热点（默认网关 `192.168.4.1`），H5 控制端直接压缩内嵌于固件 `PROGMEM`，无需外网或额外后端服务器。
- **RESTful HTTP JSON 接口**：提供状态查询、运动控制、模式切换与一键急停 4 组接口，所有响应显式关闭长连接（`Connection: close`）与缓存（`no-store`），避免移动端浏览器 Keep-Alive 占死单线程服务。
- **双保险安全与容错机制**：
  - **控制指令超时急停（1200ms Failsafe）**：固件主循环基于 `millis()` 监测远程控制帧超时（含开机初始标志位边界保护），手机断联或松手超过 `1200ms` 自动切断电机 PWM 输出。
  - **前端请求节流与防重入锁**：移动端虚拟摇杆以 `70ms` 节流下发，配合 `in-flight` 锁、`AbortController(800ms)` 超时及最新指令合并，防止高频触控打爆嵌入式 Socket 队列。
  - **电机安全宏开关**：通过 `ENABLE_MOTOR_OUTPUT` 宏一键切换“安全联调模式”与“电机使能模式”。
  - **开机复位原因诊断**：启动时经串口输出 `esp_reset_reason()`（可快速定位供电欠压 `BROWNOUT` 或软件重启）。
- **状态机与 OLED 状态联动**：内置休眠（`sleep`）、小范围搜索（`search`）、自主探索（`explore`）3 种状态机，并驱动 SSD1306 I2C OLED 按状态变化按需刷新（静态休眠页零无效 I2C 刷屏）。

---

## 硬件接线概览

| 模块 | 引脚 / 接口 | 说明 |
| :--- | :--- | :--- |
| 主控芯片 | ESP32-C3 (4MB Flash) | Wi-Fi SoftAP + 内置 HTTP 服务 |
| 双路 H 桥驱动 | `GPIO3 / GPIO2`（左电机）<br>`GPIO1 / GPIO0`（右电机） | 4 路 PWM/GPIO 差速驱动控制 |
| 0.96" OLED (SSD1306) | `SDA=GPIO8`, `SCL=GPIO9`（支持自动反序探测） | I2C `0x3C` / `0x3D`，400kHz |

> **硬件稳定性提示**：若电机与 ESP32-C3 共用电池供电，建议在电机电源端独立供电或并联 `470uF~1000uF` 电解电容，避免电机启动电流尖峰引发 ESP32 欠压重启（可通过串口 `ResetReason=BROWNOUT` 快速确认）。

---

## HTTP API 说明

| 接口 | 方法 | 参数 | 返回示例与说明 |
| :--- | :--- | :--- | :--- |
| `/` | `GET` | 无 | 返回内嵌 H5 移动端控制页 |
| `/api/status` | `GET` | 无 | 返回 JSON：`mode`, `modeName`, `remote`, `x`, `y`, `motorOutput`, `oled`, `stations`, `uptime` |
| `/api/move` | `GET` | `x` (`-1~1`), `y` (`-1~1`), 可选 `release=1` | 下发摇杆控制量并刷新 `1200ms` Failsafe 计时器；`release=1` 立即释放接管并停机 |
| `/api/mode` | `GET` | `value` (`1=sleep`, `2=search`, `3=explore`) | 切换运行状态机并重置控制状态 |
| `/api/stop` | `GET` | 无 | 一键紧急停止：立即切断电机输出并切回 `sleep` 模式 |

---

## 编译与烧录

推荐使用 `arduino-cli`（ESP32 Core 3.x）进行命令行编译与烧录：

```bash
# 编译固件
arduino-cli compile --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .

# 烧录固件（将 <PORT> 替换为实际串口号，如 COM3 或 /dev/ttyACM0）
arduino-cli upload -p <PORT> --fqbn esp32:esp32:esp32c3:CDCOnBoot=cdc .
```

### 连接使用步骤
1. 上电后手机/电脑连接 Wi-Fi 热点 `DesktopRobot-C3`（若提示无互联网，选择保持连接）。
2. 浏览器访问 `http://192.168.4.1/`（使用 HTTP，勿使用 HTTPS）。
3. 拖动摇杆控制运动，松手或断联 `1.2s` 自动停止；点击**紧急停止**立即切回休眠模式。

---

## 目录结构

```text
.
├── desktop-robot.ino   # ESP32-C3 主固件：SoftAP、WebServer、HTTP API、状态机与 Failsafe
├── web_ui.h            # 内嵌 PROGMEM 响应式 H5 控制端（节流 + 防重入锁 + 超时控制）
├── display.h           # SSD1306 OLED I2C 驱动与状态图标渲染
├── docs/               # 硬件接线示意图（SVG）
└── README.md           # 项目说明文档
```
