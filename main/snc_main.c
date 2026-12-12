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
			.session_timeout_millies = 60000,
			.server_timeout_millies = 60000
	};

	snc_init(&config);
	snc_send_string_to_client("welcome");

    int delay = 10000; // 10 sec
    int cnt_down = 99;
    bool snc_is_up=false;

    while(1) {
		snc_is_up = is_snc_up();

		if ( snc_is_up) {
			cnt_down = 12;
		} else {
			cnt_down--;

			if ( cnt_down == 0 ) {
				//init
				snc_init(&config);
			}
		}

		vTaskDelay( pdMS_TO_TICKS(delay) );
    	ESP_LOGI(TAG, "%s: cdwn:%d, SNC is %s, free_heap_size=%u, minimum_free_heap_size=%u"
    			, __func__
				, cnt_down
				, (snc_is_up ? "up":"down")
				, esp_get_free_heap_size()
				, esp_get_minimum_free_heap_size()
    	);

    }

//	enum {
//		ph_init=0,
//		ph_start_snc,
//		ph_wait_for_stop_snc,
//		ph_stop_snc,
//		ph_wait_for_start_snc,
//	} phase;
//
//	phase = ph_init;
//
//
//	int cntdown=0;
//    while(1) {
//    	switch(phase) {
//    	case ph_init:
//    	case ph_start_snc:
//    		ESP_LOGI(TAG, "%s: init bluetooth stack", __func__);
//    		ESP_ERROR_CHECK_WITHOUT_ABORT(snc_init(data_proc_cb, snc_timeout));
//    		phase = ph_wait_for_stop_snc;
//    		cntdown = 120;
//    		break;
//    	case ph_wait_for_stop_snc:
//    		cntdown--;
//    		if ( cntdown == 0) {
//    			phase = ph_stop_snc;
//    		}
//    		break;
//    	case ph_stop_snc:
//			ESP_LOGI(TAG, "%s: cleanup bluetooth stack", __func__);
//			snc_cleanup();
//			phase = ph_wait_for_start_snc;
//			cntdown=1;
//			break;
//    	case ph_wait_for_start_snc:
//    		cntdown--;
//    		if ( cntdown == 0) {
//    			phase = ph_start_snc;
//    		}
//    		break;
//
//    	default:
//    		ESP_LOGE(TAG, "%s: unexpected phase %d", __func__, phase);
//
//    	}
//    	vTaskDelay( pdMS_TO_TICKS(delay) );
//    	ESP_LOGI(TAG, "%s: ph:%d, cdwn:%d, free_heap_size=%u, minimum_free_heap_size=%u"
//    			, __func__
//				, phase
//				, cntdown
//				, esp_get_free_heap_size()
//				, esp_get_minimum_free_heap_size()
//    	);


//    	if ( cntdown > 0) {
//    		cntdown--;
//    		if ( cntdown==0) {
//    			ESP_LOGI(TAG, "%s: start cleanup bluetooth stack", __func__);
//    			snc_cleanup();
//    		}
//    	}

//    }
}

