/*
 * ble_main.c
 *
 *  Created on: 04.12.2026
 *      Author: andreas
 */


/* Includes */
/* STD APIs */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* ESP APIs */
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "snc_service.h"

static char *TAG="MAIN";

int cnt=1;


int data_proc_cb(const char *data) {
	ESP_LOGI(TAG, "%s: received data '%s'", __func__, data?data:"");

	char txt[BLE_MESSAGE_LEN];
	snprintf(txt, sizeof(txt), "%d:%s", cnt++, data);

	ESP_LOGI(TAG, "%s: message sent '%s'", __func__, txt);

	send_string_to_client(txt);

	return 0;
}


void app_main(void) {
	esp_err_t ret; // To store the return code

	ret = nvs_flash_init();
	if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
			ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
		ESP_ERROR_CHECK(nvs_flash_erase());
		ret = nvs_flash_init();
	}
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "failed to initialize nvs flash, error code: %d ", ret);
		return;
	}

	ESP_ERROR_CHECK(simple_ble_init(data_proc_cb));

	ESP_LOGI(TAG, "%s: start MAIN LOOP", __func__);

    int delay = 10000; // 10 sec
    while(1) {
    	vTaskDelay( pdMS_TO_TICKS(delay) );
    }
}

