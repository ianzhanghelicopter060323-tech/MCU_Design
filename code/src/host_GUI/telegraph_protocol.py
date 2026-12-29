"""Wire protocol, LCD capacity validation, and threaded TCP client for the telegraph GUI."""

from __future__ import annotations

import queue
import socket
import threading
from dataclasses import dataclass
from typing import Optional, Tuple

DEFAULT_HOST = "192.168.4.1"
DEFAULT_PORT = 5000

STX = 0x02
ETX = 0x03
ACK = 0x06
CLEAR_CMD = 0x0C
NAK = 0x15

# Default classroom 480x800 NT35510 large-font layout in User/TelegraphDisplay.c:
# glyph 24x48, cell 26x54, LEFT=8 -> (480-16)//26 = 17 cols; (800-404)//54 = 7 rows.
DEFAULT_LCD_COLS = 17
DEFAULT_LCD_ROWS = 7
MAX_TELEGRAM_BYTES = 256

CONNECT_TIMEOUT_S = 5.0
IO_TIMEOUT_S = 5.0


@dataclass(frozen=True)
class TelegramValidation:
    ok: bool
    normalized: str
    error: str
    used_rows: int
    char_count: int


def validate_telegram_text(
    text: str,
    cols: int = DEFAULT_LCD_COLS,
    rows: int = DEFAULT_LCD_ROWS,
    max_bytes: int = MAX_TELEGRAM_BYTES,
) -> TelegramValidation:
    """Validate and normalize telegram text against board protocol and LCD capacity."""
    normalized = text.replace("\r\n", "\n").replace("\r", "\n")
    if not normalized:
        return TelegramValidation(False, "", "报文内容不能为空。", 0, 0)

    has_visible = False
    for idx, ch in enumerate(normalized, start=1):
        code = ord(ch)
        if ch == "\n":
            continue
        if 0x20 <= code <= 0x7E:
            if code > 0x20:
                has_visible = True
            continue
        return TelegramValidation(
            False,
            "",
            f"第 {idx} 个字符不受支持（仅支持英文可打印 ASCII 与换行）。",
            0,
            len(normalized),
        )

    if not has_visible:
        return TelegramValidation(False, "", "报文内容不能仅为空白或换行。", 0, len(normalized))

    if len(normalized) > max_bytes:
        return TelegramValidation(
            False,
            "",
            f"报文长度超出协议上限（最多 {max_bytes} 字节，当前 {len(normalized)} 字节）。",
            0,
            len(normalized),
        )

    sim_row = 0
    sim_col = 0
    for ch in normalized:
        if ch == "\n":
            sim_row += 1
            sim_col = 0
            if sim_row >= rows:
                return TelegramValidation(
                    False,
                    "",
                    f"换行后超出课内板 LCD 行数上限（最多 {rows} 行），请减少换行或精简内容。",
                    sim_row + 1,
                    len(normalized),
                )
        else:
            if sim_col == cols:
                sim_row += 1
                sim_col = 0
            if sim_row >= rows:
                return TelegramValidation(
                    False,
                    "",
                    f"折行后超出课内板 LCD 显示容量（每行 {cols} 字，共 {rows} 行），请精简内容。",
                    sim_row + 1,
                    len(normalized),
                )
            sim_col += 1

    return TelegramValidation(True, normalized, "", sim_row + 1, len(normalized))


def encode_telegram_frame(normalized_text: str) -> bytes:
    """Encode validated ASCII telegram body into STX + body + ETX."""
    body = normalized_text.encode("ascii")
    return bytes([STX]) + body + bytes([ETX])


def recv_exact(connection: socket.socket, length: int) -> bytes:
    """Read exactly length bytes from a TCP socket, supporting segmented reads."""
    buf = bytearray()
    while len(buf) < length:
        chunk = connection.recv(length - len(buf))
        if not chunk:
            raise ConnectionError("对端已断开连接。")
        buf.extend(chunk)
    return bytes(buf)


class TelegraphClient:
    """Background worker-thread TCP client with ordered echo and ACK checking.

    Never includes real-time character or echo contents in any emitted event or error.
    """

    def __init__(
        self,
        connect_timeout: float = CONNECT_TIMEOUT_S,
        io_timeout: float = IO_TIMEOUT_S,
    ) -> None:
        self._connect_timeout = connect_timeout
        self._io_timeout = io_timeout
        self._cmd_queue: "queue.Queue[tuple]" = queue.Queue()
        self.event_queue: "queue.Queue[tuple]" = queue.Queue()
        self._sock: Optional[socket.socket] = None
        self._host = DEFAULT_HOST
        self._port = DEFAULT_PORT
        self._stop_event = threading.Event()
        self._realtime_epoch = 0
        self._epoch_lock = threading.Lock()
        self._worker = threading.Thread(target=self._run, name="telegraph-net", daemon=True)
        self._worker.start()

    @property
    def is_connected(self) -> bool:
        return self._sock is not None

    def connect(self, host: str, port: int) -> None:
        self._cmd_queue.put(("connect", host, port))

    def disconnect(self) -> None:
        self.discard_pending_realtime()
        self._cmd_queue.put(("disconnect",))

    def reconnect(self, host: str, port: int) -> None:
        self.discard_pending_realtime()
        self._cmd_queue.put(("reconnect", host, port))

    def discard_pending_realtime(self) -> None:
        with self._epoch_lock:
            self._realtime_epoch += 1

    def send_realtime_byte(self, seq: int, byte_val: int) -> None:
        with self._epoch_lock:
            epoch = self._realtime_epoch
        self._cmd_queue.put(("send_realtime", seq, epoch, byte_val))

    def send_telegram_frame(self, seq: int, frame: bytes) -> None:
        self._cmd_queue.put(("send_telegram", seq, frame))

    def send_clear_display(self, seq: int) -> None:
        self._cmd_queue.put(("send_clear", seq))

    def shutdown(self) -> None:
        self.discard_pending_realtime()
        self._stop_event.set()
        self._cmd_queue.put(("shutdown",))
        self._close_socket_now()
        self._worker.join(timeout=2.0)

    def _emit(self, event: tuple) -> None:
        self.event_queue.put(event)

    def _close_socket_now(self) -> None:
        sock = self._sock
        self._sock = None
        if sock is not None:
            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            try:
                sock.close()
            except OSError:
                pass

    def _drain_pending_sends_after_disconnect(self) -> None:
        """Never silently resend queued data after a disconnect."""
        self.discard_pending_realtime()
        kept = []
        while True:
            try:
                item = self._cmd_queue.get_nowait()
            except queue.Empty:
                break
            kind = item[0]
            if kind == "send_realtime":
                _, seq, _, _ = item
                self._emit(("realtime_fail", seq, "连接已断开，未发送内容已丢弃。"))
            elif kind == "send_telegram":
                _, seq, _ = item
                self._emit(("telegram_fail", seq, "连接已断开，报文未发送，草稿已保留。"))
            elif kind == "send_clear":
                _, seq = item
                self._emit(("clear_fail", seq, "连接已断开，未能清除板端显示。"))
            else:
                kept.append(item)
        for item in kept:
            self._cmd_queue.put(item)

    def _do_connect(self, host: str, port: int) -> None:
        self._close_socket_now()
        self._host = host
        self._port = port
        try:
            sock = socket.create_connection((host, port), timeout=self._connect_timeout)
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            sock.settimeout(self._io_timeout)
            self._sock = sock
            self._emit(("connected", host, port))
        except OSError as exc:
            self._sock = None
            self._emit(("connect_failed", f"无法连接到 {host}:{port}（{exc}）"))

    def _do_disconnect(self, reason: str, notify: bool = True) -> None:
        was_open = self._sock is not None
        self._close_socket_now()
        self._drain_pending_sends_after_disconnect()
        if notify and was_open:
            self._emit(("disconnected", reason))

    def _do_send_realtime(self, seq: int, epoch: int, byte_val: int) -> None:
        with self._epoch_lock:
            if epoch != self._realtime_epoch:
                return
        if self._sock is None:
            self._emit(("realtime_fail", seq, "未连接课内板。"))
            return
        payload = bytes([byte_val])
        try:
            self._sock.sendall(payload)
            echo = recv_exact(self._sock, 1)
            if echo != payload:
                self._close_socket_now()
                self._drain_pending_sends_after_disconnect()
                self._emit(("realtime_fail", seq, "实时回显校验不一致，已断开连接。"))
                self._emit(("disconnected", "实时回显校验不一致，已自动断开。"))
                return
            self._emit(("realtime_ok", seq))
        except socket.timeout:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("realtime_fail", seq, "实时转发等待回显超时，已断开连接。"))
            self._emit(("disconnected", "等待课内板回显超时，已自动断开。"))
        except OSError:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("realtime_fail", seq, "实时转发时连接中断，已断开连接。"))
            self._emit(("disconnected", "与课内板的连接已中断。"))

    def _do_send_telegram(self, seq: int, frame: bytes) -> None:
        if self._sock is None:
            self._emit(("telegram_fail", seq, "未连接课内板，请先连接后再发送，草稿已保留。"))
            return
        try:
            self._sock.sendall(frame)
            echo = recv_exact(self._sock, len(frame))
            if echo != frame:
                self._close_socket_now()
                self._drain_pending_sends_after_disconnect()
                self._emit(("telegram_fail", seq, "报文传输回显不一致，无法确认送达，已断开连接，草稿已保留。"))
                self._emit(("disconnected", "报文传输回显不一致，已自动断开。"))
                return
            confirm = recv_exact(self._sock, 1)
            if confirm == bytes([ACK]):
                self._emit(("telegram_ok", seq))
            elif confirm == bytes([NAK]):
                self._emit(("telegram_fail", seq, "课内板未接受该报文（可能超出屏幕容量或格式不合法），草稿已保留。"))
            else:
                self._close_socket_now()
                self._drain_pending_sends_after_disconnect()
                self._emit(("telegram_fail", seq, "课内板返回了未识别的确认状态，已断开连接，草稿已保留。"))
                self._emit(("disconnected", "课内板确认状态异常，已自动断开。"))
        except socket.timeout:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("telegram_fail", seq, "等待课内板收报确认超时，未确认送达，已断开连接，草稿已保留。"))
            self._emit(("disconnected", "等待课内板收报确认超时，已自动断开。"))
        except OSError:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("telegram_fail", seq, "发送或确认报文时连接中断，草稿已保留。"))
            self._emit(("disconnected", "与课内板的连接已中断。"))

    def _do_send_clear(self, seq: int) -> None:
        if self._sock is None:
            self._emit(("clear_fail", seq, "未连接课内板，请先连接后再清除板端显示。"))
            return
        payload = bytes([CLEAR_CMD])
        try:
            self._sock.sendall(payload)
            echo = recv_exact(self._sock, 1)
            if echo != payload:
                self._close_socket_now()
                self._drain_pending_sends_after_disconnect()
                self._emit(("clear_fail", seq, "清除板端显示回显不一致，已断开连接。"))
                self._emit(("disconnected", "回显校验不一致，已自动断开。"))
                return
            confirm = recv_exact(self._sock, 1)
            if confirm == bytes([ACK]):
                self._emit(("clear_ok", seq))
            else:
                self._emit(("clear_fail", seq, "课内板未确认清除指令。"))
        except socket.timeout:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("clear_fail", seq, "等待课内板清除确认超时，已断开连接。"))
            self._emit(("disconnected", "等待课内板确认超时，已自动断开。"))
        except OSError:
            self._close_socket_now()
            self._drain_pending_sends_after_disconnect()
            self._emit(("clear_fail", seq, "发送清除指令时连接中断。"))
            self._emit(("disconnected", "与课内板的连接已中断。"))

    def _run(self) -> None:
        while not self._stop_event.is_set():
            try:
                cmd = self._cmd_queue.get(timeout=0.2)
            except queue.Empty:
                continue
            kind = cmd[0]
            if kind == "shutdown":
                self._close_socket_now()
                return
            if kind == "connect":
                self._do_connect(cmd[1], cmd[2])
            elif kind == "disconnect":
                self._do_disconnect("已手动断开连接。", notify=True)
            elif kind == "reconnect":
                self._do_disconnect("正在重连...", notify=False)
                self._do_connect(cmd[1], cmd[2])
            elif kind == "send_realtime":
                self._do_send_realtime(cmd[1], cmd[2], cmd[3])
            elif kind == "send_telegram":
                self._do_send_telegram(cmd[1], cmd[2])
            elif kind == "send_clear":
                self._do_send_clear(cmd[1])
