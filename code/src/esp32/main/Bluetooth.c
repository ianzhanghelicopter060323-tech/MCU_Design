#include "Bluetooth.h"

#include "esp_log.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/dis/ble_svc_dis.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "services/hid/ble_svc_hid.h"

void ble_store_config_init(void);

static const char *TAG = "Bluetooth";
static const char device_name[] = "Morse Keyboard";
static const uint16_t keyboard_appearance = 0x03c1;

/* 8 字节键盘输入报告和 1 字节 LED 输出报告，报告 ID 为 1。 */
static const uint8_t report_map[] = {
    0x05, 0x01, 0x09, 0x06, 0xa1, 0x01, 0x85, 0x01, // 键盘应用集合
    0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, // 修饰键
    0x75, 0x08, 0x95, 0x01, 0x81, 0x01,             // 保留字节
    0x19, 0x00, 0x29, 0x65, 0x15, 0x00, 0x25, 0x65,
    0x75, 0x08, 0x95, 0x06, 0x81, 0x00,             // 六个按键码
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00,
    0x25, 0x01, 0x75, 0x01, 0x95, 0x05, 0x91, 0x02, // LED 位
    0x75, 0x03, 0x95, 0x01, 0x91, 0x01, 0xc0,
};

static const uint8_t hid_info[] = {0x11, 0x01, 0x00, 0x02};
/* 实验固件沿用 ESP-IDF HID 示例的 USB VID/PID。 */
static const uint8_t pnp_id[] = {0x02, 0xc0, 0x16, 0xdf, 0x05, 0x00, 0x01};
static const uint8_t input_reference[] = {1, BLE_SVC_HID_RPT_TYPE_INPUT};
static const uint8_t output_reference[] = {1, BLE_SVC_HID_RPT_TYPE_OUTPUT};
static const uint8_t released_keys[8];
/* 多等一个 tick，避免在 tick 边界附近调用时缩短 20 ms 间隔。 */
static const TickType_t key_report_interval = pdMS_TO_TICKS(20) + 1;

static QueueHandle_t led_queue;
static void (*link_callback)(bool);
static uint8_t own_address_type;
static uint16_t input_handle;
static portMUX_TYPE state_lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    uint16_t handle;
    unsigned generation;
    uint8_t leds;
    bool encrypted;
    bool subscribed;
    bool suspended;
} link = { .handle = BLE_HS_CONN_HANDLE_NONE };

static int append_value(struct os_mbuf *buffer, const void *value, size_t size)
{
    return os_mbuf_append(buffer, value, size) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int hid_access(uint16_t conn_handle, uint16_t attr_handle,
                      struct ble_gatt_access_ctxt *context, void *arg)
{
    if (context->op == BLE_GATT_ACCESS_OP_READ_DSC) {
        return append_value(context->om, arg, sizeof(input_reference));
    }

    uint16_t uuid = ble_uuid_u16(context->chr->uuid);
    if (context->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        switch (uuid) {
        case BLE_SVC_HID_CHR_UUID16_HID_INFO:
            return append_value(context->om, hid_info, sizeof(hid_info));
        case BLE_SVC_HID_CHR_UUID16_REPORT_MAP:
            return append_value(context->om, report_map, sizeof(report_map));
        case BLE_SVC_DIS_CHR_UUID16_PNP_ID:
            return append_value(context->om, pnp_id, sizeof(pnp_id));
        case BLE_SVC_HID_CHR_UUID16_RPT:
            if (attr_handle == input_handle) {
                return append_value(context->om, released_keys, sizeof(released_keys));
            }
            portENTER_CRITICAL(&state_lock);
            uint8_t leds = link.leds;
            portEXIT_CRITICAL(&state_lock);
            return append_value(context->om, &leds, sizeof(leds));
        default:
            return BLE_ATT_ERR_UNLIKELY;
        }
    }

    uint8_t value;
    if (OS_MBUF_PKTLEN(context->om) != sizeof(value) ||
        os_mbuf_copydata(context->om, 0, sizeof(value), &value) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    if (uuid == BLE_SVC_HID_CHR_UUID16_HID_CTRL_PT) {
        if (value > 1) {
            return BLE_ATT_ERR_VALUE_NOT_ALLOWED;
        }
        portENTER_CRITICAL(&state_lock);
        link.suspended = value == 0;
        portEXIT_CRITICAL(&state_lock);
    } else {
        portENTER_CRITICAL(&state_lock);
        link.leds = value;
        portEXIT_CRITICAL(&state_lock);
        xQueueOverwrite(led_queue, &value);
    }
    return 0;
}

static struct ble_gatt_dsc_def input_descriptors[] = {
    {
        .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_DSC_UUID16_RPT_REF),
        .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC,
        .access_cb = hid_access,
        .arg = (void *)input_reference,
    },
    {0},
};

static struct ble_gatt_dsc_def output_descriptors[] = {
    {
        .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_DSC_UUID16_RPT_REF),
        .att_flags = BLE_ATT_F_READ | BLE_ATT_F_READ_ENC,
        .access_cb = hid_access,
        .arg = (void *)output_reference,
    },
    {0},
};

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_UUID16),
        .characteristics = (const struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_HID_INFO),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC,
            },
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_REPORT_MAP),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC,
            },
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_HID_CTRL_PT),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC,
            },
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_RPT),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &input_handle,
                .descriptors = input_descriptors,
            },
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_HID_CHR_UUID16_RPT),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC,
                .descriptors = output_descriptors,
            },
            {0},
        },
    },
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(BLE_SVC_DIS_UUID16),
        .characteristics = (const struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(BLE_SVC_DIS_CHR_UUID16_PNP_ID),
                .access_cb = hid_access,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {0},
        },
    },
    {0},
};

static int gap_event(struct ble_gap_event *event, void *arg);

static void start_advertising(void)
{
    static const ble_uuid16_t hid_uuid = BLE_UUID16_INIT(BLE_SVC_HID_UUID16);
    const struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids16 = &hid_uuid,
        .num_uuids16 = 1,
        .uuids16_is_complete = 1,
        .appearance = keyboard_appearance,
        .appearance_is_present = 1,
        .name = (const uint8_t *)device_name,
        .name_len = sizeof(device_name) - 1,
        .name_is_complete = 1,
    };
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc == 0) {
        rc = ble_gap_adv_start(own_address_type, NULL, BLE_HS_FOREVER, &params,
                               gap_event, NULL);
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "Advertising failed: %d", rc);
    }
}

static void set_connection(uint16_t handle)
{
    portENTER_CRITICAL(&state_lock);
    bool changed = link.handle != handle;
    link.handle = handle;
    link.generation++;
    link.encrypted = false;
    link.subscribed = false;
    link.suspended = false;
    link.leds = 0;
    portEXIT_CRITICAL(&state_lock);
    xQueueReset(led_queue);
    if (changed) {
        bool connected = handle != BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "BLE link %s", connected ? "connected" : "disconnected");
        if (link_callback != NULL) {
            link_callback(connected);
        }
    }
}

/* 调用方持有 state_lock。 */
static bool keyboard_ready(void)
{
    return link.encrypted && link.subscribed && !link.suspended;
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT: {
        if (event->connect.status != 0) {
            start_advertising();
            break;
        }
        set_connection(event->connect.conn_handle);
        int rc = ble_gap_security_initiate(event->connect.conn_handle);
        if (rc != 0 && rc != BLE_HS_EALREADY) {
            ESP_LOGW(TAG, "Security initiation failed: %d", rc);
        }
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT:
        set_connection(BLE_HS_CONN_HANDLE_NONE);
        start_advertising();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        start_advertising();
        break;
    case BLE_GAP_EVENT_ENC_CHANGE: {
        struct ble_gap_conn_desc connection;
        bool encrypted = event->enc_change.status == 0 &&
                         ble_gap_conn_find(event->enc_change.conn_handle, &connection) == 0 &&
                         connection.sec_state.encrypted;
        portENTER_CRITICAL(&state_lock);
        bool was_ready = keyboard_ready();
        if (link.handle == event->enc_change.conn_handle) {
            link.encrypted = encrypted;
        }
        bool ready = keyboard_ready();
        portEXIT_CRITICAL(&state_lock);
        ESP_LOGI(TAG, "BLE encryption %s (status %d)", encrypted ? "enabled" : "unavailable",
                 event->enc_change.status);
        if (ready && !was_ready) {
            ESP_LOGI(TAG, "BLE keyboard ready");
        }
        break;
    }
    case BLE_GAP_EVENT_SUBSCRIBE: {
        if (input_handle != event->subscribe.attr_handle) {
            break;
        }
        portENTER_CRITICAL(&state_lock);
        bool was_ready = keyboard_ready();
        if (link.handle == event->subscribe.conn_handle) {
            link.subscribed = event->subscribe.cur_notify;
        }
        bool ready = keyboard_ready();
        portEXIT_CRITICAL(&state_lock);
        ESP_LOGI(TAG, "HID input notifications %s", event->subscribe.cur_notify ? "enabled" : "disabled");
        if (ready && !was_ready) {
            ESP_LOGI(TAG, "BLE keyboard ready");
        }
        break;
    }
    }
    return 0;
}

static void host_sync(void)
{
    int rc = ble_hs_id_infer_auto(0, &own_address_type);
    if (rc == 0) {
        start_advertising();
    } else {
        ESP_LOGE(TAG, "Address selection failed: %d", rc);
    }
}

static void host_reset(int reason)
{
    set_connection(BLE_HS_CONN_HANDLE_NONE);
    ESP_LOGW(TAG, "NimBLE reset: %d", reason);
}

static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t Bluetooth_Init(void (*connection_changed)(bool connected))
{
    if (led_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        return err;
    }

    led_queue = xQueueCreate(1, sizeof(uint8_t));
    if (led_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }
    err = nimble_port_init();
    if (err != ESP_OK) {
        vQueueDelete(led_queue);
        led_queue = NULL;
        return err;
    }

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_hs_cfg.sync_cb = host_sync;
    ble_hs_cfg.reset_cb = host_reset;
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    int rc = ble_svc_gap_device_name_set(device_name);
    if (rc == 0) {
        rc = ble_svc_gap_device_appearance_set(keyboard_appearance);
    }
    if (rc == 0) {
        rc = ble_gatts_count_cfg(services);
    }
    if (rc == 0) {
        rc = ble_gatts_add_svcs(services);
    }
    if (rc == 0) {
        ble_store_config_init();
        link_callback = connection_changed;
        err = esp_nimble_enable(host_task);
        if (err == ESP_OK) {
            return ESP_OK;
        }
    } else {
        ESP_LOGE(TAG, "GATT configuration failed: %d", rc);
        err = ESP_FAIL;
    }
    nimble_port_deinit();
    vQueueDelete(led_queue);
    led_queue = NULL;
    return err;
}

static int notify_keys(uint16_t handle, const uint8_t keys[8])
{
    struct os_mbuf *packet = ble_hs_mbuf_from_flat(keys, sizeof(released_keys));
    if (packet == NULL) {
        return BLE_HS_ENOMEM;
    }
    return ble_gatts_notify_custom(handle, input_handle, packet);
}

esp_err_t Bluetooth_Send(uint8_t ascii)
{
    uint8_t keys[8] = {0};
    bool uppercase = ascii >= 'A' && ascii <= 'Z';
    bool lowercase = ascii >= 'a' && ascii <= 'z';
    if (uppercase) {
        keys[2] = ascii - 'A' + 0x04;
    } else if (lowercase) {
        keys[2] = ascii - 'a' + 0x04;
    } else if (ascii == '\r') {
        keys[2] = 0x28; // Enter
    } else if (ascii == '\b') {
        keys[2] = 0x2a; // Backspace
    } else if (ascii == ' ') {
        keys[2] = 0x2c;
    } else if (ascii == '0') {
        keys[2] = 0x27;
    } else if (ascii >= '1' && ascii <= '9') {
        keys[2] = 0x1e + (ascii - '1');
    } else {
        return ESP_ERR_INVALID_ARG;
    }

    portENTER_CRITICAL(&state_lock);
    uint16_t handle = link.handle;
    unsigned generation = link.generation;
    bool ready = keyboard_ready();
    bool caps_lock = (link.leds & 0x02) != 0;
    portEXIT_CRITICAL(&state_lock);
    if (!ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if ((uppercase || lowercase) && uppercase != caps_lock) {
        keys[0] = 0x02; // 左 Shift
    }

    int rc = notify_keys(handle, keys);
    if (rc != 0) {
        return rc == BLE_HS_ENOMEM ? ESP_ERR_NO_MEM : ESP_FAIL;
    }

    /* 给主机留出处理按下报告的时间，再发送释放报告。 */
    vTaskDelay(key_report_interval);

    /* 发送释放报告，临时缓冲不足时等待一个 tick 再试。 */
    for (unsigned attempt = 0; attempt < 3; attempt++) {
        portENTER_CRITICAL(&state_lock);
        bool same_connection = link.generation == generation;
        portEXIT_CRITICAL(&state_lock);
        if (!same_connection) {
            return ESP_ERR_INVALID_STATE;
        }
        rc = notify_keys(handle, released_keys);
        if (rc == 0) {
            /* 让包括相同按键在内的下一个字符从释放状态开始。 */
            vTaskDelay(key_report_interval);
            return ESP_OK;
        }
        if (rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY) {
            break;
        }
        vTaskDelay(1);
    }
    ESP_LOGW(TAG, "Key release failed: %d", rc);
    return ESP_FAIL;
}

bool Bluetooth_Receive(uint8_t *leds, TickType_t timeout)
{
    return leds != NULL && led_queue != NULL &&
           xQueueReceive(led_queue, leds, timeout) == pdTRUE;
}

esp_err_t Bluetooth_TestKeyboard(void)
{
    static const uint8_t text[] = "SOS sos 01";
    for (size_t i = 0; i < sizeof(text) - 1; ++i) {
        esp_err_t err = Bluetooth_Send(text[i]);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}
