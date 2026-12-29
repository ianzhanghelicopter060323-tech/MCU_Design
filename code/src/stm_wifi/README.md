# 课内板 Wi-Fi TCP 联调

工程移植自第四次串口通信实验的 Wi-Fi TCP 服务端例程。STM32F407ZG 通过 UART5 控制 ESP8266 AT 模组。电脑连接模组热点后，STM32 将收到的可打印 ASCII 字符绘制到课内板 LCD，并原样回发 TCP 数据，供电脑确认。

## Keil 工程

打开 `Project/STM_WIFI.uvprojx`，选择 `STM_WIFI` 目标。工程使用 ARM Compiler 5、STM32F4xx DFP 2.15.0，并沿用课内实验的 J-Link SWD 下载配置。构建后使用 **Flash → Download**。HEX 位于 `Project/Obj/STM_WIFI.hex`。

| 接口 | 课内板引脚 | 参数 |
| --- | --- | --- |
| ESP8266 AT 模组 | PC12 TX → 模组 RX，PD2 RX ← 模组 TX，两端共地 | 115200，8N1，3.3 V 逻辑 |
| USART3 日志 | PC10 TX | 115200，8N1 |
| Wi-Fi 热点 | `ESP8226` | 密码 `0123456789` |
| TCP 服务端 | `192.168.4.1:5000` | 电脑作为客户端 |

模组已经接在板上时沿用原接线。启动成功后，USART3 输出 `TCP ready: ESP8226 192.168.4.1:5000`。若启动失败，串口会打印未能完成的 AT 指令并重试。

## 电脑端转发

1. 烧录当前固件并复位开发板。LCD 上方显示与电键相同的图片，下方的 `TELEGRAPH RX` 窗口显示译码字符。
2. 在 Windows 蓝牙设置中连接电报机，让电脑连接 `ESP8226` 热点。在本目录打开 PowerShell。
3. 先发送一条固定文本。命令打印回显确认，LCD 应显示 `HELLO STM32`。

```powershell
python .\pc_relay.py --text "HELLO STM32"
```

4. 运行键盘转发，保持 PowerShell 窗口处于前台，再用电键输入。普通电脑键盘也可用于测试。

```powershell
python .\pc_relay.py
```

电脑逐字符转发，收到开发板回显后才在终端打印该字符。Enter 在 LCD 上换行，Backspace 删除上一个字符，Esc 退出电脑程序。译码窗口行末自动换行，写满一页后只清空译码窗口，上方图片保持显示。使用英文输入状态以发送 ASCII 字符。

也可以用独立 TCP 调试助手发送文本，使用同一地址与端口。联调时一次使用一个客户端。
