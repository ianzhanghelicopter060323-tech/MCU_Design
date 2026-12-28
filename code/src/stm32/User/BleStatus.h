#ifndef BLE_STATUS_H
#define BLE_STATUS_H

// ESP32 上报的是链路状态，不代表 HID 已就绪。
typedef enum { BLE_UNKNOWN, BLE_DISCONNECTED, BLE_CONNECTED } BleStatus;

#endif
