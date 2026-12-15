#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"

/* 启动 NimBLE。连接回调在 NimBLE 任务中运行。 */
esp_err_t Bluetooth_Init(void (*connection_changed)(bool connected));

/* 由单个应用任务调用，发送一个 ASCII 字母、空格、0 或 1。 */
esp_err_t Bluetooth_Send(uint8_t ascii);

/* 读取主机最新写入的 LED 报告。位 0、1、2 分别为 Num/Caps/Scroll Lock。 */
bool Bluetooth_Receive(uint8_t *leds, TickType_t timeout);

/* 蓝牙键盘就绪后由应用任务单次调用，输入固定文本 SOS sos 01。 */
esp_err_t Bluetooth_TestKeyboard(void);
