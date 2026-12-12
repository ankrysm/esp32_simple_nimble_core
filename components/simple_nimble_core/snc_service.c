/*
 * snc_service.c
 *
 * use code from NimBLE_GATT_Server example
 *
 *  Created on: 07.12.2026
 *      Author: andreas
 */


#include "snc_service.h"

static const char *TAG = "BLE_SRVC";

// Library function declarations
void ble_store_config_init(void);

static uint16_t conn_handle=0;
static bool snc_is_up = false;

// ************** Timer Util ***************************

typedef enum {
	timer4session,
	timer4server,
	timer_handle_max,
} timer_handle_t;

static TimerHandle_t snc_timer_handle[timer_handle_max] = {NULL};
static SemaphoreHandle_t snc_timer_mutex = NULL;
static int snc_session_timeout_millies=0;
static int snc_server_timeout_millies=0;
static char *device_name = NULL;

// some protos
static void snc_session_timer_cb( TimerHandle_t xTimer );
static void snc_server_timer_cb( TimerHandle_t xTimer );
static void gatt_svr_subscribe_cb(struct ble_gap_event *event);
static void gatt_svr_reset_subscription(void);

static bool snc_mutex_lock() {
	if ( !snc_timer_mutex) {
		snc_timer_mutex = xSemaphoreCreateMutex();
	}
	const int delayMillies=500;
	return xSemaphoreTake(snc_timer_mutex, pdMS_TO_TICKS(delayMillies)) == pdTRUE;
}

static void snc_mutex_unlock() {
	xSemaphoreGive(snc_timer_mutex);
}

/**
 * handle the session timer
 * timer_todo:
 *  0 - Initialize the timer
 *  1 - start/restart then timer
 *  2 - stop timer
 *  3 - delete the timer
 */
static void snc_handle_timer(timer_handle_t th_idx, int timer_todo) {
	int timeout_millies = 0;
	TimerCallbackFunction_t timer_cb = NULL;
	switch(th_idx) {
	case timer4session:
		timeout_millies = snc_session_timeout_millies;
		timer_cb = snc_session_timer_cb;
		break;
	case timer4server:
		timeout_millies = snc_server_timeout_millies;
		timer_cb = snc_server_timer_cb;
		break;
	default:
		ESP_LOGE(TAG, "%s: unexpected th_idx:%d", __func__, th_idx);
		return;
	}

	//if (snc_mutex_lock()) {

	switch (timer_todo) {
	case 0: // Init
		if ( snc_timer_handle[th_idx]) {
			ESP_LOGE(TAG, "%s: timer handle is not null while init, delete timer", __func__);
			xTimerDelete(snc_timer_handle[th_idx], pdMS_TO_TICKS(500));
			snc_timer_handle[th_idx] = NULL;
		}
		if ( timeout_millies > 0) {
			snc_timer_handle[th_idx] = xTimerCreate(
					NULL,
					pdMS_TO_TICKS(timeout_millies),
					pdFALSE, // one shot
					( void * ) 0,
					timer_cb
			);
			ESP_LOGI(TAG, "%s: session timer created, timeout:%d", __func__, timeout_millies);
		} else {
			ESP_LOGI(TAG, "%s: no session timer created, timeout:%d", __func__, timeout_millies);
		}
		break;
	case 1: // start/restart timer
		if ( timeout_millies > 0 ) {
			if ( snc_timer_handle[th_idx]) {
				xTimerStart(snc_timer_handle[th_idx], 0);
			} else {
				ESP_LOGE(TAG, "%s: start timer failed, timer not initialized", __func__);
			}
		}
		break;
	case 2: // stop timer
		if ( xTimerIsTimerActive(snc_timer_handle[th_idx])) {
			xTimerStop(snc_timer_handle[th_idx],  pdMS_TO_TICKS(500));
		}
		break;
	case 3: // delete timer
		if ( snc_timer_handle[th_idx]) {
			xTimerDelete(snc_timer_handle[th_idx], pdMS_TO_TICKS(500));
			snc_timer_handle[th_idx] = NULL;
		} else {
			if ( timeout_millies > 0) {
				ESP_LOGE(TAG, "%s: delete timer failed, timer already deleted", __func__);
			}
		}
		break;
	default:
		ESP_LOGE(TAG, "%s: unexpected todo %s", __func__, timer_todo);
	}
	//		snc_mutex_unlock();
	//
	//	} else {
	//		ESP_LOGE(TAG, "%s: snc_mutex_lock failed", __func__);
	//	}
}

// ***********************************************************
// *************** GAP ***************************************
// ***********************************************************

/* Private function declarations */
inline static void format_addr(char *addr_str, uint8_t addr[]);
static void print_conn_desc(struct ble_gap_conn_desc *desc);
static void start_advertising(void);
static int gap_event_handler(struct ble_gap_event *event, void *arg);

/* Private variables */
static uint8_t own_addr_type;
static uint8_t addr_val[6] = {0};

static data_processing data_processing_cb = NULL;

/* Private functions */
inline static void format_addr(char *addr_str, uint8_t addr[]) {
    sprintf(addr_str, "%02X:%02X:%02X:%02X:%02X:%02X", addr[0], addr[1],
            addr[2], addr[3], addr[4], addr[5]);
}

static void print_conn_desc(struct ble_gap_conn_desc *desc) {
    char addr_str[18] = {0};

    // Connection handle
    ESP_LOGI(TAG, "%s: connection handle: %d", __func__, desc->conn_handle);

    // Local ID address
    format_addr(addr_str, desc->our_id_addr.val);
    ESP_LOGI(TAG, "%s: device id address: type=%d, value=%s",
             __func__, desc->our_id_addr.type, addr_str);

    // Peer ID address
    format_addr(addr_str, desc->peer_id_addr.val);
    ESP_LOGI(TAG, "%s: peer id address: type=%d, value=%s", __func__, desc->peer_id_addr.type,
             addr_str);

    // Connection info
    ESP_LOGI(TAG,
             "%s: conn_itvl=%d, conn_latency=%d, supervision_timeout=%d, "
             "encrypted=%d, authenticated=%d, bonded=%d",
			 __func__,
             desc->conn_itvl, desc->conn_latency, desc->supervision_timeout,
             desc->sec_state.encrypted, desc->sec_state.authenticated,
             desc->sec_state.bonded);
}

static void start_advertising(void) {
    int rc = 0;
    const char *name;
    struct ble_hs_adv_fields adv_fields = {0};
    struct ble_hs_adv_fields rsp_fields = {0};
    struct ble_gap_adv_params adv_params = {0};

    // Set advertising flags
    adv_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    // Set device name
    name = ble_svc_gap_device_name();
    if (name == NULL) {
        name = device_name ? device_name: strdup("BLE_monkey");
    }
    adv_fields.name = (uint8_t *)name;
    adv_fields.name_len = strlen(name);
    adv_fields.name_is_complete = 1;

    // Set device tx power
    adv_fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    adv_fields.tx_pwr_lvl_is_present = 1;

    // Set device appearance
    adv_fields.appearance = BLE_GAP_APPEARANCE_GENERIC_TAG;
    adv_fields.appearance_is_present = 1;

    // Set device LE role
    adv_fields.le_role = BLE_GAP_LE_ROLE_PERIPHERAL;
    adv_fields.le_role_is_present = 1;

    // Set advertisement fields
    rc = ble_gap_adv_set_fields(&adv_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set advertising data, error code: %d", rc);
        return;
    }

    // Set device address
    rsp_fields.device_addr = addr_val;
    rsp_fields.device_addr_type = own_addr_type;
    rsp_fields.device_addr_is_present = 1;

    // Set URI
//    rsp_fields.uri = esp_uri;
//    rsp_fields.uri_len = sizeof(esp_uri);

    // Set advertising interval
    rsp_fields.adv_itvl = BLE_GAP_ADV_ITVL_MS(500);
    rsp_fields.adv_itvl_is_present = 1;

    // Set scan response fields
    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set scan response data, error code: %d", rc);
        return;
    }

    // Set undirected connectable and general discoverable mode
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    // Set advertising interval
    adv_params.itvl_min = BLE_GAP_ADV_ITVL_MS(500);
    adv_params.itvl_max = BLE_GAP_ADV_ITVL_MS(510);

    // Start advertising
    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &adv_params,
                           gap_event_handler, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to start advertising, error code: %d", rc);
        return;
    }
    ESP_LOGI(TAG, "advertising started!");
}


/*
 * NimBLE applies an event-driven model to keep GAP service going
 * gap_event_handler is a callback function registered when calling
 * ble_gap_adv_start API and called when a GAP event arrives
 */
static int gap_event_handler(struct ble_gap_event *event, void *arg) {
    int rc = 0;
    struct ble_gap_conn_desc desc;

    // Handle different GAP event
    switch (event->type) {

    // Connect event
    case BLE_GAP_EVENT_CONNECT:
        // A new connection was established or a connection attempt failed.
        ESP_LOGI(TAG, "connection %s; status=%d",
                 event->connect.status == 0 ? "established" : "failed",
                 event->connect.status);

        // Connection succeeded
        if (event->connect.status == 0) {
            // Check connection handle
            rc = ble_gap_conn_find(event->connect.conn_handle, &desc);
            if (rc != 0) {
                ESP_LOGE(TAG,
                         "failed to find connection by handle, error code: %d",
                         rc);
                return rc;
            }

            // Print connection descriptor
            print_conn_desc(&desc);

            conn_handle = event->connect.conn_handle;

            // Try to update connection parameters.
            // BT spec requires: supervision_timeout > (1+latency)*itvl/4
            // Ensure the timeout satisfies this constraint when latency=3.
            uint16_t min_timeout = (uint16_t)(((1 + 3) * (uint32_t)desc.conn_itvl) / 4 + 1);
            uint16_t supervision_timeout = (desc.supervision_timeout > min_timeout)
                                           ? desc.supervision_timeout : min_timeout;
            struct ble_gap_upd_params params = {.itvl_min = desc.conn_itvl,
                                                .itvl_max = desc.conn_itvl,
                                                .latency = 3,
                                                .supervision_timeout = supervision_timeout};
            rc = ble_gap_update_params(event->connect.conn_handle, &params);
            if (rc != 0) {
                ESP_LOGE(
                    TAG,
                    "failed to update connection parameters, error code: %d",
                    rc);
            }

    		if ( snc_mutex_lock()) {
                // start/restart session timer
                snc_handle_timer(timer4session, 1);
                // stop server timer
                snc_handle_timer(timer4server, 2);

    			snc_mutex_unlock();
    		} else {
    			ESP_LOGE(TAG, "%s: snc_mutex_lock failed!", __func__);
    		}

        }
        /* Connection failed, restart advertising */
        else {
            start_advertising();
        }
        return 0;

    // Disconnect event
    case BLE_GAP_EVENT_DISCONNECT:
        // A connection was terminated, print connection descriptor
        ESP_LOGI(TAG, "disconnected from peer; reason=%d",
                 event->disconnect.reason);

        conn_handle = BLE_HS_CONN_HANDLE_NONE;

        /* Reset heart rate subscription state */
        gatt_svr_reset_subscription();

        // Restart advertising
        start_advertising();

		if ( snc_mutex_lock()) {
            // start server timer
            snc_handle_timer(timer4server, 1);

			snc_mutex_unlock();
		} else {
			ESP_LOGE(TAG, "%s: snc_mutex_lock failed!", __func__);
		}

        return rc;

    // Connection parameters update event
    case BLE_GAP_EVENT_CONN_UPDATE:
        // The central has updated the connection parameters.
        ESP_LOGI(TAG, "connection updated; status=%d",
                 event->conn_update.status);

        // Print connection descriptor
        rc = ble_gap_conn_find(event->conn_update.conn_handle, &desc);
        if (rc != 0) {
            ESP_LOGE(TAG, "failed to find connection by handle, error code: %d",
                     rc);
            return rc;
        }
        print_conn_desc(&desc);
        return rc;

    // Advertising complete event
    case BLE_GAP_EVENT_ADV_COMPLETE:
        // Advertising completed, restart advertising
        ESP_LOGI(TAG, "advertise complete; reason=%d",
                 event->adv_complete.reason);
        start_advertising();
        return rc;

    // Notification sent event
    case BLE_GAP_EVENT_NOTIFY_TX:
        if ((event->notify_tx.status != 0) &&
            (event->notify_tx.status != BLE_HS_EDONE)) {
            // Print notification info on error
            ESP_LOGI(TAG,
                     "notify event; conn_handle=%d attr_handle=%d "
                     "status=%d is_indication=%d",
                     event->notify_tx.conn_handle, event->notify_tx.attr_handle,
                     event->notify_tx.status, event->notify_tx.indication);
        }
        return rc;

    // Subscribe event */
    case BLE_GAP_EVENT_SUBSCRIBE:
        // Print subscription info to log
        ESP_LOGI(TAG,
                 "subscribe event; conn_handle=%d attr_handle=%d "
                 "reason=%d prevn=%d curn=%d previ=%d curi=%d",
                 event->subscribe.conn_handle, event->subscribe.attr_handle,
                 event->subscribe.reason, event->subscribe.prev_notify,
                 event->subscribe.cur_notify, event->subscribe.prev_indicate,
                 event->subscribe.cur_indicate);

        // GATT subscribe event callback
        gatt_svr_subscribe_cb(event);
        return rc;

    // MTU update event
    case BLE_GAP_EVENT_MTU:
        // Print MTU update info to log
        ESP_LOGI(TAG, "mtu update event; conn_handle=%d cid=%d mtu=%d",
                 event->mtu.conn_handle, event->mtu.channel_id,
                 event->mtu.value);
        return rc;
    }

    return rc;
}

// ***********************************************************
// *************** GATT SERVICE ******************************
// ***********************************************************

static char gatt_data_w_buffer[BLE_MESSAGE_LEN] = {0};
static char gatt_data_r_buffer[BLE_MESSAGE_LEN] = {0};

/* Private function declarations */
static int snc_data_w_chr_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
static int snc_data_r_chr_access(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);

/* Data service */
static const ble_uuid16_t data_svc_uuid = BLE_UUID16_INIT(0x181C); // userdata

// "21 CE 62 D2 - 58 E5 - 48 BB - BC 4D - B1 8A 40 BC 29 AA"
static const ble_uuid128_t data_w_chr_uuid =
    BLE_UUID128_INIT(
    		0xAA, 0x29, 0xbc, 0x40, 0x8a, 0xb1,
			0x4d, 0xbc,
			0xbb, 0x48,
			0xe5, 0x58,
			0xd2, 0x62, 0xce, 0x21);

// "21 CE 62 D2 - 58 E5 - 48 BB - BC 4D - B1 8A 40 BC 29 AB"
static const ble_uuid128_t data_r_chr_uuid =
    BLE_UUID128_INIT(
    		0xAB, 0x29, 0xbc, 0x40, 0x8a, 0xb1,
			0x4d, 0xbc,
			0xbb, 0x48,
			0xe5, 0x58,
			0xd2, 0x62, 0xce, 0x21);


static uint16_t data_w_chr_val_handle;
static uint16_t data_r_chr_val_handle;

/* GATT services table */
static const struct ble_gatt_svc_def snc_gatt_svr_svcs[] = {
		/* Data service  */
		{
				.type = BLE_GATT_SVC_TYPE_PRIMARY,
				.uuid = &data_svc_uuid.u,
				.characteristics = (struct ble_gatt_chr_def[]) {
					// Data characteristic write
					{
						.uuid = &data_w_chr_uuid.u,
						.access_cb = snc_data_w_chr_access,
						.flags = BLE_GATT_CHR_F_WRITE ,
						.val_handle = &data_w_chr_val_handle
					},
					// Data characteristic read
					{
						.uuid = &data_r_chr_uuid.u,
						.flags = BLE_GATT_CHR_F_READ,
						.access_cb = snc_data_r_chr_access,
						.val_handle = &data_r_chr_val_handle
					},
					{0}
				},
		},

		{
				0, // No more services.
		},
};

static uint16_t data_chr_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool data_chr_conn_handle_inited = false;
static bool data_ind_status = false;

/**
 *  GATT server subscribe event callback
 *      1. Update data subscription status
 */
static void gatt_svr_subscribe_cb(struct ble_gap_event *event) {

	// Check connection handle
    if (event->subscribe.conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        ESP_LOGI(TAG, "subscribe event; conn_handle=%d attr_handle=%d",
                 event->subscribe.conn_handle, event->subscribe.attr_handle);
    } else {
        ESP_LOGI(TAG, "subscribe by nimble stack; attr_handle=%d",
                 event->subscribe.attr_handle);
    }

    // Check attribute handle
    if (event->subscribe.attr_handle == data_r_chr_val_handle) {
        if (event->subscribe.conn_handle == BLE_HS_CONN_HANDLE_NONE) {
            return;
        }

        // Update data subscription status
        data_chr_conn_handle = event->subscribe.conn_handle;
        data_chr_conn_handle_inited = event->subscribe.cur_indicate;
        data_ind_status = event->subscribe.cur_indicate;
    }
}

/**
 * on disconnect:
 *
 * reset subscriptions
 */
static void gatt_svr_reset_subscription(void) {
    data_chr_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    data_chr_conn_handle_inited = false;
    data_ind_status = false;
}

// callback for write access by the client
static int snc_data_w_chr_access(
		uint16_t conn_handle,
		uint16_t attr_handle,
		struct ble_gatt_access_ctxt *ctxt,
		void *arg
) {
    // Handle access events
    switch (ctxt->op) {

    // Write characteristic event
    case BLE_GATT_ACCESS_OP_WRITE_CHR:
    	// reset watchdog timer
		if ( snc_mutex_lock()) {
			// reset session timer
			snc_handle_timer(timer4session, 1);
			snc_mutex_unlock();

		} else {
			ESP_LOGE(TAG, "%s: snc_mutex_lock failed!", __func__);
		}

        // Verify connection handle
        if (conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            ESP_LOGI(TAG, "characteristic write; conn_handle=%d attr_handle=%d",
                     conn_handle, attr_handle);
        } else {
            ESP_LOGI(TAG,
                     "characteristic write by nimble stack; attr_handle=%d",
                     attr_handle);
        }

    	ESP_LOGI(TAG, "%s: len=%d", __func__, ctxt->om->om_len);

    	for (int i=0; i < ctxt->om->om_len; i++) {
            uint8_t val = ctxt->om->om_data[i];
            ESP_LOGI(TAG, "%s: %d:0x%02x(%c)", __func__, i, val, (isprint(val) ? (char)val:'-'));

    	}
    	memset(gatt_data_w_buffer, 0, sizeof(gatt_data_w_buffer));
    	size_t sz = ctxt->om->om_len;
    	if ( sz >= sizeof(gatt_data_w_buffer))
    		sz=sizeof(gatt_data_w_buffer)-1;
    	memcpy(gatt_data_w_buffer, ctxt->om->om_data, sz);

    	if ( data_processing_cb) {
    		return data_processing_cb(gatt_data_w_buffer);
    	}

    	return 0;

    // Unknown event
    default:
        goto error;
    }

error:
    ESP_LOGE(TAG,
             "unexpected access operation to led characteristic, opcode: %d",
             ctxt->op);
    return BLE_ATT_ERR_UNLIKELY;
}

// Callback for read access by the client
static int snc_data_r_chr_access(
		uint16_t conn_handle,
		uint16_t attr_handle,
		struct ble_gatt_access_ctxt *ctxt,
		void *arg
) {
	// Handle access events
	switch (ctxt->op) {

	// Read characteristic event
	case BLE_GATT_ACCESS_OP_READ_CHR:

		if ( snc_mutex_lock()) {
			// reset session timer
			snc_handle_timer(timer4session, 1);
			snc_mutex_unlock();

		} else {
			ESP_LOGE(TAG, "%s: snc_mutex_lock failed!", __func__);
		}
		ESP_LOGI(TAG, "%s: read message '%s'", __func__, gatt_data_r_buffer);

		// Write the current string to the response buffer
		os_mbuf_append(ctxt->om, gatt_data_r_buffer, strlen(gatt_data_r_buffer));


		return 0;

	// Unknown event
	default:
		goto error;
	}

error:
	ESP_LOGE(TAG,
			"unexpected access operation to led characteristic, opcode: %d",
			ctxt->op);
	return BLE_ATT_ERR_UNLIKELY;
}


/*
 *  Handle GATT attribute register events
 *      - Service register event
 *      - Characteristic register event
 *      - Descriptor register event
 */
void snc_gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg) {

	char buf[BLE_UUID_STR_LEN];

    // Handle GATT attributes register events
    switch (ctxt->op) {

    // Service register event
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGD(TAG, "registered service %s with handle=%d",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                 ctxt->svc.handle);
        break;

    // Characteristic register event
    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGD(TAG,
                 "registering characteristic %s with "
                 "def_handle=%d val_handle=%d",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf),
                 ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;

    // Descriptor register event
    case BLE_GATT_REGISTER_OP_DSC:
        ESP_LOGD(TAG, "registering descriptor %s with handle=%d",
                 ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                 ctxt->dsc.handle);
        break;

    // Unknown event
    default:
        assert(0);
        break;
    }
}

static void snc_adv_init(void) {
    int rc = 0;
    char addr_str[18] = {0};

    // Make sure we have proper BT identity address set (random preferred)
    rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "device does not have any available bt address!");
        return;
    }

    // Figure out BT address to use while advertising (no privacy for now)
    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to infer address type, error code: %d", rc);
        return;
    }

    // Printing ADDR
    rc = ble_hs_id_copy_addr(own_addr_type, addr_val, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to copy device address, error code: %d", rc);
        return;
    }
    format_addr(addr_str, addr_val);
    ESP_LOGI(TAG, "device address: %s", addr_str);

    // Start advertising.
    start_advertising();
}


static int snc_gap_init() {
    int rc = 0;

    // Call NimBLE GAP initialization API
    ble_svc_gap_init();

    // Set GAP device name
    rc = ble_svc_gap_device_name_set(device_name);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set device name to %s, error code: %d",
                 device_name, rc);
        return rc;
    }

    // Set GAP device appearance
    rc = ble_svc_gap_device_appearance_set(BLE_GAP_APPEARANCE_GENERIC_TAG);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set device appearance, error code: %d", rc);
        return rc;
    }


    return rc;
}


/*
 *  GATT server initialization
 *      1. Initialize GATT service
 *      2. Update NimBLE host GATT services counter
 *      3. Add GATT services to server
 */
int snc_gatt_svc_init(void) {
    int rc = 0;

    // 1. GATT service initialization
    ble_svc_gatt_init();

    // 2. Update GATT services counter
    rc = ble_gatts_count_cfg(snc_gatt_svr_svcs);
    if (rc != 0) {
        return rc;
    }

    // 3. Add GATT services
    rc = ble_gatts_add_svcs(snc_gatt_svr_svcs);
    if (rc != 0) {
        return rc;
    }

    return 0;
}


/*
 *  Stack event callback functions
 *      - on_stack_reset is called when host resets BLE stack due to errors
 *      - on_stack_sync is called when host has synced with controller
 */
static void on_stack_reset(int reason) {
    // On reset, print reset reason to console
    ESP_LOGI(TAG, "nimble stack reset, reset reason: %d", reason);
}

static void on_stack_sync(void) {
    // On stack sync, do advertising initialization
    snc_adv_init();
}


static void snc_nimble_host_config_init(void) {
    // Set host callbacks
    ble_hs_cfg.reset_cb = on_stack_reset;
    ble_hs_cfg.sync_cb = on_stack_sync;
    ble_hs_cfg.gatts_register_cb = snc_gatt_svr_register_cb;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    // Store host configuration
    ble_store_config_init();
}


static void snc_nimble_host_task(void *param) {
    ESP_LOGI(TAG, "nimble host task has been started!");

    //This function won't return until nimble_port_stop() is executed
    nimble_port_run();

    // Clean up at exit
    nimble_port_freertos_deinit();


}

/**
 * timer for session inactivity
 * when timer runs out the connection will be closed
 */
static void snc_session_timer_cb( TimerHandle_t xTimer ){

	int rc = ble_gap_terminate(conn_handle, BLE_ERR_REM_USER_CONN_TERM);
	ESP_LOGI(TAG, "%s: ble_gap_terminate rc:%d", __func__, rc);
}

static void snc_server_timer_cb( TimerHandle_t xTimer ){
	snc_cleanup();
}

// ***********************************************************
// *************** PUBLIC ************************************
// ***********************************************************


esp_err_t snc_init(snc_config_t *config) {
    BaseType_t rc = 0;
    esp_err_t ret;
    esp_err_t fret = ESP_FAIL;


    if ( snc_mutex_lock()) {

    	if ( snc_is_up) {
    		ESP_LOGW(TAG, "%s: snc is already up", __func__);
    	} else {
    		do {
    			// init timer
    			snc_session_timeout_millies = config->session_timeout_millies;
    			snc_server_timeout_millies = config->server_timeout_millies;
    			snc_handle_timer(timer4session, 0);
    			snc_handle_timer(timer4server, 0);
    			snc_handle_timer(timer4server, 1); // start it

    			device_name = strdup(config->device_name ? config->device_name : "BLE_monkey");

    			// NimBLE stack initialization
    			ret = nimble_port_init();
    			if (ret != ESP_OK) {
    				ESP_LOGE(TAG, "failed to initialize nimble stack, error code: %d ",	ret);
    				break;
    			}

    			// GAP service initialization
    			rc = snc_gap_init();
    			if (rc != 0) {
    				ESP_LOGE(TAG, "failed to initialize GAP service, error code: %d", rc);
    				nimble_port_deinit();
    				break;
    			}

    			// GATT server initialization
    			rc = snc_gatt_svc_init();
    			if (rc != 0) {
    				ESP_LOGE(TAG, "failed to initialize GATT server, error code: %d", rc);
    				nimble_port_deinit();
    				break;
    			}

    			// NimBLE host configuration initialization
    			snc_nimble_host_config_init();

    			// Start NimBLE host task thread and return
    			nimble_port_freertos_init(snc_nimble_host_task);

    			data_processing_cb = config->callback;

    			snc_is_up = true;
    			fret = ESP_OK;
    		} while(0);
    	}
		snc_mutex_unlock();

    } else {
		ESP_LOGE(TAG, "%s: snc_mutex_lock failed", __func__);
    }
	return fret;
}

/**
 * cleanup the nimble stack
 */
void snc_cleanup() {
	ESP_LOGI(TAG, "%s: start", __func__);

	if (snc_mutex_lock()) {

		if ( snc_is_up) {
			// delete timer
			snc_handle_timer(timer4session, 3);
			snc_handle_timer(timer4server, 3);

			// deinit nimble
			int rc = nimble_port_stop();
			if (rc != 0) {
				ESP_LOGE(TAG, "%s: nimble_port_stop failed, rc=%d", __func__, rc);
			}

			ESP_ERROR_CHECK_WITHOUT_ABORT(nimble_port_deinit());


			if ( device_name) {
				free(device_name);
				device_name = NULL;
			}
			snc_is_up = false;
		} else {
    		ESP_LOGW(TAG, "%s: snc isn't up anymore", __func__);
		}
		snc_mutex_unlock();
		// keep the semaphore after this, it's to dangerous to delete it because of race conditions

	} else {
		ESP_LOGE(TAG, "%s: snc_mutex_lock failed", __func__);
	}

	ESP_LOGI(TAG, "%s: finished", __func__);
}

/**
 * @brief Sendet eine Zeichenkette an die definierte Characteristic
 * @param str Die zu sendende Zeichenkette
 */
void snc_send_string_to_client(const char *str) {

	strlcpy(gatt_data_r_buffer, str?str:"", sizeof(gatt_data_r_buffer));

}

bool is_snc_up() {
	bool rc=false;
	if (snc_mutex_lock()) {
		rc = snc_is_up;
		snc_mutex_unlock();
	} else {
		ESP_LOGE(TAG, "%s: snc_mutex_lock failed", __func__);
	}

	return rc;

}
