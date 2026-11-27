#pragma once
// Minimal original host-only API boundary. No upstream implementation is copied.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

using EventBits_t = unsigned;
using EventGroupHandle_t = EventBits_t*;
using SemaphoreHandle_t = int;
constexpr int portMAX_DELAY = -1, pdFALSE = 0, pdTRUE = 1;
inline unsigned pdMS_TO_TICKS(unsigned value) { return value; }
extern EventBits_t fake_bits;
inline EventGroupHandle_t xEventGroupCreate() { fake_bits = 0; return &fake_bits; }
inline EventBits_t xEventGroupGetBits(EventGroupHandle_t p) { return *p; }
inline EventBits_t xEventGroupSetBits(EventGroupHandle_t p, EventBits_t bits) { return *p |= bits; }
inline EventBits_t xEventGroupClearBits(EventGroupHandle_t p, EventBits_t bits) { return *p &= ~bits; }
inline EventBits_t xEventGroupWaitBits(EventGroupHandle_t p, EventBits_t bits, int clear, int, unsigned) {
    auto value = *p;
    if (clear) *p &= ~bits;
    return value;
}
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return 1; }
inline void xSemaphoreTake(SemaphoreHandle_t, int) {}
inline void xSemaphoreGive(SemaphoreHandle_t) {}
inline void vTaskDelay(unsigned) {}
#define ESP_ERROR_CHECK(value) assert((value) == 0)

constexpr uint16_t BLE_HS_CONN_HANDLE_NONE = 0xffff;
constexpr int BLE_ERR_REM_USER_CONN_TERM = 0x13;
constexpr int BLE_HS_EDONE = 1, BLE_HS_EALREADY = 2, BLE_HS_ENOMEM = 3, BLE_HS_EBUSY = 4;
constexpr int BLE_GAP_EVENT_DISC = 1, BLE_GAP_EVENT_CONNECT = 2,
              BLE_GAP_EVENT_DISCONNECT = 3, BLE_GAP_EVENT_NOTIFY_RX = 4;
constexpr uint8_t BLE_GATT_CHR_PROP_WRITE_NO_RSP = 4, BLE_GATT_CHR_PROP_NOTIFY = 16;
struct ble_uuid_t { uint16_t value; };
struct ble_uuid16_t { ble_uuid_t u; };
#define BLE_UUID16_INIT(value) {{value}}
inline uint16_t ble_uuid_u16(const ble_uuid_t* uuid) { return uuid->value; }
struct ble_gatt_error { int status; };
struct os_mbuf;
struct ble_gatt_attr {uint16_t handle;os_mbuf* om;};
struct ble_gatt_dsc { ble_uuid16_t uuid; uint16_t handle; };
struct ble_gatt_chr { ble_uuid16_t uuid; uint8_t properties; uint16_t val_handle, def_handle; };
struct ble_gatt_svc { uint16_t start_handle, end_handle; };
struct ble_addr_t { uint8_t val[6]; };
struct os_mbuf { std::vector<uint8_t> bytes; };
#define OS_MBUF_PKTLEN(buffer) ((buffer)->bytes.size())
inline int os_mbuf_copydata(os_mbuf* buffer, unsigned offset, unsigned size, void* dest) {
    assert(offset + size <= buffer->bytes.size());
    std::memcpy(dest, buffer->bytes.data() + offset, size); return 0;
}
struct ble_gap_event {
    int type;
    struct { ble_addr_t addr; } disc;
    struct { int status; uint16_t conn_handle; } connect;
    struct { uint16_t attr_handle; os_mbuf* om; } notify_rx;
};
struct ble_gap_disc_params { unsigned itvl, window, passive, filter_duplicates; };
using GapCallback = int (*)(ble_gap_event*, void*);
using ServiceCallback = int (*)(uint16_t, const ble_gatt_error*, const ble_gatt_svc*, void*);
using CharacteristicCallback = int (*)(uint16_t, const ble_gatt_error*, const ble_gatt_chr*, void*);
using DescriptorCallback = int (*)(uint16_t, const ble_gatt_error*, uint16_t, const ble_gatt_dsc*, void*);
using WriteCallback = int (*)(uint16_t, const ble_gatt_error*, ble_gatt_attr*, void*);
inline int ble_gattc_read(uint16_t handle,uint16_t attr,WriteCallback callback,void* arg) {
    const ble_gatt_error error{258};callback(handle,&error,nullptr,arg);(void)attr;return 0;
}
using MtuCallback = int (*)(uint16_t,const ble_gatt_error*,uint16_t,void*);
inline int ble_gattc_exchange_mtu(uint16_t handle,MtuCallback callback,void* arg) {
    const ble_gatt_error ok{0};callback(handle,&ok,248,arg);return 0;
}
struct FakeHostConfig { void (*sync_cb)(); };
extern FakeHostConfig ble_hs_cfg;

namespace fake {
extern GapCallback gap;
extern void* gap_arg;
extern bool permit_connection, subscribed;
extern unsigned scan_calls, write_attempts, fail_write, terminations;
extern std::vector<std::vector<uint8_t>> writes;
extern std::function<void()> after_write;
}
inline int nimble_port_init() { return 0; }
inline void nimble_port_run() {}
inline void nimble_port_freertos_deinit() {}
inline void nimble_port_freertos_init(void (*)(void*)) { assert(ble_hs_cfg.sync_cb); ble_hs_cfg.sync_cb(); }
inline int ble_hs_util_ensure_addr(int) { return 0; }
inline int ble_hs_id_infer_auto(int, uint8_t* value) { *value = 0; return 0; }
inline int ble_svc_gap_device_name_set(const char*) { return 0; }
inline int ble_gap_disc_cancel() { return 0; }
inline int ble_gap_terminate(uint16_t, int) {
    ++fake::terminations;
    ble_gap_event event{}; event.type = BLE_GAP_EVENT_DISCONNECT;
    assert(fake::gap); fake::gap(&event, fake::gap_arg); return 0;
}
inline int ble_gap_disc(uint8_t, unsigned, const ble_gap_disc_params*, GapCallback callback, void* arg) {
    ++fake::scan_calls;
    if (fake::permit_connection) {
        ble_gap_event event{}; event.type = BLE_GAP_EVENT_DISC;
        const uint8_t target[] = {1,0,0,0,0,2};
        std::memcpy(event.disc.addr.val, target, 6); callback(&event, arg);
    }
    return 0;
}
inline int ble_gap_connect(uint8_t, const ble_addr_t*, unsigned, const void*, GapCallback callback, void* arg) {
    fake::gap = callback; fake::gap_arg = arg;
    ble_gap_event event{}; event.type = BLE_GAP_EVENT_CONNECT; event.connect.conn_handle = 7;
    callback(&event, arg); return 0;
}
inline int ble_gattc_disc_svc_by_uuid(uint16_t handle, const ble_uuid_t* uuid, ServiceCallback callback, void* arg) {
    assert(uuid->value == 0xae30);
    const ble_gatt_error ok{0}, done{BLE_HS_EDONE}; const ble_gatt_svc service{10,30};
    callback(handle, &ok, &service, arg); callback(handle, &done, nullptr, arg); return 0;
}
inline int ble_gattc_disc_all_chrs(uint16_t handle, uint16_t first, uint16_t last, CharacteristicCallback callback, void* arg) {
    assert(first == 10 && last == 30);
    const ble_gatt_error ok{0}, done{BLE_HS_EDONE};
    const ble_gatt_chr tx{{{0xae01}},BLE_GATT_CHR_PROP_WRITE_NO_RSP,12,11};
    const ble_gatt_chr rx{{{0xae02}},BLE_GATT_CHR_PROP_NOTIFY,15,14};
    callback(handle, &ok, &tx, arg); callback(handle, &ok, &rx, arg);
    callback(handle, &done, nullptr, arg); return 0;
}
inline int ble_gattc_disc_all_dscs(uint16_t handle, uint16_t first, uint16_t last, DescriptorCallback callback, void* arg) {
    assert(first == 15 && last == 30);
    const ble_gatt_error ok{0}, done{BLE_HS_EDONE}; const ble_gatt_dsc descriptor{{{0x2902}},16};
    callback(handle, &ok, first, &descriptor, arg); callback(handle, &done, first, nullptr, arg); return 0;
}
inline int ble_gattc_write_flat(uint16_t handle, uint16_t attr, const void* value, uint16_t size, WriteCallback callback, void* arg) {
    assert(attr == 16 && size == 2);
    auto bytes = static_cast<const uint8_t*>(value); assert(bytes[0] == 1 && bytes[1] == 0);
    fake::subscribed = true; const ble_gatt_error ok{0}; callback(handle, &ok, nullptr, arg); return 0;
}
inline int ble_gattc_write_no_rsp_flat(uint16_t handle, uint16_t attr, const void* data, uint16_t size) {
    assert(handle == 7 && attr == 12 && size <= 20);
    ++fake::write_attempts;
    if (fake::fail_write == fake::write_attempts) return 99;
    auto bytes = static_cast<const uint8_t*>(data); fake::writes.emplace_back(bytes, bytes + size);
    if (fake::after_write) fake::after_write();
    return 0;
}
