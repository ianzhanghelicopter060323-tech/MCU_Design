"""Windows dual-mode Chinese Tkinter desktop GUI (arm_trajec dark studio style)."""

from __future__ import annotations

import argparse
import ctypes
import queue
import sys
import tkinter as tk
from typing import Callable, Optional

from telegraph_protocol import (
    DEFAULT_HOST,
    DEFAULT_LCD_COLS,
    DEFAULT_LCD_ROWS,
    DEFAULT_PORT,
    TelegraphClient,
    encode_telegram_frame,
    validate_telegram_text,
)

MODE_REALTIME = "realtime"
MODE_TELEGRAM = "telegram"

# On Windows Tk, 0x0008 is NumLock (Mod1), NOT Alt (Alt is 0x20000).
CTRL_ALT_MASK = (0x0004 | 0x20000) if sys.platform == "win32" else (0x0004 | 0x0008)

MODIFIER_KEYSYMS = {
    "Shift_L",
    "Shift_R",
    "Control_L",
    "Control_R",
    "Alt_L",
    "Alt_R",
    "Caps_Lock",
    "Num_Lock",
    "Scroll_Lock",
    "Super_L",
    "Super_R",
    "Win_L",
    "Win_R",
}

# Design tokens adapted from arm_trajec/src/styles/theme.css
THEME = {
    "bg_canvas": "#0D141C",
    "bg_panel": "#151F2B",
    "bg_elevated": "#1B2736",
    "bg_input": "#0F1722",
    "border": "#2B3A4B",
    "border_hover": "#3D5168",
    "text_primary": "#E7EEF6",
    "text_secondary": "#A7B8CA",
    "text_muted": "#72869C",
    "accent_cyan": "#48D9CE",
    "accent_cyan_hover": "#63E2D8",
    "accent_cyan_active": "#36C2B7",
    "accent_amber": "#FFB454",
    "accent_red": "#FF7D83",
    "cyan_tint": "#122A30",
    "amber_tint": "#2A2114",
    "red_tint": "#2C181E",
    "disabled_bg": "#1A2431",
    "disabled_fg": "#536579",
}

FONT_SANS = "Microsoft YaHei UI"
FONT_MONO = "Consolas"


def _enable_windows_dpi_and_dark_titlebar(root: tk.Tk) -> None:
    """Enable sharp DPI scaling and dark titlebar on Windows 10/11 when available."""
    if sys.platform != "win32":
        return
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        pass
    try:
        root.update_idletasks()
        hwnd = ctypes.windll.user32.GetParent(root.winfo_id())
        if hwnd:
            value = ctypes.c_int(1)
            # DWMWA_USE_IMMERSIVE_DARK_MODE (20 on Win10 2004+/Win11, 19 on older Win10)
            for attr in (20, 19):
                ctypes.windll.dwmapi.DwmSetWindowAttribute(
                    hwnd, attr, ctypes.byref(value), ctypes.sizeof(value)
                )
    except Exception:
        pass


class StudioButton(tk.Label):
    """Flat modern button with hover/disabled states that never steals keyboard focus."""

    def __init__(
        self,
        parent: tk.Widget,
        text: str,
        command: Callable[[], None],
        variant: str = "secondary",
        padx: int = 14,
        pady: int = 7,
        font_size: int = 10,
        bold: bool = False,
    ) -> None:
        self._command = command
        self._variant = variant
        self._enabled = True
        self._hovered = False

        weight = "bold" if (bold or variant == "primary") else "normal"
        super().__init__(
            parent,
            text=text,
            font=(FONT_SANS, font_size, weight),
            padx=padx,
            pady=pady,
            cursor="hand2",
            bd=0,
            highlightthickness=1,
            takefocus=0,
        )
        self.bind("<Enter>", self._on_enter)
        self.bind("<Leave>", self._on_leave)
        self.bind("<Button-1>", self._on_click)
        self._refresh_style()

    def set_enabled(self, enabled: bool) -> None:
        self._enabled = enabled
        if not enabled:
            self._hovered = False
        self.configure(cursor="hand2" if enabled else "arrow")
        self._refresh_style()

    def set_variant(self, variant: str) -> None:
        self._variant = variant
        self._refresh_style()

    def _on_enter(self, _event: tk.Event) -> None:
        if self._enabled:
            self._hovered = True
            self._refresh_style()

    def _on_leave(self, _event: tk.Event) -> None:
        self._hovered = False
        self._refresh_style()

    def _on_click(self, _event: tk.Event) -> str:
        if self._enabled and self._command:
            self._command()
        return "break"

    def _refresh_style(self) -> None:
        if not self._enabled:
            self.configure(
                bg=THEME["disabled_bg"],
                fg=THEME["disabled_fg"],
                highlightbackground=THEME["border"],
                highlightcolor=THEME["border"],
            )
            return

        if self._variant == "primary":
            bg = THEME["accent_cyan_hover"] if self._hovered else THEME["accent_cyan"]
            self.configure(
                bg=bg,
                fg=THEME["bg_canvas"],
                highlightbackground=bg,
                highlightcolor=bg,
            )
        elif self._variant == "danger":
            bg = "#381D24" if self._hovered else THEME["red_tint"]
            self.configure(
                bg=bg,
                fg=THEME["accent_red"],
                highlightbackground=THEME["accent_red"],
                highlightcolor=THEME["accent_red"],
            )
        elif self._variant == "tab_active":
            bg = THEME["accent_cyan_hover"] if self._hovered else THEME["accent_cyan"]
            self.configure(
                bg=bg,
                fg=THEME["bg_canvas"],
                highlightbackground=bg,
                highlightcolor=bg,
            )
        elif self._variant == "tab_idle":
            bg = THEME["bg_elevated"] if self._hovered else THEME["bg_canvas"]
            self.configure(
                bg=bg,
                fg=THEME["text_primary"] if self._hovered else THEME["text_secondary"],
                highlightbackground=THEME["bg_canvas"],
                highlightcolor=THEME["bg_canvas"],
            )
        else:
            bg = "#233245" if self._hovered else THEME["bg_elevated"]
            border = THEME["border_hover"] if self._hovered else THEME["border"]
            self.configure(
                bg=bg,
                fg=THEME["text_primary"],
                highlightbackground=border,
                highlightcolor=border,
            )


class TelegraphApp:
    """Dual-mode telegraph host GUI.

    - Real-time mode (default): captures ASCII/CR/BS only when foreground and
      capture zone is focused; never displays or logs any typed/echoed characters;
      always silent on PC and board.
    - Telegram mode: visible multi-line editor; Enter submits whole telegram,
      Shift+Enter inserts newline; validates LCD capacity before sending; clears
      draft only after board ACK confirmation.
    """

    def __init__(
        self,
        root: tk.Tk,
        host: str = DEFAULT_HOST,
        port: int = DEFAULT_PORT,
        lcd_cols: int = DEFAULT_LCD_COLS,
        lcd_rows: int = DEFAULT_LCD_ROWS,
        client: Optional[TelegraphClient] = None,
    ) -> None:
        self.root = root
        self.lcd_cols = lcd_cols
        self.lcd_rows = lcd_rows
        self.client = client if client is not None else TelegraphClient()

        self.connected = False
        self.connecting = False
        self.mode = MODE_REALTIME
        self.window_active = True
        self.capture_focused = False
        self.telegram_sending = False
        self._telegram_draft = ""
        self._seq = 0
        self._active_telegram_seq: Optional[int] = None
        self._poll_job: Optional[str] = None

        self.host_var = tk.StringVar(value=host)
        self.port_var = tk.StringVar(value=str(port))
        self.mode_var = tk.StringVar(value=MODE_REALTIME)
        self.conn_badge_var = tk.StringVar(value="○ 未连接")
        self.mode_info_var = tk.StringVar(value="实时（静音无字）")
        self.status_var = tk.StringVar(value="就绪：请连接 ESP8226 热点后点击“连接课内板”。")
        self.capture_title_var = tk.StringVar(value="")
        self.capture_hint_var = tk.StringVar(value="")
        self.capacity_var = tk.StringVar(value="")

        self._build_ui()
        self._bind_events()
        self._apply_mode_ui()
        self._update_connection_controls()
        self._update_capture_visual()
        self._update_capacity_indicator()
        self._schedule_poll()

    def _next_seq(self) -> int:
        self._seq += 1
        return self._seq

    def _build_ui(self) -> None:
        self.root.title("Telegraph Studio · 课内电报上位机")
        self.root.geometry("860x560")
        self.root.minsize(740, 480)
        self.root.configure(bg=THEME["bg_canvas"])

        # ---------------- Top Bar (56px) ----------------
        topbar = tk.Frame(self.root, bg=THEME["bg_panel"], height=56)
        topbar.pack(fill=tk.X, side=tk.TOP)
        topbar.pack_propagate(False)

        tk.Frame(self.root, bg=THEME["border"], height=1).pack(fill=tk.X, side=tk.TOP)

        # Brand left
        brand_box = tk.Frame(topbar, bg=THEME["bg_panel"])
        brand_box.pack(side=tk.LEFT, padx=16)

        tk.Label(
            brand_box,
            text="◆",
            font=(FONT_SANS, 12, "bold"),
            bg=THEME["bg_panel"],
            fg=THEME["accent_cyan"],
        ).pack(side=tk.LEFT, padx=(0, 8))

        tk.Label(
            brand_box,
            text="TELEGRAPH STUDIO",
            font=(FONT_MONO, 11, "bold"),
            bg=THEME["bg_panel"],
            fg=THEME["text_primary"],
        ).pack(side=tk.LEFT)

        tk.Label(
            brand_box,
            text="· 课内电报上位机",
            font=(FONT_SANS, 10),
            bg=THEME["bg_panel"],
            fg=THEME["text_secondary"],
        ).pack(side=tk.LEFT, padx=(6, 0))

        # Mode segmented switcher (center)
        seg_track = tk.Frame(
            topbar,
            bg=THEME["bg_canvas"],
            highlightthickness=1,
            highlightbackground=THEME["border"],
            padx=3,
            pady=3,
        )
        seg_track.place(relx=0.53, rely=0.5, anchor=tk.CENTER)

        self.rt_tab_btn = StudioButton(
            seg_track,
            text="实时模式",
            command=lambda: self._select_mode(MODE_REALTIME),
            variant="tab_active",
            padx=14,
            pady=4,
            font_size=9,
            bold=True,
        )
        self.rt_tab_btn.pack(side=tk.LEFT, padx=(0, 3))

        self.tg_tab_btn = StudioButton(
            seg_track,
            text="报文模式",
            command=lambda: self._select_mode(MODE_TELEGRAM),
            variant="tab_idle",
            padx=14,
            pady=4,
            font_size=9,
            bold=True,
        )
        self.tg_tab_btn.pack(side=tk.LEFT)

        # Connection badge (right)
        self.conn_badge = tk.Label(
            topbar,
            textvariable=self.conn_badge_var,
            font=(FONT_SANS, 9, "bold"),
            padx=12,
            pady=4,
            bg=THEME["bg_elevated"],
            fg=THEME["text_secondary"],
            highlightthickness=1,
            highlightbackground=THEME["border"],
        )
        self.conn_badge.pack(side=tk.RIGHT, padx=16)

        # ---------------- Bottom Status Bar (32px) ----------------
        statusbar = tk.Frame(self.root, bg=THEME["bg_panel"], height=32)
        statusbar.pack(fill=tk.X, side=tk.BOTTOM)
        statusbar.pack_propagate(False)

        tk.Frame(self.root, bg=THEME["border"], height=1).pack(fill=tk.X, side=tk.BOTTOM)

        self.status_dot = tk.Label(
            statusbar,
            text="●",
            font=(FONT_SANS, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_muted"],
        )
        self.status_dot.pack(side=tk.LEFT, padx=(14, 6))

        tk.Label(
            statusbar,
            textvariable=self.status_var,
            font=(FONT_SANS, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_secondary"],
            anchor=tk.W,
        ).pack(side=tk.LEFT, fill=tk.X, expand=True)

        tk.Label(
            statusbar,
            text="BLE HID · TCP/IP",
            font=(FONT_MONO, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_muted"],
        ).pack(side=tk.RIGHT, padx=14)

        # ---------------- Workspace Body (Sidebar + Main Stage) ----------------
        body = tk.Frame(self.root, bg=THEME["bg_canvas"])
        body.pack(fill=tk.BOTH, expand=True)

        # Left Sidebar (256px)
        sidebar = tk.Frame(body, bg=THEME["bg_panel"], width=256)
        sidebar.pack(side=tk.LEFT, fill=tk.Y)
        sidebar.pack_propagate(False)

        tk.Frame(body, bg=THEME["border"], width=1).pack(side=tk.LEFT, fill=tk.Y)

        side_inner = tk.Frame(sidebar, bg=THEME["bg_panel"], padx=16, pady=16)
        side_inner.pack(fill=tk.BOTH, expand=True)

        tk.Label(
            side_inner,
            text="TCP 链路配置",
            font=(FONT_SANS, 10, "bold"),
            bg=THEME["bg_panel"],
            fg=THEME["text_primary"],
            anchor=tk.W,
        ).pack(fill=tk.X, pady=(0, 10))

        # Host input
        tk.Label(
            side_inner,
            text="课内板 IP 地址",
            font=(FONT_SANS, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_secondary"],
            anchor=tk.W,
        ).pack(fill=tk.X, pady=(0, 4))

        self.host_entry = tk.Entry(
            side_inner,
            textvariable=self.host_var,
            font=(FONT_MONO, 10),
            bg=THEME["bg_input"],
            fg=THEME["text_primary"],
            insertbackground=THEME["accent_cyan"],
            relief=tk.FLAT,
            bd=6,
            highlightthickness=1,
            highlightbackground=THEME["border"],
            highlightcolor=THEME["accent_cyan"],
        )
        self.host_entry.pack(fill=tk.X, pady=(0, 10))

        # Port input
        tk.Label(
            side_inner,
            text="TCP 端口",
            font=(FONT_SANS, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_secondary"],
            anchor=tk.W,
        ).pack(fill=tk.X, pady=(0, 4))

        self.port_entry = tk.Entry(
            side_inner,
            textvariable=self.port_var,
            font=(FONT_MONO, 10),
            bg=THEME["bg_input"],
            fg=THEME["text_primary"],
            insertbackground=THEME["accent_cyan"],
            relief=tk.FLAT,
            bd=6,
            highlightthickness=1,
            highlightbackground=THEME["border"],
            highlightcolor=THEME["accent_cyan"],
        )
        self.port_entry.pack(fill=tk.X, pady=(0, 12))

        # Connection action buttons
        self.connect_btn = StudioButton(
            side_inner,
            text="连接课内板",
            command=self.on_connect,
            variant="primary",
            pady=8,
            font_size=10,
        )
        self.connect_btn.pack(fill=tk.X, pady=(0, 8))

        btn_row = tk.Frame(side_inner, bg=THEME["bg_panel"])
        btn_row.pack(fill=tk.X, pady=(0, 16))
        btn_row.columnconfigure(0, weight=1)
        btn_row.columnconfigure(1, weight=1)

        self.disconnect_btn = StudioButton(
            btn_row,
            text="断开",
            command=self.on_disconnect,
            variant="danger",
            pady=6,
            font_size=9,
        )
        self.disconnect_btn.grid(row=0, column=0, sticky="ew", padx=(0, 4))

        self.reconnect_btn = StudioButton(
            btn_row,
            text="重连",
            command=self.on_reconnect,
            variant="secondary",
            pady=6,
            font_size=9,
        )
        self.reconnect_btn.grid(row=0, column=1, sticky="ew", padx=(4, 0))

        self.clear_board_btn = StudioButton(
            side_inner,
            text="清除板端显示",
            command=self.on_clear_board_display,
            variant="secondary",
            pady=7,
            font_size=9,
        )
        self.clear_board_btn.pack(fill=tk.X, pady=(0, 14))

        # Divider
        tk.Frame(side_inner, bg=THEME["border"], height=1).pack(fill=tk.X, pady=(0, 14))

        # Telemetry info card
        tk.Label(
            side_inner,
            text="通道参数与约束",
            font=(FONT_SANS, 10, "bold"),
            bg=THEME["bg_panel"],
            fg=THEME["text_primary"],
            anchor=tk.W,
        ).pack(fill=tk.X, pady=(0, 8))

        info_card = tk.Frame(
            side_inner,
            bg=THEME["bg_elevated"],
            highlightthickness=1,
            highlightbackground=THEME["border"],
            padx=10,
            pady=10,
        )
        info_card.pack(fill=tk.X)

        self._add_kv_row(info_card, "Wi-Fi 热点", "ESP8226", mono=True)
        self._add_kv_row(info_card, "LCD 布局", f"{self.lcd_cols} × {self.lcd_rows}", mono=True)
        self._add_kv_row(info_card, "单报上限", f"{self.lcd_cols * self.lcd_rows} 字符", mono=True)
        self._add_kv_row(info_card, "收报提示", "PC13 200ms", mono=True)
        self._add_kv_row_var(info_card, "当前模式", self.mode_info_var)

        # ---------------- Main Center Stage ----------------
        self.content_frame = tk.Frame(body, bg=THEME["bg_canvas"], padx=20, pady=18)
        self.content_frame.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        # 1. Real-time Mode Stage
        self.realtime_panel = tk.Frame(self.content_frame, bg=THEME["bg_canvas"])

        rt_header = tk.Frame(self.realtime_panel, bg=THEME["bg_canvas"])
        rt_header.pack(fill=tk.X, pady=(0, 10))
        tk.Label(
            rt_header,
            text="实时发报转发区",
            font=(FONT_SANS, 12, "bold"),
            bg=THEME["bg_canvas"],
            fg=THEME["text_primary"],
        ).pack(side=tk.LEFT)
        tk.Label(
            rt_header,
            text="ZERO-DISPLAY · SILENT",
            font=(FONT_MONO, 9),
            bg=THEME["bg_canvas"],
            fg=THEME["text_muted"],
        ).pack(side=tk.RIGHT)

        self.capture_zone = tk.Frame(
            self.realtime_panel,
            bg=THEME["bg_panel"],
            highlightthickness=2,
            highlightbackground=THEME["border"],
            highlightcolor=THEME["accent_cyan"],
            takefocus=1,
            cursor="hand2",
        )
        self.capture_zone.pack(fill=tk.BOTH, expand=True)

        self.capture_inner = tk.Frame(self.capture_zone, bg=THEME["bg_panel"])
        self.capture_inner.place(relx=0.5, rely=0.48, anchor=tk.CENTER)

        self.capture_canvas = tk.Canvas(
            self.capture_inner,
            width=72,
            height=72,
            bg=THEME["bg_panel"],
            highlightthickness=0,
        )
        self.capture_canvas.pack(pady=(0, 16))
        self._ring_outer = self.capture_canvas.create_oval(6, 6, 66, 66, width=2, outline=THEME["border"])
        self._ring_inner = self.capture_canvas.create_oval(22, 22, 50, 50, width=0, fill=THEME["text_muted"])

        self.capture_title_label = tk.Label(
            self.capture_inner,
            textvariable=self.capture_title_var,
            font=(FONT_SANS, 14, "bold"),
            bg=THEME["bg_panel"],
            fg=THEME["text_primary"],
        )
        self.capture_title_label.pack(pady=(0, 8))

        self.capture_hint_label = tk.Label(
            self.capture_inner,
            textvariable=self.capture_hint_var,
            font=(FONT_SANS, 10),
            bg=THEME["bg_panel"],
            fg=THEME["text_secondary"],
            justify=tk.CENTER,
            wraplength=440,
        )
        self.capture_hint_label.pack(pady=(0, 18))

        self.capture_privacy_label = tk.Label(
            self.capture_inner,
            text="仅在窗口前台且本区域聚焦时逐字节转发英文 ASCII、空格、Enter 与 Backspace\n"
            "电脑端绝对不显示、不记录任何输入或回显内容，且双方保持静音",
            font=(FONT_SANS, 9),
            bg=THEME["bg_panel"],
            fg=THEME["text_muted"],
            justify=tk.CENTER,
        )
        self.capture_privacy_label.pack()

        # 2. Telegram Mode Stage
        self.telegram_panel = tk.Frame(self.content_frame, bg=THEME["bg_canvas"])

        tg_header = tk.Frame(self.telegram_panel, bg=THEME["bg_canvas"])
        tg_header.pack(fill=tk.X, pady=(0, 10))
        tk.Label(
            tg_header,
            text="整封报文编辑区",
            font=(FONT_SANS, 12, "bold"),
            bg=THEME["bg_canvas"],
            fg=THEME["text_primary"],
        ).pack(side=tk.LEFT)

        self.capacity_pill = tk.Label(
            tg_header,
            textvariable=self.capacity_var,
            font=(FONT_MONO, 9),
            bg=THEME["bg_elevated"],
            fg=THEME["text_secondary"],
            padx=10,
            pady=3,
            highlightthickness=1,
            highlightbackground=THEME["border"],
        )
        self.capacity_pill.pack(side=tk.RIGHT)

        editor_frame = tk.Frame(
            self.telegram_panel,
            bg=THEME["bg_panel"],
            highlightthickness=1,
            highlightbackground=THEME["border"],
            padx=2,
            pady=2,
        )
        editor_frame.pack(fill=tk.BOTH, expand=True)

        self.telegram_text = tk.Text(
            editor_frame,
            font=(FONT_MONO, 13),
            bg=THEME["bg_panel"],
            fg=THEME["text_primary"],
            insertbackground=THEME["accent_cyan"],
            selectbackground=THEME["accent_cyan"],
            selectforeground=THEME["bg_canvas"],
            relief=tk.FLAT,
            bd=10,
            wrap=tk.CHAR,
            undo=True,
        )
        self.telegram_text.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        tg_scroll = tk.Scrollbar(
            editor_frame,
            orient=tk.VERTICAL,
            command=self.telegram_text.yview,
            bg=THEME["bg_elevated"],
            troughcolor=THEME["bg_panel"],
            activebackground=THEME["border_hover"],
            bd=0,
            highlightthickness=0,
        )
        tg_scroll.pack(side=tk.RIGHT, fill=tk.Y)
        self.telegram_text.configure(yscrollcommand=tg_scroll.set)

        tg_footer = tk.Frame(self.telegram_panel, bg=THEME["bg_canvas"])
        tg_footer.pack(fill=tk.X, pady=(12, 0))

        tk.Label(
            tg_footer,
            text="Enter 整封提交 · Shift+Enter 换行 · 发送前零字节传输",
            font=(FONT_SANS, 9),
            bg=THEME["bg_canvas"],
            fg=THEME["text_muted"],
        ).pack(side=tk.LEFT)

        self.send_btn = StudioButton(
            tg_footer,
            text="发送报文 (Enter)",
            command=self.submit_telegram,
            variant="primary",
            padx=18,
            pady=7,
            font_size=10,
        )
        self.send_btn.pack(side=tk.RIGHT)

        self.clear_btn = StudioButton(
            tg_footer,
            text="清空草稿",
            command=self.on_clear_draft,
            variant="secondary",
            padx=14,
            pady=7,
            font_size=9,
        )
        self.clear_btn.pack(side=tk.RIGHT, padx=(0, 8))

    def _add_kv_row(self, parent: tk.Frame, key: str, value: str, mono: bool = False) -> None:
        row = tk.Frame(parent, bg=THEME["bg_elevated"])
        row.pack(fill=tk.X, pady=3)
        tk.Label(
            row,
            text=key,
            font=(FONT_SANS, 9),
            bg=THEME["bg_elevated"],
            fg=THEME["text_muted"],
        ).pack(side=tk.LEFT)
        tk.Label(
            row,
            text=value,
            font=(FONT_MONO if mono else FONT_SANS, 9),
            bg=THEME["bg_elevated"],
            fg=THEME["text_primary"],
        ).pack(side=tk.RIGHT)

    def _add_kv_row_var(self, parent: tk.Frame, key: str, var: tk.StringVar) -> None:
        row = tk.Frame(parent, bg=THEME["bg_elevated"])
        row.pack(fill=tk.X, pady=3)
        tk.Label(
            row,
            text=key,
            font=(FONT_SANS, 9),
            bg=THEME["bg_elevated"],
            fg=THEME["text_muted"],
        ).pack(side=tk.LEFT)
        tk.Label(
            row,
            textvariable=var,
            font=(FONT_SANS, 9, "bold"),
            bg=THEME["bg_elevated"],
            fg=THEME["accent_cyan"],
        ).pack(side=tk.RIGHT)

    def _bind_events(self) -> None:
        self.root.protocol("WM_DELETE_WINDOW", self.on_close)
        self.root.bind("<FocusIn>", self._on_root_focus_in, add="+")
        self.root.bind("<FocusOut>", self._on_root_focus_out, add="+")

        for widget in (
            self.capture_zone,
            self.capture_inner,
            self.capture_canvas,
            self.capture_title_label,
            self.capture_hint_label,
            self.capture_privacy_label,
        ):
            widget.bind("<Button-1>", self._on_capture_click)

        self.capture_zone.bind("<FocusIn>", self._on_capture_focus_in)
        self.capture_zone.bind("<FocusOut>", self._on_capture_focus_out)
        self.capture_zone.bind("<KeyPress>", self._on_capture_keypress)

        self.telegram_text.bind("<Return>", self._on_telegram_return)
        self.telegram_text.bind("<KP_Enter>", self._on_telegram_return)
        self.telegram_text.bind("<Shift-Return>", self._on_telegram_shift_return)
        self.telegram_text.bind("<KeyRelease>", self._on_telegram_modified)
        self.telegram_text.bind("<<Paste>>", lambda _e: self.root.after_idle(self._update_capacity_indicator))

    def _set_status(self, message: str, level: str = "info") -> None:
        self.status_var.set(message)
        dot_color = {
            "ok": THEME["accent_cyan"],
            "warn": THEME["accent_amber"],
            "error": THEME["accent_red"],
        }.get(level, THEME["text_muted"])
        self.status_dot.configure(fg=dot_color)

    def _select_mode(self, target: str) -> None:
        self.mode_var.set(target)
        self.on_mode_change()

    def _parse_endpoint(self) -> Optional[tuple[str, int]]:
        host = self.host_var.get().strip()
        port_str = self.port_var.get().strip()
        if not host:
            self._set_status("请输入有效的 IP 地址（默认 192.168.4.1）。", "warn")
            return None
        try:
            port = int(port_str)
            if not 1 <= port <= 65535:
                raise ValueError
        except ValueError:
            self._set_status("端口必须为 1–65535 之间的整数（默认 5000）。", "warn")
            return None
        return host, port

    def on_connect(self) -> None:
        endpoint = self._parse_endpoint()
        if endpoint is None:
            return
        host, port = endpoint
        self.connecting = True
        self._update_connection_controls()
        self._set_status(f"正在连接 {host}:{port} ...", "warn")
        self.client.connect(host, port)

    def on_disconnect(self) -> None:
        self.connecting = False
        self.connected = False
        self.telegram_sending = False
        self._active_telegram_seq = None
        self.client.disconnect()
        self._update_connection_controls()
        self._update_capture_visual()
        self._set_status("已请求断开连接。", "info")

    def on_reconnect(self) -> None:
        endpoint = self._parse_endpoint()
        if endpoint is None:
            return
        host, port = endpoint
        self.connecting = True
        self.connected = False
        self.telegram_sending = False
        self._active_telegram_seq = None
        self._update_connection_controls()
        self._update_capture_visual()
        self._set_status(f"正在重连 {host}:{port} ...", "warn")
        self.client.reconnect(host, port)

    def on_mode_change(self) -> None:
        target = self.mode_var.get()
        if target == self.mode:
            return
        if self.telegram_sending:
            self.mode_var.set(self.mode)
            self._set_status("报文正在等待课内板确认，请稍后再切换模式。", "warn")
            return
        if self.mode == MODE_TELEGRAM:
            self._telegram_draft = self.telegram_text.get("1.0", "end-1c")
        else:
            self.client.discard_pending_realtime()
            self.capture_focused = False

        self.mode = target
        self._apply_mode_ui()
        if self.mode == MODE_TELEGRAM:
            self.telegram_text.delete("1.0", tk.END)
            if self._telegram_draft:
                self.telegram_text.insert("1.0", self._telegram_draft)
            self._update_capacity_indicator()
            self.telegram_text.focus_set()
            self._set_status("已切换到报文模式：草稿已恢复，编辑期间不会发送，按 Enter 整封提交。", "ok")
        else:
            self._update_capture_visual()
            self._set_status("已切换到实时模式：请点击右侧实时转发区获得焦点后发报。", "info")

    def _apply_mode_ui(self) -> None:
        self.realtime_panel.pack_forget()
        self.telegram_panel.pack_forget()
        if self.mode == MODE_REALTIME:
            self.realtime_panel.pack(fill=tk.BOTH, expand=True)
            self.rt_tab_btn.set_variant("tab_active")
            self.tg_tab_btn.set_variant("tab_idle")
            self.mode_info_var.set("实时（静音无字）")
        else:
            self.telegram_panel.pack(fill=tk.BOTH, expand=True)
            self.rt_tab_btn.set_variant("tab_idle")
            self.tg_tab_btn.set_variant("tab_active")
            self.mode_info_var.set("报文（整封确认）")

    def _update_connection_controls(self) -> None:
        if self.connecting:
            self.conn_badge_var.set("● 连接中...")
            self.conn_badge.configure(
                bg=THEME["amber_tint"],
                fg=THEME["accent_amber"],
                highlightbackground=THEME["accent_amber"],
            )
            self.connect_btn.set_enabled(False)
            self.disconnect_btn.set_enabled(True)
            self.reconnect_btn.set_enabled(False)
        elif self.connected:
            self.conn_badge_var.set("● 已连接")
            self.conn_badge.configure(
                bg=THEME["cyan_tint"],
                fg=THEME["accent_cyan"],
                highlightbackground=THEME["accent_cyan"],
            )
            self.connect_btn.set_enabled(False)
            self.disconnect_btn.set_enabled(True)
            self.reconnect_btn.set_enabled(True)
        else:
            self.conn_badge_var.set("○ 未连接")
            self.conn_badge.configure(
                bg=THEME["bg_elevated"],
                fg=THEME["text_secondary"],
                highlightbackground=THEME["border"],
            )
            self.connect_btn.set_enabled(True)
            self.disconnect_btn.set_enabled(False)
            self.reconnect_btn.set_enabled(True)

        self.send_btn.set_enabled(self.connected and not self.telegram_sending)
        self.clear_btn.set_enabled(not self.telegram_sending)
        self.clear_board_btn.set_enabled(self.connected and not self.telegram_sending)

    def _is_realtime_capturing(self) -> bool:
        return (
            self.mode == MODE_REALTIME
            and self.connected
            and self.window_active
            and self.capture_focused
        )

    def _update_capture_visual(self) -> None:
        if not self.connected:
            bg = THEME["bg_panel"]
            border = THEME["border"]
            ring = THEME["border"]
            core = THEME["text_muted"]
            title_fg = THEME["text_secondary"]
            self.capture_title_var.set("实时转发已暂停（未连接）")
            self.capture_hint_var.set("请先在左侧点击“连接课内板”，连接成功后点击本区域开始发报。")
        elif self._is_realtime_capturing():
            bg = THEME["cyan_tint"]
            border = THEME["accent_cyan"]
            ring = THEME["accent_cyan"]
            core = THEME["accent_cyan"]
            title_fg = THEME["accent_cyan"]
            self.capture_title_var.set("正在捕获实时输入（已聚焦）")
            self.capture_hint_var.set("可直接用电键或英文键盘输入，课内板 LCD 将实时同步更新。")
        else:
            bg = THEME["amber_tint"]
            border = THEME["accent_amber"]
            ring = THEME["accent_amber"]
            core = THEME["accent_amber"]
            title_fg = THEME["accent_amber"]
            self.capture_title_var.set("实时捕获已暂停（未聚焦）")
            self.capture_hint_var.set("请点击本区域获取键盘焦点；切离窗口或操作按钮时自动暂停转发。")

        self.capture_zone.configure(bg=bg, highlightbackground=border, highlightcolor=border)
        self.capture_inner.configure(bg=bg)
        self.capture_canvas.configure(bg=bg)
        self.capture_canvas.itemconfig(self._ring_outer, outline=ring)
        self.capture_canvas.itemconfig(self._ring_inner, fill=core)
        self.capture_title_label.configure(bg=bg, fg=title_fg)
        self.capture_hint_label.configure(bg=bg, fg=THEME["text_primary"])
        self.capture_privacy_label.configure(bg=bg, fg=THEME["text_muted"])

    def _on_root_focus_in(self, _event: tk.Event) -> None:
        self.window_active = self.root.focus_displayof() is not None
        self._update_capture_visual()

    def _on_root_focus_out(self, _event: tk.Event) -> None:
        self.root.after_idle(self._refresh_window_focus)

    def _refresh_window_focus(self) -> None:
        try:
            focused = self.root.focus_displayof()
        except tk.TclError:
            return
        self.window_active = focused is not None
        if not self.window_active:
            self.capture_focused = False
        self._update_capture_visual()

    def _on_capture_click(self, _event: tk.Event) -> None:
        self.capture_zone.focus_set()

    def _on_capture_focus_in(self, _event: tk.Event) -> None:
        self.window_active = True
        self.capture_focused = True
        self._update_capture_visual()

    def _on_capture_focus_out(self, _event: tk.Event) -> None:
        self.capture_focused = False
        self._update_capture_visual()

    def _on_capture_keypress(self, event: tk.Event) -> str:
        if not self._is_realtime_capturing():
            return "break"

        keysym = event.keysym
        if keysym in MODIFIER_KEYSYMS:
            return "break"

        if event.state & CTRL_ALT_MASK:
            return "break"

        byte_val: Optional[int] = None
        if keysym in ("Return", "KP_Enter") or event.char == "\r":
            byte_val = 0x0D
        elif keysym == "BackSpace" or event.char == "\x08":
            byte_val = 0x08
        elif event.char and len(event.char) == 1:
            code = ord(event.char)
            if 0x20 <= code <= 0x7E:
                byte_val = code

        if byte_val is None:
            self._set_status("已忽略不支持的按键（请切换英文输入法，仅支持 ASCII、空格、Enter、Backspace）。", "warn")
            return "break"

        seq = self._next_seq()
        self.client.send_realtime_byte(seq, byte_val)
        return "break"

    def _on_telegram_return(self, event: tk.Event) -> str:
        if event.state & 0x0001:
            self.telegram_text.insert(tk.INSERT, "\n")
            self._update_capacity_indicator()
            return "break"
        if event.state & CTRL_ALT_MASK:
            return "break"
        self.submit_telegram()
        return "break"

    def _on_telegram_shift_return(self, _event: tk.Event) -> str:
        self.telegram_text.insert(tk.INSERT, "\n")
        self._update_capacity_indicator()
        return "break"

    def _on_telegram_modified(self, _event: tk.Event) -> None:
        self._update_capacity_indicator()

    def _update_capacity_indicator(self) -> None:
        raw = self.telegram_text.get("1.0", "end-1c")
        max_chars = self.lcd_cols * self.lcd_rows
        if not raw:
            self.capacity_var.set(f"0/{self.lcd_rows} 行 · 0/{max_chars} 字")
            self.capacity_pill.configure(
                bg=THEME["bg_elevated"],
                fg=THEME["text_secondary"],
                highlightbackground=THEME["border"],
            )
            return
        res = validate_telegram_text(raw, cols=self.lcd_cols, rows=self.lcd_rows)
        if res.ok:
            self.capacity_var.set(f"第 {res.used_rows}/{self.lcd_rows} 行 · {res.char_count}/{max_chars} 字 ✓")
            self.capacity_pill.configure(
                bg=THEME["cyan_tint"],
                fg=THEME["accent_cyan"],
                highlightbackground=THEME["accent_cyan"],
            )
        else:
            self.capacity_var.set(f"校验未通过：{res.error}")
            self.capacity_pill.configure(
                bg=THEME["red_tint"],
                fg=THEME["accent_red"],
                highlightbackground=THEME["accent_red"],
            )

    def on_clear_board_display(self) -> None:
        if not self.connected:
            self._set_status("未连接课内板，请先连接后再清除板端显示。", "warn")
            return
        if self.telegram_sending:
            self._set_status("报文正在等待课内板确认，请稍后再清除板端显示。", "warn")
            return
        seq = self._next_seq()
        self._set_status("正在清除课内板 LCD 译文区显示...", "warn")
        self.client.send_clear_display(seq)

    def on_clear_draft(self) -> None:
        if self.telegram_sending:
            return
        self.telegram_text.delete("1.0", tk.END)
        self._telegram_draft = ""
        self._update_capacity_indicator()
        self._set_status("已清空报文草稿。", "info")

    def submit_telegram(self) -> None:
        if self.mode != MODE_TELEGRAM:
            return
        if self.telegram_sending:
            self._set_status("上一封报文正在等待课内板确认，请勿重复提交。", "warn")
            return
        if not self.connected:
            self._set_status("未连接课内板，请先连接后再发送，草稿已保留。", "warn")
            return

        raw = self.telegram_text.get("1.0", "end-1c")
        res = validate_telegram_text(raw, cols=self.lcd_cols, rows=self.lcd_rows)
        if not res.ok:
            self._update_capacity_indicator()
            self._set_status(f"无法发送：{res.error}", "error")
            return

        frame = encode_telegram_frame(res.normalized)
        seq = self._next_seq()
        self.telegram_sending = True
        self._active_telegram_seq = seq
        self._update_connection_controls()
        self._set_status("正在发送整封报文并等待课内板确认...", "warn")
        self.client.send_telegram_frame(seq, frame)

    def _schedule_poll(self) -> None:
        self._poll_job = self.root.after(30, self._poll_events)

    def _poll_events(self) -> None:
        self.process_pending_events()
        self._schedule_poll()

    def process_pending_events(self) -> None:
        """Process all queued worker events on the Tk main thread."""
        while True:
            try:
                event = self.client.event_queue.get_nowait()
            except queue.Empty:
                break
            kind = event[0]
            if kind == "connected":
                _, host, port = event
                self.connecting = False
                self.connected = True
                if self.mode == MODE_REALTIME and self.window_active:
                    self.capture_zone.focus_set()
                self._update_connection_controls()
                self._update_capture_visual()
                self._set_status(f"已连接到 {host}:{port}。", "ok")
            elif kind == "connect_failed":
                _, msg = event
                self.connecting = False
                self.connected = False
                self._update_connection_controls()
                self._update_capture_visual()
                self._set_status(msg, "error")
            elif kind == "disconnected":
                _, reason = event
                self.connecting = False
                self.connected = False
                if self.telegram_sending:
                    self.telegram_sending = False
                    self._active_telegram_seq = None
                self._update_connection_controls()
                self._update_capture_visual()
                self._set_status(reason, "warn")
            elif kind == "realtime_ok":
                if self.mode == MODE_REALTIME and self.connected:
                    self._set_status("实时转发正常（课内板已回显确认）。", "ok")
            elif kind == "realtime_fail":
                _, _seq, reason = event
                self._set_status(reason, "error")
            elif kind == "telegram_ok":
                _, seq = event
                if seq == self._active_telegram_seq:
                    self.telegram_sending = False
                    self._active_telegram_seq = None
                    self._telegram_draft = ""
                    self.telegram_text.delete("1.0", tk.END)
                    self._update_capacity_indicator()
                    self._update_connection_controls()
                    self._set_status("报文已送达并经课内板确认（草稿已清空）。", "ok")
            elif kind == "telegram_fail":
                _, seq, reason = event
                if seq == self._active_telegram_seq or self._active_telegram_seq is None:
                    self.telegram_sending = False
                    self._active_telegram_seq = None
                    self._update_connection_controls()
                    self._set_status(reason, "error")
            elif kind == "clear_ok":
                self._set_status("已清除课内板 LCD 译文区显示。", "ok")
            elif kind == "clear_fail":
                _, _seq, reason = event
                self._set_status(reason, "error")

    def on_close(self) -> None:
        if self._poll_job is not None:
            try:
                self.root.after_cancel(self._poll_job)
            except tk.TclError:
                pass
            self._poll_job = None
        self.client.shutdown()
        self.root.destroy()


def main() -> int:
    parser = argparse.ArgumentParser(description="Telegraph Studio · 课内电报双模式桌面上位机")
    parser.add_argument("--host", default=DEFAULT_HOST, help="课内板 TCP IP 地址（默认 192.168.4.1）")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help="课内板 TCP 端口（默认 5000）")
    parser.add_argument("--cols", type=int, default=DEFAULT_LCD_COLS, help="LCD 每行字符数（480x800 屏默认 17）")
    parser.add_argument("--rows", type=int, default=DEFAULT_LCD_ROWS, help="LCD 行数（480x800 屏默认 7）")
    args = parser.parse_args()

    root = tk.Tk()
    _enable_windows_dpi_and_dark_titlebar(root)
    TelegraphApp(root, host=args.host, port=args.port, lcd_cols=args.cols, lcd_rows=args.rows)
    root.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
