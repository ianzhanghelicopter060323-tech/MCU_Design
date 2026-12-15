# 电报机 BLE 键盘

目标模组为 ESP32-C3-MINI-1-N4X（4 MB Flash），工程目标为 `esp32c3`，使用 ESP-IDF v5.5.2 和 NimBLE。用 VS Code 单独打开本目录。本机已配置对应 ESP-IDF 路径。换电脑时通过 Espressif Installation Manager 安装 v5.5.2，再在 VS Code 命令面板执行 **ESP-IDF: Select Current ESP-IDF Version**。

## 编译

在 VS Code 中执行 **ESP-IDF: Build Your Project**，或在 ESP-IDF 终端进入本目录执行 `idf.py build`。目标和 4 MB Flash 设置从 `sdkconfig.defaults` 读取，编译产物为 `build/telegraph_keyboard.bin`。

## 串口

| 用途 | 接线 | 配置 |
| --- | --- | --- |
| UART0 下载与日志 | U7 Pin1 TX（GPIO21）、Pin2 RX（GPIO20）、Pin3 GND | 3.3 V TTL，日志 115200 baud |
| UART1 业务 | GPIO0 RX ← STM32 PA2，GPIO1 TX → STM32 PA3，共地 | 115200 baud，8N1，无流控 |

STM32 可逐字节发送 ASCII 大小写字母、空格、`0` 和 `1`。主机加密连接并订阅 HID 报告后，每个有效字符产生一次按下和释放。其他字节和配对就绪前收到的字符会被丢弃。ESP32 在启动和 BLE 断开时回传 `BLE:0\n`，建立 BLE 链路时回传 `BLE:1\n`，其中 `\n` 为 LF。链路建立后仍需等 Windows 完成配对再发送字符。

主机写入键盘 LED 报告后，`Bluetooth_recieve()` 可读取最新的状态。报告的位 0、1、2 分别对应 Num Lock、Caps Lock、Scroll Lock。ESP32 根据主机报告的 Caps Lock 状态决定是否为字母附加 Shift。

## STM32 Flash 文本联调

1. 烧录两端固件，确认 STM32 的 USART2 与 ESP32 的 UART1 交叉连接并共地。串口助手通过 3.3 V TTL 接 STM32 的 H1 排针，设为 115200、8N1。串口适配器 TX 接 H1.7，RX 接 H1.6，GND 接 H1.2。使用调试器的虚拟串口时，同样要连接这三根 UART 线。
2. 在 Windows 配对 **Morse Keyboard**，等 ESP32 的 UART0 日志显示 `BLE keyboard ready`。
3. 向 STM32 的 H1 发送大写 `E`，在两秒内将焦点切到记事本。STM32 从外部 Flash 的 `0x3FF0FC` 读取已有文本，并经 USART2 发送。若已有文本为 `Hello Flash`，记事本应显示同样的 11 个字符，ESP32 日志应显示 `UART1: sent 11 keyboard character(s)`。

发出 `E` 后，先在 H1 查看 `Sending stored Flash text to ESP32 in two seconds` 和 `Flash text sent to ESP32`。ESP32 的 UART0 日志会在收到数据时显示 `UART1: received ... byte(s) from STM32`，随后报告键盘发送结果。若 H1 已报告发送而 UART0 没有接收日志，检查主板上 STM32 PA2 经 R15 到 ESP32 GPIO0 的连通性。

## 电键到电脑测试

两端烧录并上电后，在电脑连接 **Morse Keyboard**，把焦点切到记事本。按下电键时，STM32 经 USART2 发送 `1`，松开时发送 `0`，ESP32 通过蓝牙键盘把这两个字符打出来。每按下再松开一次，记事本应显示一组 `10`。

## UART0 蓝牙测试

1. 在 `idf.py menuconfig` 中进入 **Telegraph keyboard**，打开 **Accept BLE keyboard test input on the UART0 console**。
2. 主板独立供电，USB 转 TTL 与 UART0 交叉接收发送并共地。按住 `ESP_BOOT`，按下并松开 `ESP_RST`，再松开 `ESP_BOOT`。执行 `idf.py -p COMx -b 115200 flash`，将 `COMx` 换成实际端口。烧录结束后复位。
3. 串口助手接 UART0，设为 115200、8N1，使用文本发送。在 Windows 配对 **Morse Keyboard**，等串口显示 `BLE keyboard ready`。
4. 在串口助手设置延时发送 `SOS sos`，然后将焦点切到记事本。记事本应显示 `SOS sos`，串口助手应显示 `UART0: sent 7 keyboard character(s)`。同样发送 `aaa`，确认连续按下同一个键时，记事本显示三个小写 a。串口日志记录 ESP32 提交的字符数，实际输入以记事本为准。
