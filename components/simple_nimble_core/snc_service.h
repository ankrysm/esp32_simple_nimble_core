/*
 * snc_service.h
 *
 *  Created on: 08.12.2026
 *      Author: andreas
 */

#ifndef COMPONENTS_SIMPLE_NIMBLE_CORE_SNC_SERVICE_H_
#define COMPONENTS_SIMPLE_NIMBLE_CORE_SNC_SERVICE_H_


/* Includes */
/* STD APIs */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

/* ESP APIs */
#include "esp_log.h"
//#include "nvs_flash.h"
#include "sdkconfig.h"

/* FreeRTOS APIs */
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

/* NimBLE stack APIs */
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

/* NimBLE GAP APIs */
#include "host/ble_gap.h"
#include "services/gap/ble_svc_gap.h"

/* NimBLE GATT APIs */
#include "host/ble_gatt.h"
#include "services/gatt/ble_svc_gatt.h"

/* Defines */
#define BLE_GAP_APPEARANCE_GENERIC_TAG 0x0200
#define BLE_GAP_LE_ROLE_PERIPHERAL 0x00

#define BLE_MESSAGE_LEN 50 // TODO max. payload in NimBLE is 27 bytes


typedef int (*data_processing)(const char *data);

typedef struct snc_config {
	data_processing callback;
	char *device_name;

	int session_timeout_millies;// if > 0 : disconnect session after inactivity
	int server_timeout_millies;// if > 0 : shutdown server if a connection is not established within the timeout period
} snc_config_t;


/* Prototypes */
esp_err_t snc_init(snc_config_t *config);
void snc_cleanup();
bool is_snc_up();
void snc_send_string_to_client(const char *str);


#endif /* COMPONENTS_SIMPLE_NIMBLE_CORE_SNC_SERVICE_H_ */
