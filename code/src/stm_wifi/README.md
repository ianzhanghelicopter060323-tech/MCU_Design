# 课内板 Wi-Fi TCP 联调

工程移植自第四次串口通信实验的 Wi-Fi TCP 服务端例程。STM32F407ZG 通过 UART5 控制 ESP8266 AT 模组。电脑连接模组热点后，STM32 收到 TCP 数据会原样回发。当前用于验证电脑与课内板的双向通信。

## Keil 工程

打开 `Project/STM_WIFI.uvprojx`，选择 `STM_WIFI` 目标。工程使用 ARM Compiler 5、STM32F4xx DFP 2.15.0，并沿用课内实验的 J-Link SWD 下载配置。构建后使用 **Flash → Download**。HEX 位于 `Project/Obj/STM_WIFI.hex`。

| 接口 | 课内板引脚 | 参数 |
| --- | --- | --- |
| ESP8266 AT 模组 | PC12 TX → 模组 RX，PD2 RX ← 模组 TX，两端共地 | 115200，8N1，3.3 V 逻辑 |
| USART3 日志 | PC10 TX | 115200，8N1 |
| Wi-Fi 热点 | `ESP8226` | 密码 `0123456789` |
| TCP 服务端 | `192.168.4.1:5000` | 电脑作为客户端 |

模组已经接在板上时沿用原接线。启动成功后，USART3 输出 `TCP ready: ESP8226 192.168.4.1:5000`。若启动失败，串口会打印未能完成的 AT 指令并重试。

## 电脑端验证

电脑连上热点后，用 TCP 调试助手连接 `192.168.4.1:5000`，发送 `HELLO STM32`，预期收到相同文本。也可以在 PowerShell 中直接运行以下命令，脚本会检查完整的回显内容。

```powershell
@'
import socket

message = b"HELLO STM32"
with socket.create_connection(("192.168.4.1", 5000), timeout=5) as client:
    client.sendall(message)
    received = bytearray()
    while len(received) < len(message):
        chunk = client.recv(len(message) - len(received))
        if not chunk:
            raise RuntimeError("Connection closed before the echo was complete")
        received.extend(chunk)
    if received != message:
        raise RuntimeError(f"Unexpected echo: {received!r}")
    print("TCP echo OK:", received.decode("ascii"))
'@ | python -
```

联调时使用一个客户端，每次发一小段文本，收到回显后再发下一段。USART3 同时输出连接编号和收包字节数。
