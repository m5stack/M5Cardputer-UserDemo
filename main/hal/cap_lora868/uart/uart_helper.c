/* Based on the ESP-IDF UART Echo Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include "uart_helper.h"
#include "../../hal_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "sdkconfig.h"

#define GPS_UART UART_NUM_2
#define BUF_SIZE 512

static gps_uart_helper_on_msg_callback_t _on_msg;

static void gps_task(void *arg)
{
    char data[BUF_SIZE];
    while (1) {
        int len = uart_read_bytes(GPS_UART, data, sizeof(data) - 1, portMAX_DELAY);
        if (len > 0) {
            data[len] = '\0';
            _on_msg(data);
        }
    }
}

bool gps_uart_helper_init(gps_uart_helper_on_msg_callback_t callback)
{
    const uart_config_t config = {
        .baud_rate  = 115200,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    int flags = 0;
#if CONFIG_UART_ISR_IN_IRAM
    flags = ESP_INTR_FLAG_IRAM;
#endif
    if (!callback || uart_driver_install(GPS_UART, BUF_SIZE * 2, 0, 0, NULL, flags) != ESP_OK) {
        return false;
    }
    // Propagate setup failures to the app before starting the UART task.
    _on_msg = callback;
    if (gpio_reset_pin(HAL_PIN_GPS_TX) != ESP_OK || gpio_reset_pin(HAL_PIN_GPS_RX) != ESP_OK ||
        uart_param_config(GPS_UART, &config) != ESP_OK ||
        uart_set_pin(GPS_UART, HAL_PIN_GPS_TX, HAL_PIN_GPS_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
        xTaskCreate(gps_task, "gps_uart", 4096, NULL, 10, NULL) != pdPASS) {
        uart_driver_delete(GPS_UART);
        return false;
    }
    return true;
}
