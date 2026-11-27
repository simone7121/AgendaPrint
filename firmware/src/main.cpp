#include "cJSON.h"
#include "calendar.h"
#include "core.h"
#include "event_snapshot.h"
#include "delivery_finalizer.h"
#include "device_settings.h"
#include "driver/usb_serial_jtag.h"
#include "esp_http_server.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "network.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "observer.h"
#include "printer.h"
#include "receipt.h"
#include "spool.h"
#include "web_page.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <deque>
#include <string>

namespace {
using namespace agenda;
nvs_handle_t storage;
SemaphoreHandle_t state_mutex, serial_mutex;
QueueHandle_t controls;
CalendarCredentials credentials;
Settings settings;
NetworkConfig network_config;
SpoolStore spool;
DeliveryFinalizer finalizer;
EventObserver observer;
std::string web_password, message = "Avvio AgendaPrint", last_error, last_sync;
std::string spool_error;
struct Cache {
    int day = 0;
    bool valid = false;
    std::vector<Event> events;
};
Cache today_cache, view_cache;
struct LogEntry {
    std::string time, message;
};
std::deque<LogEntry> logs;
std::atomic<bool> busy{false};
std::atomic<int> progress{0};
std::atomic<uint32_t> active_job{0}, cancel_job_id{0};
std::atomic<uint64_t> next_sync{0};
bool spool_ready = false, ledger_dirty = false;
int reserved_day = 0;
enum ControlType { FETCH = 1, PROBE = 2, DISCONNECT = 3 };
struct Control {
    int type = FETCH, day = 0;
};
uint64_t seconds() {
    return esp_timer_get_time() / 1000000;
}
int local_day() {
    time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}
bool clock_ready() {
    return time(nullptr) > 1735689600;
}
std::string stamp() {
    if (!clock_ready())
        return "avvio";
    time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    char out[24];
    strftime(out, sizeof(out), "%d/%m %H:%M:%S", &t);
    return out;
}
const char *field(const cJSON *root, const char *key) {
    auto v = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
}
void log_locked(const std::string &text, bool error = false) {
    message = text;
    if (error)
        last_error = text;
    logs.push_back({stamp(), text});
    if (logs.size() > 24)
        logs.pop_front();
}
void note(const std::string &text, bool error = false) {
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    log_locked(text, error);
    xSemaphoreGive(state_mutex);
}
bool configured() {
    return !credentials.client_id.empty() && !credentials.client_secret.empty() &&
           !credentials.refresh_token.empty();
}
std::string stringify(cJSON *json) {
    char *data = cJSON_PrintUnformatted(json);
    std::string result = data ? data : "";
    cJSON_free(data);
    cJSON_Delete(json);
    return result;
}
bool save_nvs(const char *key, cJSON *json) {
    auto data = stringify(json);
    return !data.empty() && nvs_set_str(storage, key, data.c_str()) == ESP_OK &&
           nvs_commit(storage) == ESP_OK;
}
cJSON *read_nvs(const char *key) {
    size_t size = 0;
    if (nvs_get_str(storage, key, nullptr, &size) != ESP_OK || size == 0 || size > 16384)
        return nullptr;
    std::string value(size, '\0');
    if (nvs_get_str(storage, key, &value[0], &size) != ESP_OK)
        return nullptr;
    return cJSON_Parse(value.c_str());
}

std::string observer_json() {
    auto root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "day", observer.day);
    cJSON_AddBoolToObject(root, "initialized", observer.initialized);
    cJSON_AddBoolToObject(root, "enabled", observer.enabled);
    cJSON_AddNumberToObject(root, "daily_day", reserved_day);
    auto list = cJSON_AddArrayToObject(root, "seen");
    for (const auto &key : observer.seen)
        cJSON_AddItemToArray(list, cJSON_CreateString(key.c_str()));
    return stringify(root);
}
bool persist_ledger_locked() {
    std::string error;
    if (!spool.save_observer(observer_json(), error)) {
        ledger_dirty = true;
        last_error = "Salvataggio stato coda non riuscito";
        return false;
    }
    ledger_dirty = false;
    return true;
}
void load_observer() {
    auto root = cJSON_Parse(spool.observer_state().c_str());
    if (root) {
        auto day = cJSON_GetObjectItem(root, "day"), daily = cJSON_GetObjectItem(root, "daily_day");
        if (cJSON_IsNumber(day))
            observer.day = day->valueint;
        if (cJSON_IsNumber(daily))
            reserved_day = std::max(reserved_day, daily->valueint);
        observer.initialized = cJSON_IsTrue(cJSON_GetObjectItem(root, "initialized"));
        observer.enabled = cJSON_IsTrue(cJSON_GetObjectItem(root, "enabled"));
        auto list = cJSON_GetObjectItem(root, "seen");
        if (cJSON_IsArray(list)) {
            cJSON *item = nullptr;
            cJSON_ArrayForEach(item, list) {
                if (cJSON_IsString(item) && strlen(item->valuestring) == 16 &&
                    observer.seen.size() < 256)
                    observer.seen.insert(item->valuestring);
            }
        }
        cJSON_Delete(root);
    }
    for (const auto &job : spool.jobs()) {
        if (job.source == Source::Daily)
            reserved_day = std::max(reserved_day, job.day);
        if (job.source == Source::Dynamic && job.day == observer.day && job.key.size() > 8 &&
            observer.seen.size() < 256) {
            auto colon = job.key.find_last_of(':');
            if (colon != std::string::npos)
                observer.seen.insert(job.key.substr(colon + 1));
        }
    }
    persist_ledger_locked();
}
void load_config() {
    auto root = read_nvs("config");
    if (root) {
        credentials.client_id = field(root, "oauth_client_id");
        credentials.client_secret = field(root, "oauth_client_secret");
        credentials.refresh_token = field(root, "refresh_token");
        credentials.calendar_id = field(root, "calendar_id");
        if (credentials.calendar_id.empty())
            credentials.calendar_id = "primary";
        network_config.ssid = field(root, "wifi_ssid");
        network_config.password = field(root, "wifi_password");
        auto h = cJSON_GetObjectItem(root, "print_hour"),
             m = cJSON_GetObjectItem(root, "print_minute");
        if (cJSON_IsNumber(h) && h->valueint >= 0 && h->valueint < 24)
            settings.hour = h->valueint;
        if (cJSON_IsNumber(m) && m->valueint >= 0 && m->valueint < 60)
            settings.minute = m->valueint;
        cJSON_Delete(root);
    }
    int32_t hour = settings.hour, minute = settings.minute, day = 0;
    uint8_t automatic = 1;
    nvs_get_i32(storage, "hour", &hour);
    nvs_get_i32(storage, "minute", &minute);
    nvs_get_i32(storage, "reserved", &day);
    nvs_get_u8(storage, "automatic", &automatic);
    settings.hour = std::max(0, std::min(23, int(hour)));
    settings.minute = std::max(0, std::min(59, int(minute)));
    settings.automatic = automatic;
    reserved_day = day;
    std::string error;
    root = read_nvs("settings");
    if (root) {
        parse_settings(root, settings, error);
        cJSON_Delete(root);
    }
    root = read_nvs("network");
    if (root) {
        NetworkConfig parsed;
        if (parse_network(root, network_config, parsed, error))
            network_config = parsed;
        cJSON_Delete(root);
    }
    size_t size = 0;
    if (nvs_get_str(storage, "webpass", nullptr, &size) == ESP_OK && size > 0 && size < 80) {
        std::string pass(size, '\0');
        if (nvs_get_str(storage, "webpass", &pass[0], &size) == ESP_OK)
            web_password = pass.c_str();
    }
    if (web_password.empty()) {
        char pass[33];
        for (int i = 0; i < 4; ++i)
            snprintf(pass + i * 8, 9, "%08lx", static_cast<unsigned long>(esp_random()));
        web_password = pass;
        nvs_set_str(storage, "webpass", pass);
        nvs_commit(storage);
    }
}
const char *source_name(Source source) {
    switch (source) {
    case Source::Daily:
        return "daily";
    case Source::Dynamic:
        return "dynamic";
    case Source::Test:
        return "test";
    default:
        return "manual";
    }
}
std::string event_payload(int day, const std::vector<Event> &events, const std::string &heading) {
    auto root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "day", day);
    cJSON_AddStringToObject(root, "heading", heading.c_str());
    auto list = cJSON_AddArrayToObject(root, "events");
    for (const auto &event : events) {
        cJSON_AddItemToArray(list, encode_event(event));
    }
    return stringify(root);
}
bool parse_payload(const std::string &payload, int &day, std::vector<Event> &events,
                   std::string &heading) {
    auto root = cJSON_Parse(payload.c_str());
    if (!root)
        return false;
    auto d = cJSON_GetObjectItem(root, "day");
    auto list = cJSON_GetObjectItem(root, "events");
    day = cJSON_IsNumber(d) ? d->valueint : 0;
    heading = field(root, "heading");
    bool ok = valid_day(day) && cJSON_IsArray(list) && cJSON_GetArraySize(list) <= 100;
    cJSON *item = nullptr;
    if (ok)
        cJSON_ArrayForEach(item, list) {
            Event event;
            if (!decode_event(item,event)) {
                ok = false;
                break;
            }
            events.push_back(std::move(event));
        }
    cJSON_Delete(root);
    return ok;
}
bool add_job_locked(Source source, int day, const std::vector<Event> &items,
                    const std::string &heading, const std::string &label, const std::string &key,
                    uint32_t &id, std::string &error) {
    if (!spool_ready) {
        error = "Memoria della coda non disponibile";
        return false;
    }
    auto receipt = make_receipt(day, items, heading);
    if (!receipt.valid()) {
        error = receipt.error();
        return false;
    }
    auto payload = event_payload(day, items, heading);
    if (!spool.enqueue(source, day, label, payload, key, id, error))
        return false;
    log_locked("Stampa #" + std::to_string(id) + " salvata in coda");
    return true;
}
bool enqueue_manual(int day, const std::string &event_id, bool test, std::string &error) {
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    std::vector<Event> items;
    uint32_t id = 0;
    bool ok = false;
    if (test) {
        items=receipt_demo_events();
        day=receipt_demo_day;
        ok = add_job_locked(Source::Test, day, items, "AGENDA DEL GIORNO", "Prova grafica (dati demo)", "", id,
                            error);
    } else {
        const Cache *cache = today_cache.valid && today_cache.day == day ? &today_cache
                             : view_cache.valid && view_cache.day == day ? &view_cache
                                                                         : nullptr;
        if (!cache)
            error = "Aggiorna il giorno selezionato prima di stamparlo";
        else {
            if (event_id.empty())
                items = cache->events;
            else {
                auto it = std::find_if(cache->events.begin(), cache->events.end(),
                                       [&](const Event &e) { return e.id == event_id; });
                if (it != cache->events.end())
                    items.push_back(*it);
                else
                    error = "Evento non disponibile per il giorno selezionato";
            }
            if (event_id.empty() || !items.empty())
                ok = add_job_locked(Source::Manual, day, items,
                                    event_id.empty() ? "AGENDA DEL GIORNO" : "PROMEMORIA",
                                    event_id.empty() ? "Agenda " + day_string(day) : items[0].title,
                                    "", id, error);
        }
    }
    xSemaphoreGive(state_mutex);
    return ok;
}
bool enqueue_control(int type, int day) {
    Control command;
    command.type = type;
    command.day = day;
    return xQueueSend(controls, &command, 0) == pdTRUE;
}
void cancel_active() {
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    auto id = active_job.load();
    if (id) {
        cancel_job_id.store(id);
        printer::cancel();
    }
    xSemaphoreGive(state_mutex);
}

cJSON *status_json() {
    auto net = device_network::snapshot();
    auto root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "status");
    cJSON_AddStringToObject(root, "version", "0.4.2");
    cJSON_AddStringToObject(root, "board", "ESP32-C6");
    cJSON_AddBoolToObject(root, "configured", configured());
    cJSON_AddBoolToObject(root, "wifi", net.connected);
    cJSON_AddBoolToObject(root, "clock", clock_ready());
    cJSON_AddBoolToObject(root, "printer", printer::ready());
    cJSON_AddBoolToObject(root, "busy", busy.load());
    cJSON_AddNumberToObject(root, "progress", progress.load());
    cJSON_AddNumberToObject(root, "heap_free", esp_get_free_heap_size());
    cJSON_AddNumberToObject(root, "uptime", seconds());
    cJSON_AddStringToObject(root, "ip", net.ip.c_str());
    cJSON_AddStringToObject(root, "hostname", "agendaprint.local");
    cJSON_AddBoolToObject(root, "recovery_ap", net.ap);
    cJSON_AddStringToObject(root, "today", clock_ready() ? day_string(local_day()).c_str() : "");
    cJSON_AddStringToObject(root, "firmware", printer::firmware().c_str());
    cJSON_AddStringToObject(root, "state_raw", printer::raw_state().c_str());
    cJSON_AddStringToObject(root, "ble_diagnostics", printer::diagnostics().c_str());
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    cJSON_AddStringToObject(root, "message", message.c_str());
    cJSON_AddStringToObject(root, "last_error", last_error.c_str());
    cJSON_AddStringToObject(root, "last_sync", last_sync.c_str());
    cJSON_AddStringToObject(root, "selected_date", day_string(view_cache.day).c_str());
    cJSON_AddNumberToObject(root, "reserved_day", reserved_day);
    cJSON_AddItemToObject(root, "settings", settings_json(settings));
    cJSON_AddNumberToObject(root, "print_hour", settings.hour);
    cJSON_AddNumberToObject(root, "print_minute", settings.minute);
    cJSON_AddBoolToObject(root, "automatic", settings.automatic);
    auto public_net = network_config;
    if (public_net.dhcp) {
        public_net.ip = net.ip;
        public_net.gateway = net.gateway;
        public_net.netmask = net.netmask;
        public_net.dns = net.dns;
    }
    cJSON_AddItemToObject(root, "network", network_json(public_net));
    auto events = cJSON_AddArrayToObject(root, "events");
    if (view_cache.valid)
        for (const auto &event : view_cache.events) {
            auto item = encode_event(event);
            cJSON_AddStringToObject(item, "time", event_time(event).c_str());
            cJSON_AddItemToArray(events, item);
        }
    cJSON_AddNumberToObject(root, "queue_count", spool.jobs().size());
    cJSON_AddNumberToObject(root, "queue_capacity", 16);
    cJSON_AddBoolToObject(root, "spool_ready", spool_ready);
    cJSON_AddStringToObject(root, "spool_error", spool_error.c_str());
    auto list = cJSON_AddArrayToObject(root, "queue");
    auto now = seconds();
    for (const auto &job : spool.jobs()) {
        auto item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "id", job.id);
        cJSON_AddStringToObject(item, "source", source_name(job.source));
        cJSON_AddStringToObject(item, "date", day_string(job.day).c_str());
        cJSON_AddStringToObject(item, "label", job.label.c_str());
        cJSON_AddStringToObject(item, "state", job.sending ? "sending" : "pending");
        cJSON_AddNumberToObject(item, "attempts", job.attempts);
        cJSON_AddNumberToObject(item, "retry_in",
                                job.next_attempt > now ? job.next_attempt - now : 0);
        cJSON_AddItemToArray(list, item);
    }
    auto entries = cJSON_AddArrayToObject(root, "logs");
    for (const auto &entry : logs) {
        auto item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "time", entry.time.c_str());
        cJSON_AddStringToObject(item, "message", entry.message.c_str());
        cJSON_AddItemToArray(entries, item);
    }
    xSemaphoreGive(state_mutex);
    auto next = next_sync.load();
    cJSON_AddNumberToObject(root, "next_sync_in", next > now ? next - now : 0);
    return root;
}
void serial_json(cJSON *root) {
    auto line = stringify(root);
    xSemaphoreTake(serial_mutex, portMAX_DELAY);
    usb_serial_jtag_write_bytes(line.data(), line.size(), pdMS_TO_TICKS(1500));
    usb_serial_jtag_write_bytes("\n", 1, pdMS_TO_TICKS(300));
    xSemaphoreGive(serial_mutex);
}
void result(const char *command, bool ok) {
    auto root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "result");
    cJSON_AddStringToObject(root, "cmd", command);
    cJSON_AddBoolToObject(root, "ok", ok);
    serial_json(root);
}
bool configure(cJSON *root) {
    if (busy.load())
        return false;
    for (const char *key :
         {"wifi_ssid", "oauth_client_id", "oauth_client_secret", "refresh_token", "calendar_id"})
        if (!*field(root, key) || strlen(field(root, key)) > 4096)
            return false;
    auto ssid = std::string(field(root, "wifi_ssid")),
         password = std::string(field(root, "wifi_password"));
    if (ssid.size() > 32 || password.size() > 63 ||
        strcmp(field(root, "timezone"), "CET-1CEST,M3.5.0,M10.5.0/3") != 0)
        return false;
    cJSON_DeleteItemFromObjectCaseSensitive(root, "cmd");
    auto copy = cJSON_Duplicate(root, true);
    if (!save_nvs("config", copy))
        return false;
    NetworkConfig net;
    net.ssid = ssid;
    net.password = password;
    return save_nvs("network", network_json(net, true));
}
void usb_task(void *) {
    std::string line;
    line.reserve(8192);
    bool oversized = false;
    for (;;) {
        uint8_t byte;
        if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(100)) != 1)
            continue;
        if (byte == '\r')
            continue;
        if (byte != '\n') {
            if (line.size() < 8191 && !oversized)
                line += char(byte);
            else
                oversized = true;
            continue;
        }
        if (oversized) {
            line.clear();
            oversized = false;
            result("invalid", false);
            continue;
        }
        auto root = cJSON_ParseWithLength(line.c_str(), line.size());
        line.clear();
        if (!root) {
            result("invalid", false);
            continue;
        }
        std::string cmd = field(root, "cmd"), error;
        if (cmd == "status")
            serial_json(status_json());
        else if (cmd == "configure") {
            bool ok = configure(root);
            result("configure", ok);
            if (ok) {
                vTaskDelay(pdMS_TO_TICKS(500));
                esp_restart();
            }
        } else if (cmd == "web_access") {
            auto net = device_network::snapshot();
            auto reply = cJSON_CreateObject();
            cJSON_AddStringToObject(reply, "type", "web_access");
            cJSON_AddStringToObject(reply, "user", "admin");
            cJSON_AddStringToObject(reply, "password", web_password.c_str());
            cJSON_AddStringToObject(reply, "ip", net.ip.c_str());
            cJSON_AddStringToObject(reply, "hostname", "agendaprint.local");
            cJSON_AddStringToObject(reply, "recovery_ssid", net.ap_ssid.c_str());
            serial_json(reply);
        } else if (cmd == "print" || cmd == "print_test") {
            int day = local_day();
            if (*field(root, "date"))
                day = parse_day(field(root, "date"));
            bool ok = enqueue_manual(day, field(root, "event_id"), cmd == "print_test", error);
            result(cmd.c_str(), ok);
        } else if (cmd == "probe")
            result("probe", enqueue_control(PROBE, 0));
        else if (cmd == "disconnect")
            result("disconnect", enqueue_control(DISCONNECT, 0));
        else if (cmd == "cancel") {
            cancel_active();
            result("cancel", true);
        } else
            result("invalid", false);
        cJSON_Delete(root);
    }
}

bool daily_due_locked(int day) {
    time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    if (day != local_day())
        return false;
    int weekday = (t.tm_wday + 6) % 7;
    return settings.automatic && (settings.weekdays & (1 << weekday)) &&
           t.tm_hour * 60 + t.tm_min >= settings.hour * 60 + settings.minute && reserved_day != day;
}
void process_today_locked(int day, const std::vector<Event> &events) {
    if (!spool_ready) {
        last_error=spool_error;
        return;
    }
    auto novel = observer.observe(day, events, settings.dynamic);
    bool daily = false;
    std::string error;
    uint32_t id = 0;
    if (daily_due_locked(day)) {
        daily = add_job_locked(Source::Daily, day, events, "AGENDA DEL GIORNO",
                               "Agenda programmata " + day_string(day),
                               "daily:" + std::to_string(day), id, error);
        if (daily) {
            reserved_day = day;
            for (const auto &event : events)
                observer.acknowledge(event);
        } else {
            last_error = error;
        }
    }
    if (settings.dynamic && !daily)
        for (const auto &event : novel) {
            if (observer.seen.size() >= 256) {
                last_error = "Limite giornaliero dei promemoria raggiunto";
                break;
            }
            std::string key = "dynamic:" + std::to_string(day) + ":" + EventObserver::key(event);
            if (add_job_locked(Source::Dynamic, day, {event}, "NUOVO IMPEGNO", event.title, key, id,
                               error))
                observer.acknowledge(event);
            else {
                last_error =
                    "Coda piena o non disponibile: nuovo evento rinviato al prossimo controllo";
                break;
            }
        }
    persist_ledger_locked();
}
bool fetch_day_into_cache(int day, bool selected) {
    if (!configured() || !device_network::snapshot().connected || !clock_ready()) {
        note("Calendario non disponibile: controllare rete e orologio", true);
        return false;
    }
    busy.store(true);
    std::vector<Event> items;
    std::string error;
    bool ok = fetch_day(credentials, day, items, error);
    if (ok && day == local_day() && !clock_ready()) {
        ok = false;
        error = "Orologio non disponibile";
    }
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (ok) {
        last_error.clear();
        today_cache.day = day == local_day() ? day : today_cache.day;
        if (day == local_day()) {
            today_cache.valid = true;
            today_cache.events = items;
            process_today_locked(day, items);
        }
        if (selected || view_cache.day == day || view_cache.day == 0) {
            view_cache.day = day;
            view_cache.valid = true;
            view_cache.events = items;
        }
        last_sync = stamp();
        log_locked("Calendario aggiornato: " + day_string(day));
    } else {
        if (selected) {
            view_cache.day = day;
            view_cache.valid = false;
            view_cache.events.clear();
        }
        log_locked(error, true);
    }
    xSemaphoreGive(state_mutex);
    busy.store(false);
    return ok;
}
void drain_queue() {
    if (active_job.load())
        return;
    PendingJob job;
    Settings profile;
    std::string payload, error;
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (finalizer.pending() && !finalizer.flush(spool, error)) {
        xSemaphoreGive(state_mutex);
        return;
    }
    if (!spool_ready || (ledger_dirty && !persist_ledger_locked())) {
        xSemaphoreGive(state_mutex);
        return;
    }
    auto due = spool.front_due(seconds());
    if (!due) {
        xSemaphoreGive(state_mutex);
        return;
    }
    job = *due;
    profile = settings;
    if (!spool.snapshot(job.id, payload, error)) {
        log_locked("Coda non leggibile: " + error, true);
        std::string ignored;
        spool.retry(job.id, seconds(), ignored);
        xSemaphoreGive(state_mutex);
        return;
    }
    if (!spool.start(job.id, error)) {
        log_locked("Impossibile salvare l'inizio della stampa", true);
        xSemaphoreGive(state_mutex);
        return;
    }
    active_job.store(job.id);
    busy.store(true);
    progress.store(0);
    printer::begin_job();
    xSemaphoreGive(state_mutex);
    note("Collegamento MX10 per stampa #" + std::to_string(job.id));
    bool connected = printer::ensure_ready(5000);
    bool ok = false;
    if (connected && !printer::cancelled()) {
        int day = 0;
        std::vector<Event> events;
        std::string heading;
        if (parse_payload(payload, day, events, heading)) {
            payload.clear();
            auto receipt = make_receipt(day, events, heading);
            events.clear();
            if (receipt.valid()) {
                note("Invio stampa #" + std::to_string(job.id));
                printer::PrintOptions options;
                options.chunk_delay_ms = profile.chunk_delay_ms;
                options.end_feed_steps = profile.end_feed_steps;
                ok = printer::print_raster(
                    receipt.height(), [&](unsigned y) { return receipt.row(y); },
                    [](int n, int total) { progress.store(100 * n / total); }, options);
            } else
                error = receipt.error();
        } else
            error = "Contenuto della stampa non valido";
    }
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (cancel_job_id.load() == job.id) {
        if (finalizer.settle(spool, job.id, DeliveryFinalizer::Outcome::Cancelled, seconds(),
                             error))
            log_locked("Stampa annullata e rimossa dalla coda");
        else
            log_locked("Annullamento in attesa di salvataggio", true);
        cancel_job_id.store(0);
    } else if (ok) {
        if (finalizer.settle(spool, job.id, DeliveryFinalizer::Outcome::Sent, seconds(), error))
            log_locked("Stampa #" + std::to_string(job.id) + " inviata alla MX10");
        else
            log_locked(
                "Invio concluso ma salvataggio coda non riuscito: verificare prima di ristampare",
                true);
    } else {
        if (!finalizer.settle(spool, job.id, DeliveryFinalizer::Outcome::Retry, seconds(), error))
            log_locked("Impossibile aggiornare la coda persistente", true);
        else
            log_locked(connected
                           ? "Invio interrotto: nuova prova tra 30 secondi"
                           : "MX10 non disponibile: stampa in attesa, nuova prova tra 30 secondi");
    }
    xSemaphoreGive(state_mutex);
    active_job.store(0);
    busy.store(false);
}
void worker(void *) {
    for (;;) {
        device_network::tick();
        Control command;
        if (xQueueReceive(controls, &command, pdMS_TO_TICKS(250)) == pdTRUE) {
            if (command.type == FETCH) {
                int day = command.day ? command.day : local_day();
                fetch_day_into_cache(day, true);
            } else if (command.type == PROBE) {
                busy.store(true);
                bool ok = printer::probe();
                note(ok ? "MX10 collegata; informazioni lette"
                     : printer::ready()
                         ? "MX10 collegata; informazioni diagnostiche non disponibili"
                         : "MX10 non disponibile");
                busy.store(false);
            } else if (command.type == DISCONNECT && !active_job.load())
                printer::disconnect();
        }
        if (configured() && clock_ready() && device_network::snapshot().connected &&
            seconds() >= next_sync.load()) {
            Settings profile;
            xSemaphoreTake(state_mutex, portMAX_DELAY);
            profile = settings;
            xSemaphoreGive(state_mutex);
            next_sync.store(seconds() + profile.poll_minutes * 60);
            fetch_day_into_cache(local_day(), false);
        }
        drain_queue();
    }
}

bool authenticated(httpd_req_t *request) {
    char supplied[128] = {};
    size_t length = httpd_req_get_hdr_value_len(request, "Authorization");
    std::string login = "admin:" + web_password;
    unsigned char encoded[100];
    size_t size = 0;
    mbedtls_base64_encode(encoded, sizeof(encoded), &size,
                          reinterpret_cast<const unsigned char *>(login.data()), login.size());
    std::string expected = "Basic " + std::string(reinterpret_cast<char *>(encoded), size);
    if (length < sizeof(supplied) &&
        httpd_req_get_hdr_value_str(request, "Authorization", supplied, sizeof(supplied)) ==
            ESP_OK &&
        expected == supplied)
        return true;
    httpd_resp_set_status(request, "401 Unauthorized");
    httpd_resp_set_hdr(request, "WWW-Authenticate", "Basic realm=\"AgendaPrint\"");
    httpd_resp_sendstr(request, "Autenticazione necessaria");
    return false;
}
esp_err_t json_response(httpd_req_t *request, cJSON *root) {
    auto text = stringify(root);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, text.data(), text.size());
}
esp_err_t failure(httpd_req_t *request, const std::string &text,
                  const char *status = "409 Conflict") {
    httpd_resp_set_status(request, status);
    auto root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "error", text.c_str());
    return json_response(request, root);
}
esp_err_t page(httpd_req_t *request) {
    if (!authenticated(request))
        return ESP_OK;
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "X-Frame-Options", "DENY");
    return httpd_resp_send(request, WEB_PAGE, HTTPD_RESP_USE_STRLEN);
}
esp_err_t get_status(httpd_req_t *request) {
    if (!authenticated(request))
        return ESP_OK;
    return json_response(request, status_json());
}
esp_err_t mutate(httpd_req_t *request) {
    if (!authenticated(request))
        return ESP_OK;
    char marker[8];
    if (httpd_req_get_hdr_value_str(request, "X-AgendaPrint", marker, sizeof(marker)) != ESP_OK ||
        strcmp(marker, "1") != 0)
        return failure(request, "Richiesta non valida", "403 Forbidden");
    if (request->content_len > 4096)
        return failure(request, "Richiesta troppo lunga", "400 Bad Request");
    std::string body(request->content_len, '\0');
    size_t received = 0;
    while (received < body.size()) {
        int count = httpd_req_recv(request, &body[received], body.size() - received);
        if (count <= 0)
            return ESP_FAIL;
        received += count;
    }
    if (body.find("\\u0000") != std::string::npos)
        return failure(request, "Carattere non valido", "400 Bad Request");
    auto root = cJSON_Parse(body.c_str());
    std::string error;
    bool ok = false;
    std::string uri = request->uri;
    if (uri == "/api/cancel") {
        cancel_active();
        ok = true;
    } else if (uri == "/api/calendar" && root) {
        int day = parse_day(field(root, "date"));
        ok = day && enqueue_control(FETCH, day);
        if (!ok)
            error = "Giorno non valido o aggiornamento occupato";
    } else if (uri == "/api/job" && root) {
        std::string job = field(root, "job");
        int day = *field(root, "date") ? parse_day(field(root, "date")) : local_day();
        if (job == "fetch")
            ok = valid_day(day) && enqueue_control(FETCH, day);
        else if (job == "probe")
            ok = enqueue_control(PROBE, 0);
        else if (job == "print" || job == "test") {
            if (valid_day(day) || job == "test")
                ok = enqueue_manual(day, field(root, "event_id"), job == "test", error);
        }
        if (!ok && error.empty())
            error = "Comando non disponibile";
    } else if (uri == "/api/queue" && root) {
        auto value = cJSON_GetObjectItem(root, "id");
        uint32_t id =
            cJSON_IsNumber(value) && value->valuedouble == value->valueint && value->valueint > 0
                ? value->valueint
                : 0;
        std::string action = field(root, "action");
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        if (id && id != active_job.load() && !finalizer.pending()) {
            if (action == "remove")
                ok = spool.remove(id, error);
            else if (action == "retry")
                ok = spool.retry_now(id, error);
        } else
            error = "La stampa è attiva: usare Interrompi";
        xSemaphoreGive(state_mutex);
    } else if ((uri == "/api/settings" || uri == "/api/schedule") && root) {
        Settings parsed;
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        if (uri == "/api/schedule") {
            auto base = settings_json(settings);
            for (const char *key : {"hour", "minute", "automatic"}) {
                auto value = cJSON_GetObjectItem(root, key);
                if (value)
                    cJSON_ReplaceItemInObject(base, key, cJSON_Duplicate(value, true));
            }
            ok = parse_settings(base, parsed, error);
            cJSON_Delete(base);
        } else
            ok = parse_settings(root, parsed, error);
        if (ok) {
            ok = save_nvs("settings", settings_json(parsed));
            if (ok) {
                settings = parsed;
                next_sync.store(0);
                log_locked("Impostazioni salvate");
            } else
                error = "Salvataggio impostazioni non riuscito";
        }
        xSemaphoreGive(state_mutex);
    } else if (uri == "/api/network" && root) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        NetworkConfig parsed;
        if (!busy.load() && parse_network(root, network_config, parsed, error)) {
            ok = save_nvs("network", network_json(parsed, true));
            if (ok) {
                network_config = parsed;
                device_network::request(parsed);
                log_locked("Rete salvata: applicazione in corso");
            } else
                error = "Salvataggio rete non riuscito";
        } else if (error.empty())
            error = "Attendere la fine dell'operazione in corso";
        xSemaphoreGive(state_mutex);
    }
    cJSON_Delete(root);
    if (!ok)
        return failure(request, error.empty() ? "Operazione non disponibile" : error);
    auto reply = cJSON_CreateObject();
    cJSON_AddBoolToObject(reply, "ok", true);
    return json_response(request, reply);
}
void web_start() {
    httpd_config_t conf = HTTPD_DEFAULT_CONFIG();
    conf.stack_size = 12288;
    conf.max_uri_handlers = 12;
    conf.max_open_sockets = 5;
    conf.lru_purge_enable = true;
    httpd_handle_t server = nullptr;
    ESP_ERROR_CHECK(httpd_start(&server, &conf));
    httpd_uri_t route{};
    route.uri = "/";
    route.method = HTTP_GET;
    route.handler = page;
    httpd_register_uri_handler(server, &route);
    route.uri = "/api/status";
    route.handler = get_status;
    httpd_register_uri_handler(server, &route);
    for (const char *uri : {"/api/job", "/api/calendar", "/api/queue", "/api/settings",
                            "/api/schedule", "/api/network", "/api/cancel"}) {
        route.uri = uri;
        route.method = HTTP_POST;
        route.handler = mutate;
        httpd_register_uri_handler(server, &route);
    }
}
} // namespace
extern "C" void app_main() {
    state_mutex = xSemaphoreCreateMutex();
    serial_mutex = xSemaphoreCreateMutex();
    controls = xQueueCreate(4, sizeof(Control));
    esp_err_t rc = nvs_flash_init();
    if (rc == ESP_ERR_NVS_NO_FREE_PAGES || rc == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        rc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(rc);
    ESP_ERROR_CHECK(nvs_open("agenda", NVS_READWRITE, &storage));
    load_config();
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    std::string error;
    spool_ready = spool.init(error);
    if (spool_ready)
        load_observer();
    else {
        spool_error=error;
        last_error = error;
    }
    usb_serial_jtag_driver_config_t usb{};
    usb.tx_buffer_size = 4096;
    usb.rx_buffer_size = 8192;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    printer::start();
    device_network::start(network_config, web_password,
                          [](const std::string &text) { note(text); });
    web_start();
    xTaskCreate(usb_task, "usb_setup", 12288, nullptr, 4, nullptr);
    xTaskCreate(worker, "agenda_worker", 16384, nullptr, 3, nullptr);
    auto boot = cJSON_CreateObject();
    cJSON_AddStringToObject(boot, "type", "boot");
    cJSON_AddStringToObject(boot, "version", "0.4.2");
    serial_json(boot);
    note(spool_ready ? "AgendaPrint pronto" : "Coda non disponibile: controllare diagnostica",
         !spool_ready);
}
