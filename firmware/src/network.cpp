#include "network.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/inet.h"
#include "mdns.h"
#include <algorithm>
#include <atomic>
#include <cstring>
namespace device_network {
namespace {
SemaphoreHandle_t mutex;
State state;
agenda::NetworkConfig desired;
std::string ap_password;
std::function<void(const std::string &)> report;
esp_netif_t *station = nullptr;
bool pending = false;
std::atomic<bool> applying{false};
uint64_t disconnected_at = 0;
uint64_t seconds() {
    return esp_timer_get_time() / 1000000;
}
std::string address(esp_ip4_addr_t ip) {
    char out[20];
    snprintf(out, sizeof(out), IPSTR, IP2STR(&ip));
    return out;
}
void event(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START)
        esp_wifi_connect();
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xSemaphoreTake(mutex, portMAX_DELAY);
        state.connected = false;
        if (!disconnected_at)
            disconnected_at = seconds();
        bool connect = !desired.ssid.empty();
        xSemaphoreGive(mutex);
        if (connect && !applying.load())
            esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto got = static_cast<ip_event_got_ip_t *>(data);
        esp_netif_dns_info_t dns{};
        esp_netif_get_dns_info(station, ESP_NETIF_DNS_MAIN, &dns);
        xSemaphoreTake(mutex, portMAX_DELAY);
        state.connected = true;
        state.ip = address(got->ip_info.ip);
        state.gateway = address(got->ip_info.gw);
        state.netmask = address(got->ip_info.netmask);
        state.dns = address(dns.ip.u_addr.ip4);
        disconnected_at = 0;
        xSemaphoreGive(mutex);
        report("Wi-Fi connesso");
    }
}
void access_point() {
    xSemaphoreTake(mutex, portMAX_DELAY);
    bool active = state.ap;
    std::string name = state.ap_ssid;
    xSemaphoreGive(mutex);
    if (active)
        return;
    applying.store(true);
    esp_wifi_stop();
    wifi_config_t ap{};
    memcpy(ap.ap.ssid, name.data(), name.size());
    ap.ap.ssid_len = name.size();
    memcpy(ap.ap.password, ap_password.data(), std::min<size_t>(63, ap_password.size()));
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 2;
    ap.ap.channel = 1;
    if (esp_wifi_set_mode(WIFI_MODE_APSTA) == ESP_OK &&
        esp_wifi_set_config(WIFI_IF_AP, &ap) == ESP_OK) {
        xSemaphoreTake(mutex, portMAX_DELAY);
        state.ap = true;
        xSemaphoreGive(mutex);
        report("Rete di recupero disponibile: AgendaPrint-Recovery");
    }
    esp_wifi_start();
    applying.store(false);
}
void apply(const agenda::NetworkConfig &cfg) {
    applying.store(true);
    esp_wifi_stop();
    esp_netif_dhcpc_stop(station);
    if (cfg.dhcp)
        esp_netif_dhcpc_start(station);
    else {
        esp_netif_ip_info_t ip{};
        esp_netif_str_to_ip4(cfg.ip.c_str(), &ip.ip);
        esp_netif_str_to_ip4(cfg.gateway.c_str(), &ip.gw);
        esp_netif_str_to_ip4(cfg.netmask.c_str(), &ip.netmask);
        esp_netif_set_ip_info(station, &ip);
        esp_netif_dns_info_t dns{};
        dns.ip.type = ESP_IPADDR_TYPE_V4;
        esp_netif_str_to_ip4(cfg.dns.c_str(), &dns.ip.u_addr.ip4);
        esp_netif_set_dns_info(station, ESP_NETIF_DNS_MAIN, &dns);
    }
    wifi_config_t wifi{};
    memcpy(wifi.sta.ssid, cfg.ssid.data(), std::min<size_t>(32, cfg.ssid.size()));
    memcpy(wifi.sta.password, cfg.password.data(), std::min<size_t>(63, cfg.password.size()));
    wifi.sta.pmf_cfg.capable = true;
    wifi.sta.pmf_cfg.required = false;
    esp_wifi_set_config(WIFI_IF_STA, &wifi);
    xSemaphoreTake(mutex, portMAX_DELAY);
    state.connected = false;
    disconnected_at = seconds();
    xSemaphoreGive(mutex);
    esp_wifi_start();
    applying.store(false);
    if (cfg.ssid.empty())
        access_point();
}
} // namespace
State snapshot() {
    xSemaphoreTake(mutex, portMAX_DELAY);
    auto s = state;
    xSemaphoreGive(mutex);
    return s;
}
void request(const agenda::NetworkConfig &cfg) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    desired = cfg;
    pending = true;
    xSemaphoreGive(mutex);
}
void tick() {
    xSemaphoreTake(mutex, portMAX_DELAY);
    bool change = pending;
    pending = false;
    auto cfg = desired;
    bool fallback = !state.connected && disconnected_at && seconds() - disconnected_at >= 60;
    xSemaphoreGive(mutex);
    if (change) {
        access_point();
        apply(cfg);
    }
    if (fallback)
        access_point();
}
void start(const agenda::NetworkConfig &cfg, const std::string &password,
           const std::function<void(const std::string &)> &callback) {
    mutex = xSemaphoreCreateMutex();
    desired = cfg;
    ap_password = password;
    report = callback;
    state.ap_ssid = "AgendaPrint-Recovery";
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    station = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    esp_netif_set_hostname(station, "agendaprint");
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event, nullptr));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    apply(cfg);
    ESP_ERROR_CHECK(mdns_init());
    mdns_hostname_set("agendaprint");
    mdns_instance_name_set("AgendaPrint C6");
    mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, const_cast<char *>("pool.ntp.org"));
    esp_sntp_init();
}
} // namespace device_network
