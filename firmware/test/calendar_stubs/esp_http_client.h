#pragma once
#include <string>
using esp_err_t = int;
constexpr int ESP_OK = 0;
constexpr int ESP_FAIL = -1;
enum { HTTP_EVENT_ON_DATA = 1, HTTP_METHOD_POST = 2 };
struct esp_http_client_event_t {
    int event_id;
    void* user_data;
    void* data;
    int data_len;
};
struct esp_http_client_config_t {
    const char* url = nullptr;
    int timeout_ms = 0;
    esp_err_t (*crt_bundle_attach)(void*) = nullptr;
    esp_err_t (*event_handler)(esp_http_client_event_t*) = nullptr;
    void* user_data = nullptr;
    bool disable_auto_redirect = false;
};
struct FakeHttpClient { esp_http_client_config_t config; int status = 0; std::string post, authorization; };
using esp_http_client_handle_t = FakeHttpClient*;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*);
esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char*, const char*);
esp_err_t esp_http_client_set_method(esp_http_client_handle_t, int);
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t, const char*, int);
esp_err_t esp_http_client_perform(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t);
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t);
