#include "ble_bridge.h"
#include <string.h>
#include <esp_log.h>
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define TAG "ble"

// Nordic UART Service UUIDs (128-bit, little-endian byte order for NimBLE).
// 6e400001-b5a3-f393-e0a9-e50e24dcca9e  service
// 6e400002-...                          RX (client -> device, write)
// 6e400003-...                          TX (device -> client, notify)
#define NUS_UUID128(last2) \
    BLE_UUID128_INIT(0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0, \
                     0x93,0xf3,0xa3,0xb5,last2,0x40,0x40,0x6e)
static const ble_uuid128_t NUS_SVC = NUS_UUID128(0x01);
static const ble_uuid128_t NUS_RX  = NUS_UUID128(0x02);
static const ble_uuid128_t NUS_TX  = NUS_UUID128(0x03);

static const size_t RX_CAP = 2048;
static uint8_t  rxBuf[RX_CAP];
static volatile size_t rxHead = 0, rxTail = 0;

static volatile bool     s_connected = false;
static uint16_t          s_conn = BLE_HS_CONN_HANDLE_NONE;
static uint16_t          s_txHandle = 0;     // value attr handle of TX char
static volatile uint16_t s_mtu = 23;
static char              s_name[24] = "Claude";

static void rxPush(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        size_t next = (rxHead + 1) % RX_CAP;
        if (next == rxTail) return;          // full, drop
        rxBuf[rxHead] = p[i];
        rxHead = next;
    }
}

// ──────────────── GATT access ────────────────
static int rxAccess(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt* ctxt, void* arg) {
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        struct os_mbuf* om = ctxt->om;
        while (om) {
            rxPush(om->om_data, om->om_len);
            om = SLIST_NEXT(om, om_next);
        }
    }
    return 0;
}

static const struct ble_gatt_svc_def GATT_SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &NUS_SVC.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &NUS_RX.u,
                .access_cb = rxAccess,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &NUS_TX.u,
                .access_cb = rxAccess,
                .flags = BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_txHandle,
            },
            { 0 }
        },
    },
    { 0 }
};

// ──────────────── advertising + GAP events ────────────────
static void startAdvertising();

static int gapEvent(struct ble_gap_event* ev, void* arg) {
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status == 0) {
            s_connected = true;
            s_conn = ev->connect.conn_handle;
            s_mtu = 23;
            ESP_LOGI(TAG, "connected");
        } else {
            startAdvertising();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        s_connected = false;
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_mtu = 23;
        ESP_LOGI(TAG, "disconnected");
        startAdvertising();
        break;
    case BLE_GAP_EVENT_MTU:
        s_mtu = ev->mtu.value;
        ESP_LOGI(TAG, "mtu=%u", s_mtu);
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        startAdvertising();
        break;
    default:
        break;
    }
    return 0;
}

static void startAdvertising() {
    struct ble_gap_adv_params advp;
    memset(&advp, 0, sizeof(advp));
    advp.conn_mode = BLE_GAP_CONN_MODE_UND;
    advp.disc_mode = BLE_GAP_DISC_MODE_GEN;

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t*)s_name;
    fields.name_len = strlen(s_name);
    fields.name_is_complete = 1;
    ble_gap_adv_set_fields(&fields);

    // Put the 128-bit NUS UUID in the scan response so the desktop's picker
    // can filter to us.
    struct ble_hs_adv_fields rsp;
    memset(&rsp, 0, sizeof(rsp));
    rsp.uuids128 = (ble_uuid128_t*)&NUS_SVC;
    rsp.num_uuids128 = 1;
    rsp.uuids128_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&rsp);

    ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER,
                      &advp, gapEvent, NULL);
    ESP_LOGI(TAG, "advertising as '%s'", s_name);
}

static void onSync() {
    ble_hs_util_ensure_addr(0);
    // Append last 2 bytes of MAC to the name so multiple devices are
    // distinguishable in the picker (REFERENCE.md suggestion).
    uint8_t addr[6] = {0};
    int rc = ble_hs_id_copy_addr(BLE_OWN_ADDR_PUBLIC, addr, NULL);
    if (rc == 0) {
        size_t l = strlen(s_name);
        snprintf(s_name + l, sizeof(s_name) - l, "-%02X%02X", addr[1], addr[0]);
    }
    startAdvertising();
}

static void hostTask(void* param) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

// ──────────────── public API ────────────────
void bleInit(const char* deviceName) {
    strncpy(s_name, deviceName, sizeof(s_name) - 6);   // leave room for "-XXXX"
    s_name[sizeof(s_name) - 6] = 0;

    nimble_port_init();
    ble_hs_cfg.sync_cb = onSync;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(GATT_SVCS);
    ble_gatts_add_svcs(GATT_SVCS);
    ble_svc_gap_device_name_set(s_name);

    nimble_port_freertos_init(hostTask);
}

bool bleConnected() { return s_connected; }
bool bleSecure()    { return s_connected; }   // Just Works link; report connected
uint32_t blePasskey() { return 0; }
void bleClearBonds() { ble_store_clear(); }

size_t bleAvailable() { return (rxHead + RX_CAP - rxTail) % RX_CAP; }

int bleRead() {
    if (rxHead == rxTail) return -1;
    int b = rxBuf[rxTail];
    rxTail = (rxTail + 1) % RX_CAP;
    return b;
}

size_t bleWrite(const uint8_t* data, size_t len) {
    if (!s_connected) return 0;
    size_t chunk = s_mtu > 3 ? s_mtu - 3 : 20;
    if (chunk > 180) chunk = 180;
    size_t sent = 0;
    while (sent < len) {
        size_t n = len - sent;
        if (n > chunk) n = chunk;
        struct os_mbuf* om = ble_hs_mbuf_from_flat(data + sent, n);
        if (!om) break;
        if (ble_gatts_notify_custom(s_conn, s_txHandle, om) != 0) break;
        sent += n;
        vTaskDelay(pdMS_TO_TICKS(4));
    }
    return sent;
}

void bleWriteLine(const char* s) {
    bleWrite((const uint8_t*)s, strlen(s));
    bleWrite((const uint8_t*)"\n", 1);
}
