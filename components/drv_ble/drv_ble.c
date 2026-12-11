#include <string.h>

#include "freertos/FreeRTOS.h"
#include "nvs_flash.h"
#include "esp_log.h"

#include "nimble/nimble_port.h" 
// initialization
// nimble_port_init() и nimble_port_deinit()

#include "nimble/nimble_port_freertos.h"
// task for BLE
// nimble_port_freertos_init() и nimble_port_freertos_deinit()

#include "host/ble_hs.h"
// BLE Host


#include "host/ble_gap.h"
// Управление соединениями и обнаружением (GAP): реклама (advertising), сканирование, установка и разрыв соединения, обновление параметров связи и обработка GAP-событий.

#include "host/ble_gatt.h"
// Работа с сервисами и характеристиками (GATT): регистрация таблиц сервисов, чтение/запись характеристик, отправка уведомлений (ble_gatts_notify) и индикаций.


#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "drv_ble.h"

#define TAG "BLE"
#define DEVICE_NAME "chimera"

#define SVC_UUID16 0xFFF0
#define CHR_UUID16 0xFFF1
#define CARD_LEN 16
static uint8_t s_wire[CARD_LEN];

static uint8_t    s_own_addr_type;
static uint16_t   s_chr_val_handle;



void ble_set_card(const ble_card_t *card) {
    if (card == NULL) {
        return;
    }

    s_wire[0] = BLE_CARD_VERSION;
    s_wire[1] = card->stage;
    s_wire[2] = card->flags;
    s_wire[3] = 0;                                    /* reserved */
    put_le16(&s_wire[4],  (uint16_t)card->water);
    put_le16(&s_wire[6],  (uint16_t)card->energy);
    put_le16(&s_wire[8],  (uint16_t)card->health);
    put_le16(&s_wire[10], card->generation);
    put_le32(&s_wire[12], card->name_seed);

    ble_notify_state();                               /* push подписчикам */
}


/* ---------- GATT ---------- */

static int chr_access(uint16_t conn_handle, uint16_t attr_handle,
                      struct ble_gatt_access_ctxt *ctxt, void *arg) {
    int rc;

    switch (ctxt->op) {
    case BLE_GATT_ACCESS_OP_READ_CHR:
        rc = os_mbuf_append(ctxt->om, s_wire, sizeof(s_wire));
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;

    default:
        return BLE_ATT_ERR_UNLIKELY;
    }
}


// how my service looks for other devices
static const struct ble_gatt_svc_def s_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(SVC_UUID16),
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = BLE_UUID16_DECLARE(CHR_UUID16),
                .access_cb = chr_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_chr_val_handle,
            },
            { 0 },   /* конец характеристик */
        },
    },
    { 0 },           /* конец сервисов */
};






/* ---------- advertising ---------- */
// показ устройства в эфтре
static int gap_event(struct ble_gap_event *event, void *arg);

static void advertise(void) {
    ble_att_set_preferred_mtu(247);
    struct ble_hs_adv_fields fields;
    struct ble_gap_adv_params params;
    static const ble_uuid16_t adv_uuids16[] = { BLE_UUID16_INIT(SVC_UUID16) };
    int rc;

    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    fields.name = (const uint8_t *)DEVICE_NAME;
    fields.name_len = strlen(DEVICE_NAME);
    fields.name_is_complete = 1;

    fields.uuids16 = adv_uuids16;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_set_fields rc=%d", rc);
        return;
    }

    memset(&params, 0, sizeof(params));
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    params.itvl_min = BLE_GAP_ADV_ITVL_MS(200);
    params.itvl_max = BLE_GAP_ADV_ITVL_MS(200);

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &params, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_start rc=%d", rc);
        return;
    }
    ESP_LOGI(TAG, "advertising as \"%s\"", DEVICE_NAME);
}

/* ---------- GAP ---------- */
// коллбек
static int gap_event(struct ble_gap_event *event, void *arg) {
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            ESP_LOGI(TAG, "connected, conn_handle=%d", event->connect.conn_handle);
        } else {
            ESP_LOGW(TAG, "connect failed, status=%d", event->connect.status);
            advertise();
        }
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "disconnected, reason=%d", event->disconnect.reason);
        advertise();          /* без этого устройство пропадёт из списка */
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        ESP_LOGI(TAG, "advertising completed, restarting");
        advertise();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        ESP_LOGI(TAG, "subscribe: conn=%d attr=%d prev=%d cur=%d",
                 event->subscribe.conn_handle, event->subscribe.attr_handle,
                 event->subscribe.prev_notify, event->subscribe.cur_notify);
        return 0;

    default:
        return 0;
    }
}





/* ---------- старт ---------- */

static void on_sync(void) {
    ble_att_set_preferred_mtu(247);
    int rc = ble_hs_util_ensure_addr(0);   /* публичный адрес */
    if (rc != 0) {
        ESP_LOGE(TAG, "ensure_addr rc=%d", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "infer_auto rc=%d", rc);
        return;
    }

    advertise();
}

static void on_reset(int reason) {
    ESP_LOGE(TAG, "host reset, reason=%d", reason);
}

static void host_task(void *param) {
    ESP_LOGI(TAG, "host task started");
    nimble_port_run();               /* не возвращается, пока не stop */
    nimble_port_freertos_deinit();
}


void ble_notify_state(void) {
    if (s_chr_val_handle == 0) {
        return;                     /* GATT ещё не зарегистрирован */
    }
    ble_gatts_chr_updated(s_chr_val_handle);
}

void ble_start(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(nimble_port_init());   /* сам поднимает BT-контроллер */

    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    ESP_ERROR_CHECK(ble_gatts_count_cfg(s_svcs));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(s_svcs));

    ble_svc_gap_device_name_set(DEVICE_NAME);

    nimble_port_freertos_init(host_task);
}