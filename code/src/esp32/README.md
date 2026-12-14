# 电报机 BLE 键盘

目标模组为 ESP32-C3-MINI-1-N4X（4 MB Flash），工程目标为 `esp32c3`，使用 ESP-IDF v5.5.2 和 NimBLE。用 VS Code 单独打开本目录。本机已配置对应 ESP-IDF 路径。换电脑时通过 Espressif Installation Manager 安装 v5.5.2，再在 VS Code 命令面板执行 **ESP-IDF: Select Current ESP-IDF Version**。

## 编译

在 VS Code 中执行 **ESP-IDF: Build Your Project**，或在 ESP-IDF 终端进入本目录执行 `idf.py build`。目标和 4 MB Flash 设置从 `sdkconfig.defaults` 读取，编译产物为 `build/telegraph_keyboard.bin`。

## 串口

| 用途 | 接线 | 配置 |
| --- | --- | --- |
| UART0 下载与日志 | U7 Pin1 TX（GPIO21）、Pin2 RX（GPIO20）、Pin3 GND | 3.3 V TTL，日志 115200 baud |
| UART1 业务 | GPIO0 RX ← STM32 PA2，GPIO1 TX → STM32 PA3，共地 | 115200 baud，8N1，无流控 |

STM32 可逐字节发送 ASCII 大小写字母和空格。主机加密连接并订阅 HID 报告后，每个有效字符产生一次按下和释放。其他字节和配对就绪前收到的字符会被丢弃。ESP32 在启动和 BLE 断开时回传 `BLE:0\n`，建立 BLE 链路时回传 `BLE:1\n`，其中 `\n` 为 LF。链路建立后仍需等 Windows 完成配对再发送字符。

## 上板验收

1. 主板独立供电，USB 转 TTL 与 UART0 交叉接收发送并共地。按住 `ESP_BOOT`，按下并松开 `ESP_RST`，再松开 `ESP_BOOT`。
2. 执行 `idf.py -p COMx flash`，将 `COMx` 换成实际端口。烧录结束后复位，执行 `idf.py -p COMx monitor` 查看日志。
3. 在 Windows 的蓝牙设备列表配对 **Morse Keyboard**。将焦点放到记事本，让 STM32 通过 UART1 发送 `SOS sos`。预期记事本出现同样的文字，UART1 可收到连接状态。断开并重新连接后再发送一遍。
