#include "Bluetooth.h"
#include "UART_ESP2STM.h"
#include "sdkconfig.h"

#ifdef CONFIG_TELEGRAPH_UART0_TEST
#include "driver/uart.h"
#endif
#include "esp_log.h"

static const char *TAG = "telegraph";

static void report_connection(bool connected)
{
    const uint8_t *status = (const uint8_t *)(connected ? "BLE:1\n" : "BLE:0\n");
    UART_ESP2STM_Send(status, sizeof("BLE:0\n") - 1);
}

static void forward_characters(unsigned port, const uint8_t *bytes, int length)
{
    int sent = 0;
    int not_ready = 0;
    for (int i = 0; i < length; i++) {
        esp_err_t err = Bluetooth_send(bytes[i]);
        if (err == ESP_OK) {
            sent++;
        } else if (err == ESP_ERR_INVALID_STATE) {
            not_ready++;
        } else if (err != ESP_ERR_INVALID_ARG) {
            ESP_LOGW(TAG, "UART%u keyboard send failed: %s", port, esp_err_to_name(err));
        }
    }
    if (not_ready > 0) {
        ESP_LOGW(TAG, "UART%u: dropped %d character(s), BLE keyboard not ready", port, not_ready);
    }
    if (sent > 0) {
        ESP_LOGI(TAG, "UART%u: sent %d keyboard character(s)", port, sent);
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(UART_ESP2STM_Init());
    ESP_LOGI(TAG, "UART1 ready for STM32 at 115200 baud");
    report_connection(false);
    ESP_ERROR_CHECK(Bluetooth_init(report_connection));

#ifdef CONFIG_TELEGRAPH_UART0_TEST
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0));
    ESP_LOGI(TAG, "UART0 keyboard test input enabled at %d baud", CONFIG_ESP_CONSOLE_UART_BAUDRATE);
#endif
    while (true) {
        uint8_t bytes[32];
        int length = UART_ESP2STM_Receive(bytes, sizeof(bytes), pdMS_TO_TICKS(20));
        if (length > 0) {
            ESP_LOGI(TAG, "UART1: received %d byte(s) from STM32", length);
            forward_characters(1, bytes, length);
        }
#ifdef CONFIG_TELEGRAPH_UART0_TEST
        length = uart_read_bytes(UART_NUM_0, bytes, sizeof(bytes), 0);
        forward_characters(0, bytes, length);
#endif
        uint8_t leds;
        if (Bluetooth_recieve(&leds, 0)) {
            ESP_LOGD(TAG, "Keyboard LEDs: 0x%02x", (unsigned)leds);
        }
    }
}
