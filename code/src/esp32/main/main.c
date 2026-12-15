#include "Bluetooth.h"
#include "UART_ESP2STM.h"
#include "sdkconfig.h"

#include "esp_log.h"

static const char *TAG = "telegraph";

static void report_connection(bool connected)
{
    const uint8_t *status = (const uint8_t *)(connected ? "BLE:1\n" : "BLE:0\n");
    const int length = sizeof("BLE:0\n") - 1;
    if (UART_ESP2STM_Send(status, length) != length) {
        ESP_LOGW(TAG, "Failed to report BLE connection to STM32");
    }
}

static void forward_characters(unsigned port, const uint8_t *bytes, int length)
{
    if (length < 0) {
        ESP_LOGW(TAG, "UART%u read failed", port);
        return;
    }
    int sent = 0;
    int not_ready = 0;
    for (int i = 0; i < length; i++) {
        esp_err_t err = Bluetooth_Send(bytes[i]);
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
        ESP_LOGD(TAG, "UART%u: sent %d keyboard character(s)", port, sent);
    }
}

static void process_uart_input(void)
{
    uint8_t bytes[32];
    int length = UART_ESP2STM_Receive(bytes, sizeof(bytes), pdMS_TO_TICKS(20));
    forward_characters(1, bytes, length);
#ifdef CONFIG_TELEGRAPH_UART0_TEST
    length = UART_TestConsole(bytes, sizeof(bytes));
    forward_characters(0, bytes, length);
#endif
}

static void process_keyboard_status(void)
{
    uint8_t leds;
    if (Bluetooth_Receive(&leds, 0)) {
        ESP_LOGD(TAG, "Keyboard LEDs: 0x%02x", (unsigned)leds);
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(UART_ESP2STM_Init());
    ESP_LOGI(TAG, "UART1 ready for STM32 at 115200 baud");
    report_connection(false);
    ESP_ERROR_CHECK(Bluetooth_Init(report_connection));

#ifdef CONFIG_TELEGRAPH_UART0_TEST
    ESP_ERROR_CHECK(UART_TestConsoleInit());
    ESP_LOGI(TAG, "UART0 keyboard test input enabled at %d baud", CONFIG_ESP_CONSOLE_UART_BAUDRATE);
#endif
    while (true) {
        process_uart_input();
        process_keyboard_status();
    }
}
