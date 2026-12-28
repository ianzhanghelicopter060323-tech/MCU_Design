# 电报机 BLE 键盘

目标模组为 ESP32-C3-MINI-1-N4X（4 MB Flash），工程目标为 `esp32c3`，使用 ESP-IDF v5.5.2 和 NimBLE。用 VS Code 单独打开本目录。本机已配置对应 ESP-IDF 路径。换电脑时通过 Espressif Installation Manager 安装 v5.5.2，再在 VS Code 命令面板执行 **ESP-IDF: Select Current ESP-IDF Version**。

## 编译

在 VS Code 中执行 **ESP-IDF: Build Your Project**，或在 ESP-IDF 终端进入本目录执行 `idf.py build`。目标和 4 MB Flash 设置从 `sdkconfig.defaults` 读取，编译产物为 `build/telegraph_keyboard.bin`。

## 烧录

打开 ESP-IDF PowerShell，进入本工程目录。USB 转 TTL 连接 U7，关闭占用该串口的串口助手。按住 ESP_BOOT，按下并松开 ESP_RST，再松开 ESP_BOOT。以下命令以 COM4 为例。

```powershell
idf.py -p COM4 -b 115200 flash
idf.py -p COM4 monitor
```

烧录后按 ESP_RST 启动应用，监视器可用 Ctrl+] 退出。

## 串口

| 用途 | 接线 | 配置 |
| --- | --- | --- |
| UART0 下载与日志 | U7 Pin1 TX（GPIO21）、Pin2 RX（GPIO20）、Pin3 GND | 3.3 V TTL，日志 115200 baud |
| UART1 业务 | GPIO0 RX ← STM32 PA2，GPIO1 TX → STM32 PA3，共地 | 115200 baud，8N1，无流控 |

STM32 可逐字节发送 ASCII 大小写字母、空格、数字 0–9、回车（CR，0x0D）和退格（BS，0x08）。主机加密连接并订阅 HID 报告后，每个有效字符产生一次按下和释放。其他字节和配对就绪前收到的字符会被丢弃。ESP32 在启动和 BLE 断开时回传 `BLE:0\n`，建立 BLE 链路时回传 `BLE:1\n`，其中 `\n` 为 LF。链路建立后仍需等 Windows 完成配对再发送字符。

自定义短码 `.-.-` 发送 Enter 并清空 LCD 译文行，`----` 发送 Backspace 并删除末格。若末格是未发送的红色问号，退格仅清除该问号。两者均在松键满 800 ms 后结算，不自动追加空格。

主机写入键盘 LED 报告后，`Bluetooth_Receive()` 可读取最新的状态。报告的位 0、1、2 分别对应 Num Lock、Caps Lock、Scroll Lock。ESP32 根据主机报告的 Caps Lock 状态决定是否为字母附加 Shift。

## STM32 Flash 文本联调

1. 烧录两端固件，确认 STM32 的 USART2 与 ESP32 的 UART1 交叉连接并共地。串口助手通过 3.3 V TTL 接 STM32 的 H1 排针，设为 115200、8N1。串口适配器 TX 接 H1.7，RX 接 H1.6，GND 接 H1.2。使用调试器的虚拟串口时，同样要连接这三根 UART 线。
2. 在 Windows 配对 **Morse Keyboard**，等 ESP32 的 UART0 日志显示 `BLE keyboard ready`。
3. 在 STM32 的 `main.c` 中临时添加一次 `Flash_TestSendStoredText()` 调用，例如放在主循环之前。重新烧录 STM32。确保蓝牙键盘处于连接状态，再复位 STM32 并在两秒内将焦点切到记事本。STM32 从外部 Flash 的 `0x3FF0FC` 读取已有文本，并经 USART2 发送。若需准备测试文本，可先单独调用 `Flash_TestText()`。若已有文本为 `Hello Flash`，记事本应显示同样的 11 个字符。

调用该测试后，先在 H1 查看 `Sending stored Flash text to ESP32 in two seconds` 和 `Flash text sent to ESP32`。成功发送的字符数使用 DEBUG 日志，默认 INFO 级别显示连接状态和异常。若 H1 已报告发送且蓝牙键盘已就绪，但记事本没有收到字符，检查主板上 STM32 PA2 经 R15 到 ESP32 GPIO0 的连通性。

## 电键到电脑测试

在 STM32 的 `main.c` 主循环中临时将 `ProcessMorse()` 换成 `Telegraph_TestBluetooth()` 并烧录。电脑连接 **Morse Keyboard** 后，把焦点切到记事本。按下电键时，STM32 经 USART2 发送 `1`，松开时发送 `0`，每次按下再松开应显示一组 `10`。联调结束后恢复 `ProcessMorse()`，默认固件会发送译出的字母、数字、空格和控制键。H1 继续回显字符并转发 ESP32 连接状态。

## UART0 蓝牙测试

1. 在 `idf.py menuconfig` 中进入 **Telegraph keyboard**，打开 **Accept BLE keyboard test input on the UART0 console**。
2. 主板独立供电，USB 转 TTL 与 UART0 交叉接收发送并共地。按住 `ESP_BOOT`，按下并松开 `ESP_RST`，再松开 `ESP_BOOT`。执行 `idf.py -p COMx -b 115200 flash`，将 `COMx` 换成实际端口。烧录结束后复位。
3. 串口助手接 UART0，设为 115200、8N1，使用文本发送。在 Windows 配对 **Morse Keyboard**，等串口显示 `BLE keyboard ready`。
4. 在串口助手设置延时发送 `SOS sos`，然后将焦点切到记事本。记事本应显示 `SOS sos`。同样发送 `aaa`，确认连续按下同一个键时，记事本显示三个小写 a。测试结束后在 menuconfig 关闭该开关并重新编译烧录。

## 手动自测入口

- `Bluetooth_TestKeyboard()` 由应用任务在键盘就绪后单次调用，向焦点窗口输入 `SOS sos 01`。可在调试时用一次性条件触发，返回值表示按键报告的提交结果。
- `UART_TestEcho()` 用于 UART1 回环联调。临时用它替换主循环中的 `process_uart_input()`，由 STM32 主动发送字符，H1 可看到 ESP32 回送的字节。测试结束后恢复原调用。
- `UART_TestConsoleInit()` 和 `UART_TestConsole()` 由 UART0 测试开关控制，开启时在应用任务内与 UART1 共用 `Bluetooth_Send()`。默认只从 UART1 接收要打出的字符。
