// Host regression harness; uses real cJSON and simulated HTTP, never Google.
// Compile with core.cpp, cJSON.c and -Icalendar_stubs -I<cJSON include dir>.
// The ESP-IDF build does not compile this host-only harness.
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
#include "calendar_stubs/esp_http_client.h"
#ifdef _WIN32
// MinGW's CRT has no POSIX *_r wrappers. Production uses ESP-IDF/newlib.
#include <ctime>
inline std::tm* localtime_r(const time_t* t, std::tm* result) {
    auto* p = std::localtime(t); if (!p) return nullptr; *result = *p; return result;
}
inline std::tm* gmtime_r(const time_t* t, std::tm* result) {
    auto* p = std::gmtime(t); if (!p) return nullptr; *result = *p; return result;
}
#endif
#include "../src/calendar.cpp"
#include "../src/event_snapshot.h"
struct Reply { int status; std::string body; };
static std::deque<Reply> replies;
static std::vector<std::string> urls, posts;
static bool complete = true;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t* config) {
    assert(config->timeout_ms == 15000 && config->crt_bundle_attach);
    assert(config->disable_auto_redirect);
    urls.emplace_back(config->url);
    auto* client = new FakeHttpClient{};
    client->config = *config;
    return client;
}
esp_err_t esp_http_client_set_header(esp_http_client_handle_t c, const char* key, const char* value) {
    if (std::string(key) == "Authorization") c->authorization = value;
    return ESP_OK;
}
esp_err_t esp_http_client_set_method(esp_http_client_handle_t, int method) { assert(method == HTTP_METHOD_POST); return ESP_OK; }
esp_err_t esp_http_client_set_post_field(esp_http_client_handle_t c, const char* body, int size) {
    c->post.assign(body, size); return ESP_OK;
}
esp_err_t esp_http_client_perform(esp_http_client_handle_t c) {
    assert(!replies.empty());
    auto reply = replies.front(); replies.pop_front(); c->status = reply.status;
    if (urls.back().find("/token") != std::string::npos) { assert(c->authorization.empty()); posts.push_back(c->post); }
    else assert(c->authorization == "Bearer memory-only");
    // Exercise multiple callbacks, including the bounded-response path.
    for (size_t offset = 0; offset < reply.body.size(); offset += 1024) {
        const int count = static_cast<int>(std::min(size_t(1024), reply.body.size() - offset));
        esp_http_client_event_t event{HTTP_EVENT_ON_DATA, c->config.user_data, &reply.body[offset], count};
        if (c->config.event_handler(&event) != ESP_OK) return ESP_FAIL;
    }
    return ESP_OK;
}
int esp_http_client_get_status_code(esp_http_client_handle_t c) { return c->status; }
bool esp_http_client_is_complete_data_received(esp_http_client_handle_t) { return complete; }
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t c) { delete c; return ESP_OK; }
static void oauth() { replies.push_back({200, R"({"access_token":"memory-only","token_type":"Bearer"})"}); }
int main() {
    using namespace agenda;
    CalendarCredentials credentials{"client +", "secret &", "refresh /", "a/b@example.com"};
    std::vector<Event> events(1); events[0].id = "previous";
    std::string error;
    oauth();
    replies.push_back({200, R"({"items":[{"id":"skip","status":"cancelled"},{"id":"one","summary":"Meeting\n\u001b","start":{"dateTime":"2026-11-27T10:00:00+01:00"},"end":{"dateTime":"2026-11-27T11:00:00+01:00"}}],"nextPageToken":"a+b/"})"});
    replies.push_back({200, R"({"items":[{"id":"two","start":{"date":"2026-11-27"},"end":{"date":"2026-11-28"}}]})"});
    assert(fetch_today(credentials, events, error));
    assert(error.empty() && events.size() == 2 && events[0].title == "Meeting  ");
    assert(events[1].all_day && events[1].title == "(Senza titolo)");
    assert(events[1].description.empty() && events[1].location.empty());
    Event detail;
    Json detail_json(cJSON_Parse(R"({"id":"details","start":{"dateTime":"2026-11-27T10:00:00+01:00"},"end":{"dateTime":"2026-11-27T11:00:00+01:00"},"description":"<p>Portare <b>caffè</b> &amp; documenti</p><div>Seconda riga<br>Fine</div>","location":"Via Roma 12"})"),cJSON_Delete);
    assert(parse_event(detail_json.get(),detail));
    assert(detail.description=="Portare caffè & documenti\nSeconda riga\nFine");
    assert(detail.location=="Via Roma 12");
    Json encoded(encode_event(detail),cJSON_Delete);
    char* serialized=cJSON_PrintUnformatted(encoded.get());
    Json restored(cJSON_Parse(serialized),cJSON_Delete);cJSON_free(serialized);
    Event recovered;
    assert(decode_event(restored.get(),recovered));
    assert(recovered.description==detail.description && recovered.location==detail.location && recovered.end==detail.end);
    cJSON_DeleteItemFromObject(restored.get(),"description");
    cJSON_DeleteItemFromObject(restored.get(),"location");
    assert(decode_event(restored.get(),recovered) && recovered.description.empty() && recovered.location.empty());
    cJSON_AddStringToObject(restored.get(),"description",std::string(2049,'x').c_str());
    assert(!decode_event(restored.get(),recovered));
    assert(clean_detail("<script>hidden</script><p>Visible</p>",2048,true)=="Visible");
    const auto shortened=clean_detail(std::string(3000,'x').c_str(),2048,true);
    assert(shortened.size()<=2048 && shortened.find("[TESTO ABBREVIATO]")!=std::string::npos);
    assert(clean_detail("<p></p>",2048,true).empty());
    assert(urls[1].find("description%2Clocation")!=std::string::npos);
    assert(posts.back() == "grant_type=refresh_token&client_id=client%20%2B&client_secret=secret%20%26&refresh_token=refresh%20%2F");
    assert(urls[1].find("a%2Fb%40example.com/events?") != std::string::npos);
    assert(urls.back().find("&pageToken=a%2Bb%2F") != std::string::npos);
    const auto preserved = events[0].id;
    oauth(); replies.push_back({403, "secret response body"});
    assert(!fetch_today(credentials, events, error));
    assert(error == "Google HTTP status 403" && events[0].id == preserved);
    oauth(); replies.push_back({200, std::string(48 * 1024 + 1, 'x')});
    assert(!fetch_today(credentials, events, error) && error.find("size limit") != std::string::npos);
    assert(events[0].id == preserved);
    oauth(); replies.push_back({200, R"({"items":[{"id":"broken"}]})"});
    assert(!fetch_today(credentials, events, error) && events[0].id == preserved);
    oauth();
    for (int i = 0; i < 10; ++i) replies.push_back({200, R"({"items":[],"nextPageToken":"more"})"});
    assert(!fetch_today(credentials, events, error) && error.find("10 pages") != std::string::npos);
    oauth();
    std::string many = "{\"items\":[";
    for (int i = 0; i < 101; ++i) {
        if (i) many += ',';
        many += R"({"id":"event","start":{"date":"2026-11-27"},"end":{"date":"2026-11-28"}})";
    }
    many += "]}"; replies.push_back({200, many});
    assert(!fetch_today(credentials, events, error) && error.find("100 events") != std::string::npos);
    oauth(); replies.push_back({200, "{}"});
    complete = false;
    assert(!fetch_today(credentials, events, error) && error == "HTTPS request failed");
    complete = true; replies.clear();
    std::string title(159, 'a'); title += "\xc3\xa8";
    assert(clean_title(title.c_str()).size() == 159);
    assert(clean_title("\xc3\xa8").size() == 2);
    assert(clean_title("\xed\xa0\x80").find('?') != std::string::npos);
    oauth(); replies.push_back({200, "{}"});
    assert(fetch_today(credentials, events, error) && events.empty());
    std::string begin, end;
    assert(!day_bounds(0, begin, end));
#ifndef _WIN32
    // Linux/newlib honor this POSIX TZ rule; Windows CRT does not support it.
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1); tzset();
    std::tm local{};
    local.tm_year = 126; local.tm_mon = 2; local.tm_mday = 29;
    local.tm_hour = 12; local.tm_isdst = -1;
    assert(day_bounds(std::mktime(&local), begin, end));
    assert(begin == "2026-03-28T23:00:00Z" && end == "2026-03-29T22:00:00Z");
    local = {}; local.tm_year = 126; local.tm_mon = 9; local.tm_mday = 25;
    local.tm_hour = 12; local.tm_isdst = -1;
    assert(day_bounds(std::mktime(&local), begin, end));
    assert(begin == "2026-10-24T22:00:00Z" && end == "2026-10-25T23:00:00Z");
#endif
    assert(!fetch_day(credentials,20260229,events,error));
    assert(!fetch_day(credentials,20261301,events,error));
    assert(date_bounds(20280229,begin,end));
    replies.push_back({200,R"({"access_token":"memory-only","expires_in":3600})"});
    replies.push_back({200,"{}"});
    assert(fetch_day(credentials,20261128,events,error));
    const auto requests=posts.size();
    replies.push_back({200,"{}"});
    assert(fetch_day(credentials,20261129,events,error) && posts.size()==requests);
    assert(urls.back().find("timeZone=Europe%2FRome")!=std::string::npos);
    token_cache.expires=std::time(nullptr)-1; // Simulated expiry, no wall-clock waiting.
    oauth();replies.push_back({200,"{}"});
    assert(fetch_day(credentials,20261129,events,error) && posts.size()==requests+1);
    replies.push_back({200,R"({"access_token":"memory-only","expires_in":3600})"});
    replies.push_back({200,"{}"});assert(fetch_day(credentials,20261129,events,error));
    credentials.client_secret="changed";
    oauth();replies.push_back({200,"{}"});
    const auto before_change=posts.size();
    assert(fetch_day(credentials,20261129,events,error) && posts.size()==before_change+1);
    oauth();replies.push_back({401,""});oauth();replies.push_back({200,"{}"});
    assert(fetch_day(credentials,20261129,events,error) && error.empty());
    oauth();replies.push_back({401,""});oauth();replies.push_back({401,""});
    assert(!fetch_day(credentials,20261129,events,error) && error=="Google HTTP status 401");
    assert(replies.empty());
    std::cout << "Calendar simulated HTTPS, encoding, pagination, atomic failure and UTF-8 OK\n";
}
