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

#define BLE_MESSAGE_LEN 20 // max. payload in NimBLE is 27 bytes

#define SNC_UUID_WRITE "21CE62D2-58E5-48BB-BC4D-B18A40BC29AA"
#define SNC_UUID_READ  "21CE62D2-58E5-48BB-BC4D-B18A40BC29AB"

typedef int (*data_processing)(const char *data);

/* Prototypes */
esp_err_t simple_ble_init(data_processing cb);

void send_string_to_client(const char *str);


#endif /* COMPONENTS_SIMPLE_NIMBLE_CORE_SNC_SERVICE_H_ */
