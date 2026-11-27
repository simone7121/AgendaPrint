#include "calendar.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include <cstring>
#include <cmath>
#include <cctype>
#include <ctime>
#include <memory>
#include <utility>

namespace agenda {
namespace {
constexpr size_t kBodyLimit = 48 * 1024;
constexpr size_t kEventLimit = 100;
constexpr unsigned kPageLimit = 10;
using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
struct Response {
    std::string body;
    bool oversized = false;
};

esp_err_t receive(esp_http_client_event_t* event) {
    auto* response = static_cast<Response*>(event->user_data);
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        const auto length = static_cast<size_t>(event->data_len);
        if (length > kBodyLimit - response->body.size()) {
            response->oversized = true;
            return ESP_FAIL;
        }
        response->body.append(static_cast<const char*>(event->data), length);
    }
    return ESP_OK;
}

// Redirects are deliberately disabled so authorization never follows another URL.
bool request(const std::string& url, const std::string* post,
             const std::string* token, std::string& body, std::string& error, int* http_status = nullptr) {
    Response response;
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.timeout_ms = 15000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.event_handler = receive;
    config.user_data = &response;
    config.disable_auto_redirect = true;
    auto client = esp_http_client_init(&config);
    if (!client) { error = "HTTPS initialization failed"; return false; }
    esp_err_t result = esp_http_client_set_header(client, "Accept", "application/json");
    std::string authorization;
    if (result == ESP_OK && token) {
        authorization = "Bearer " + *token;
        result = esp_http_client_set_header(client, "Authorization", authorization.c_str());
    }
    if (result == ESP_OK && post) {
        result = esp_http_client_set_method(client, HTTP_METHOD_POST);
        if (result == ESP_OK)
            result = esp_http_client_set_header(client, "Content-Type", "application/x-www-form-urlencoded");
        if (result == ESP_OK)
            result = esp_http_client_set_post_field(client, post->c_str(), static_cast<int>(post->size()));
    }
    if (result == ESP_OK) result = esp_http_client_perform(client);
    const int status = esp_http_client_get_status_code(client);
    if (http_status) *http_status = status;
    const bool complete = esp_http_client_is_complete_data_received(client);
    esp_http_client_cleanup(client);
    if (response.oversized) { error = "HTTPS response exceeds size limit"; return false; }
    if (result != ESP_OK || !complete) { error = "HTTPS request failed"; return false; }
    if (status != 200) { error = "Google HTTP status " + std::to_string(status); return false; }
    body.swap(response.body);
    return true;
}

const char* string_field(const cJSON* object, const char* key) {
    const auto* value = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsString(value) ? value->valuestring : nullptr;
}

// Keep printable valid UTF-8, turn controls/invalid input into spaces or '?',
// and stop at a codepoint boundary. Calendar text is never interpreted as markup.
std::string clean_text(const char* value, size_t limit, bool multiline=false) {
    std::string out;
    if (!value) return out;
    const auto* p = reinterpret_cast<const unsigned char*>(value);
    while (*p && out.size() < limit) {
        unsigned size = 1;
        uint32_t codepoint = *p;
        if (*p >= 0xc2 && *p <= 0xdf) { size = 2; codepoint &= 0x1f; }
        else if (*p >= 0xe0 && *p <= 0xef) { size = 3; codepoint &= 0x0f; }
        else if (*p >= 0xf0 && *p <= 0xf4) { size = 4; codepoint &= 0x07; }
        else if (*p >= 0x80) { out += '?'; ++p; continue; }
        bool valid = true;
        for (unsigned i = 1; i < size; ++i) {
            if (!p[i] || (p[i] & 0xc0) != 0x80) { valid = false; break; }
            codepoint = (codepoint << 6) | (p[i] & 0x3f);
        }
        if (!valid || (size == 3 && codepoint < 0x800) ||
            (size == 4 && codepoint < 0x10000) || codepoint > 0x10ffff ||
            (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
            out += '?'; ++p; continue;
        }
        if (multiline && (codepoint==10 || codepoint==13)) {
            if(!out.empty() && out.back()!='\n') out+='\n';
        } else if (codepoint < 0x20 || (codepoint >= 0x7f && codepoint <= 0x9f) ||
            codepoint == 0x2028 || codepoint == 0x2029) out += ' ';
        else {
            if (out.size() + size > limit) break;
            out.append(reinterpret_cast<const char*>(p), size);
        }
        p += size;
    }
    if(multiline) {
        const auto first=out.find_first_not_of(" \n");
        if(first==std::string::npos) return "";
        out=out.substr(first,out.find_last_not_of(" \n")-first+1);
    }
    return out;
}
std::string clean_title(const char* value) {
    auto out=clean_text(value,160);
    return out.find_first_not_of(' ')==std::string::npos?"(Senza titolo)":out;
}
// Google descriptions may contain HTML. Convert to bounded plain text, never
// interpret markup in the dashboard or on paper. Links keep their visible text.
std::string clean_detail(const char* value,size_t limit,bool html) {
    if(!value) return "";
    std::string plain,raw=value;
    bool suppressed=false;
    for(size_t i=0;i<raw.size();) {
        if(html && raw[i]=='<') {
            auto end=raw.find('>',i+1);
            if(end==std::string::npos) {if(!suppressed) plain+=raw.substr(i);break;}
            if(end!=std::string::npos) {
                auto tag=raw.substr(i+1,end-i-1);
                for(auto& c:tag) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                tag=tag.substr(0,tag.find_first_of(" \t/",!tag.empty() && tag[0]=='/'?1:0));
                if(tag=="script" || tag=="style") suppressed=true;
                if(tag=="/script" || tag=="/style") suppressed=false;
                if(!suppressed && (tag=="br" || tag=="p" || tag=="/p" || tag=="div" || tag=="/div" || tag=="li" || tag=="/li")) plain+='\n';
                i=end+1;continue;
            }
        }
        if(suppressed) {++i;continue;}
        if(html && raw[i]=='&') {
            auto end=i+1;
            while(end<raw.size() && end-i<=12 && raw[end]!=';') ++end;
            if(end<raw.size() && raw[end]==';' && end-i<=12) {
                const auto entity=raw.substr(i+1,end-i-1);
                std::string decoded;
                if(entity=="amp") decoded="&";
                else if(entity=="lt") decoded="<";
                else if(entity=="gt") decoded=">";
                else if(entity=="quot") decoded="\"";
                else if(entity=="apos" || entity=="#39") decoded="'";
                else if(entity=="nbsp") decoded=" ";
                if(!decoded.empty()) {plain+=decoded;i=end+1;continue;}
            }
        }
        plain+=raw[i++];
    }
    auto out=clean_text(plain.c_str(),limit,true);
    if(plain.size()>limit && out.size()>=limit-4) {
        const std::string marker=" [TESTO ABBREVIATO]";
        while(out.size()+marker.size()>limit) {
            do {out.pop_back();} while(!out.empty() && (static_cast<unsigned char>(out.back())&0xc0)==0x80);
            if(!out.empty() && static_cast<unsigned char>(out.back())>=0xc0) out.pop_back();
        }
        out+=marker;
    }
    return out;
}

// Calendar arithmetic uses local midnight and mktime, never a fixed 86400s day.
bool date_bounds(int day, std::string& begin, std::string& end) {
    const int year=day/10000, month=day/100%100, date=day%100;
    if(year<2024 || year>9999 || month<1 || month>12 || date<1 || date>31) return false;
    std::tm local{};
    local.tm_year=year-1900; local.tm_mon=month-1; local.tm_mday=date; local.tm_isdst=-1;
    const time_t first=std::mktime(&local);
    if(first==static_cast<time_t>(-1) || local.tm_year!=year-1900 || local.tm_mon!=month-1 || local.tm_mday!=date) return false;
    ++local.tm_mday; local.tm_isdst=-1;
    const time_t next=std::mktime(&local);
    if(next<=first) return false;
    char buffer[24]; std::tm utc{};
    if(!gmtime_r(&first,&utc) || !std::strftime(buffer,sizeof(buffer),"%Y-%m-%dT%H:%M:%SZ",&utc)) return false;
    begin=buffer;
    if(!gmtime_r(&next,&utc) || !std::strftime(buffer,sizeof(buffer),"%Y-%m-%dT%H:%M:%SZ",&utc)) return false;
    end=buffer; return true;
}
inline bool day_bounds(time_t now,std::string& begin,std::string& end) {
    std::tm local{};
    return localtime_r(&now,&local) && date_bounds((local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday,begin,end);
}
struct TokenCache {
    std::string client_id,client_secret,refresh_token,token;
    time_t expires=0;
};
TokenCache token_cache;
bool access_token(const CalendarCredentials& credentials,std::string& token,std::string& error) {
    const time_t now=std::time(nullptr);
    if(token_cache.client_id!=credentials.client_id || token_cache.client_secret!=credentials.client_secret || token_cache.refresh_token!=credentials.refresh_token)
        token_cache=TokenCache{};
    if(!token_cache.token.empty() && now<token_cache.expires) { token=token_cache.token; return true; }
    token_cache=TokenCache{};
    const std::string post="grant_type=refresh_token&client_id="+form_encode(credentials.client_id)+
        "&client_secret="+form_encode(credentials.client_secret)+"&refresh_token="+form_encode(credentials.refresh_token);
    std::string body;
    if(!request("https://oauth2.googleapis.com/token",&post,nullptr,body,error)) return false;
    Json auth(cJSON_ParseWithLength(body.c_str(),body.size()+1),cJSON_Delete);
    const char* access=string_field(auth.get(),"access_token");
    if(!access || !*access || std::strlen(access)>8192) {error="Invalid OAuth response";return false;}
    token=access;
    for(unsigned char c:token) if(c<0x21 || c>0x7e) {error="Invalid OAuth response";return false;}
    const auto* expires=cJSON_GetObjectItemCaseSensitive(auth.get(),"expires_in");
    if(cJSON_IsNumber(expires) && std::isfinite(expires->valuedouble) && expires->valuedouble>60 && expires->valuedouble<=86400) {
        token_cache.client_id=credentials.client_id; token_cache.client_secret=credentials.client_secret;
        token_cache.refresh_token=credentials.refresh_token; token_cache.token=token;
        token_cache.expires=now+static_cast<time_t>(expires->valuedouble)-60;
    }
    return true;
}

bool parse_event(const cJSON* item, Event& event) {
    const auto* start = cJSON_GetObjectItemCaseSensitive(item, "start");
    const auto* end = cJSON_GetObjectItemCaseSensitive(item, "end");
    const char* from = string_field(start, "dateTime");
    const char* until = string_field(end, "dateTime");
    if (!from) {
        from = string_field(start, "date");
        until = string_field(end, "date");
        event.all_day = true;
    }
    if (!from || !until || std::strlen(from) > 64 || std::strlen(until) > 64 ||
        std::strlen(from) < 10 || std::strlen(until) < 10) return false;
    const char* id = string_field(item, "id");
    if (!id || std::strlen(id) > 1024) return false;
    event.id = id;
    event.start = from;
    event.end = until;
    event.title = clean_title(string_field(item, "summary"));
    event.description = clean_detail(string_field(item, "description"),2048,true);
    event.location = clean_detail(string_field(item, "location"),512,false);
    return true;
}
}

bool fetch_day(const CalendarCredentials& credentials, int day_YYYYMMDD, std::vector<Event>& events,
                 std::string& error) {
    error.clear();
    if (credentials.client_id.empty() || credentials.client_secret.empty() ||
        credentials.refresh_token.empty() || credentials.calendar_id.empty() ||
        credentials.client_id.size() > 4096 || credentials.client_secret.size() > 4096 ||
        credentials.refresh_token.size() > 4096 || credentials.calendar_id.size() > 1024) {
        error = "Calendar credentials missing or invalid"; return false;
    }
    std::string begin, end;
    if (!date_bounds(day_YYYYMMDD, begin, end)) { error = "Invalid Calendar date"; return false; }
    std::string token, body;
    if (!access_token(credentials, token, error)) return false;
    bool retried_unauthorized=false;
    const std::string base = "https://www.googleapis.com/calendar/v3/calendars/" +
        form_encode(credentials.calendar_id) +
        "/events?singleEvents=true&orderBy=startTime&timeZone=Europe%2FRome&timeMin=" +
        form_encode(begin) + "&timeMax=" + form_encode(end) +
        "&maxResults=50&fields=" + form_encode("items(id,status,summary,description,location,start,end),nextPageToken");
    std::vector<Event> fetched;
    size_t detail_bytes=0;
    std::string page_token;
    for (unsigned page = 0; page < kPageLimit; ++page) {
        const std::string url = base + (page_token.empty() ? "" : "&pageToken=" + form_encode(page_token));
        int status=0;
        if (!request(url, nullptr, &token, body, error, &status)) {
            if(status!=401 || retried_unauthorized) return false;
            retried_unauthorized=true; token_cache=TokenCache{};
            if(!access_token(credentials,token,error) || !request(url,nullptr,&token,body,error)) return false;
            error.clear();
        }
        Json data(cJSON_ParseWithLength(body.c_str(), body.size() + 1), cJSON_Delete);
        if (!cJSON_IsObject(data.get())) { error = "Invalid Calendar response"; return false; }
        const auto* items = cJSON_GetObjectItemCaseSensitive(data.get(), "items");
        if (items && !cJSON_IsArray(items)) { error = "Invalid Calendar event list"; return false; }
        const cJSON* item = nullptr;
        cJSON_ArrayForEach(item, items) {
            const char* status = string_field(item, "status");
            if (status && std::strcmp(status, "cancelled") == 0) continue;
            Event event;
            if (!parse_event(item, event)) { error = "Invalid Calendar event"; return false; }
            detail_bytes+=event.description.size()+event.location.size();
            if(detail_bytes>24*1024) {error="Calendar event details exceed daily memory limit";return false;}
            if (fetched.size() == kEventLimit) { error = "Calendar exceeds 100 events per day"; return false; }
            fetched.push_back(std::move(event));
        }
        const auto* next = cJSON_GetObjectItemCaseSensitive(data.get(), "nextPageToken");
        if (next && (!cJSON_IsString(next) || std::strlen(next->valuestring) > 4096)) {
            error = "Invalid Calendar pagination"; return false;
        }
        page_token = next ? next->valuestring : "";
        if (page_token.empty()) { events.swap(fetched); return true; }
    }
    error = "Calendar exceeds 10 pages per day";
    return false;
}
bool fetch_today(const CalendarCredentials& credentials,std::vector<Event>& events,std::string& error) {
    const time_t now=std::time(nullptr); std::tm local{};
    if(!localtime_r(&now,&local) || local.tm_year<124) { error="Clock is not synchronized"; return false; }
    return fetch_day(credentials,(local.tm_year+1900)*10000+(local.tm_mon+1)*100+local.tm_mday,events,error);
}
}
