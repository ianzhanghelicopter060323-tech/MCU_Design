#include "UART_ESP2STM.h"

#include "driver/uart.h"

static const uart_port_t esp2stm_uart = UART_NUM_1;

esp_err_t UART_ESP2STM_Init(void)
{
    const uart_config_t config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_param_config(esp2stm_uart, &config);
    if (err != ESP_OK) {
        return err;
    }
    err = uart_set_pin(esp2stm_uart, 1, 0, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        return err;
    }
    return uart_driver_install(esp2stm_uart, 256, 256, 0, NULL, 0);
}

int UART_ESP2STM_Send(const uint8_t *data, size_t length)
{
    return uart_write_bytes(esp2stm_uart, data, length);
}

int UART_ESP2STM_Receive(uint8_t *data, size_t capacity, TickType_t timeout)
{
    return uart_read_bytes(esp2stm_uart, data, capacity, timeout);
}

esp_err_t UART_TestEcho(void)
{
    uint8_t bytes[32];
    int length = UART_ESP2STM_Receive(bytes, sizeof(bytes), pdMS_TO_TICKS(20));
    if (length < 0) {
        return ESP_FAIL;
    }
    if (length > 0 && UART_ESP2STM_Send(bytes, length) != length) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

#ifdef CONFIG_TELEGRAPH_UART0_TEST
esp_err_t UART_TestConsoleInit(void)
{
    return uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
}

int UART_TestConsole(uint8_t *data, size_t capacity)
{
    return uart_read_bytes(UART_NUM_0, data, capacity, 0);
}
#endif
