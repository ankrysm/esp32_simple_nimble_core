/*
 * snc_main.c
 *
 * Example application for use of the simple nimble core library
 *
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
#include "nvs.h"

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

	snc_send_string_to_client(txt);

	return 0;
}


void app_main(void) {
	esp_err_t ret; // To store the return code

	ESP_LOGI(TAG, "%s: initial: free_heap_size=%u, minimum_free_heap_size=%u"
			, __func__
			, esp_get_free_heap_size()
			, esp_get_minimum_free_heap_size()
	);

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

	ESP_LOGI(TAG, "%s: after flash init: free_heap_size=%u, minimum_free_heap_size=%u"
			, __func__
			, esp_get_free_heap_size()
			, esp_get_minimum_free_heap_size()
	);

	//int snc_timeout=60000;
	ESP_LOGI(TAG, "%s: start MAIN LOOP", __func__);

	snc_config_t config={
			.callback = data_proc_cb,
			.device_name = "XXXXX",
			.session_timeout_millies = 0, //60000,
			.server_timeout_millies = 60000
	};

	snc_init(&config);
	snc_send_string_to_client("welcome");

    int delay = 10000; // 10 sec
    int cnt_down_for_reinitialisation = 99; // for reinitialisation
    bool snc_is_up=false;

    while(1) {
		snc_is_up = is_snc_up();

		if ( snc_is_up) {
			cnt_down_for_reinitialisation = 4;
		} else {
			cnt_down_for_reinitialisation--;

			if ( cnt_down_for_reinitialisation == 0 ) {
				//init
				snc_init(&config);
				snc_is_up = is_snc_up();
			}
		}

		vTaskDelay( pdMS_TO_TICKS(delay) );
    	ESP_LOGI(TAG, "%s: cdwn:%d, SNC is %s, free_heap_size=%u, minimum_free_heap_size=%u"
    			, __func__
				, cnt_down_for_reinitialisation
				, (snc_is_up ? "up":"down")
				, esp_get_free_heap_size()
				, esp_get_minimum_free_heap_size()
    	);

    }

}

