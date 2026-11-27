#include "device_settings.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace agenda {
namespace {
bool number(const cJSON *root, const char *key, int minimum, int maximum, int &out) {
    auto value = cJSON_GetObjectItemCaseSensitive(root, key);
    if (!cJSON_IsNumber(value) || value->valuedouble != value->valueint ||
        value->valueint < minimum || value->valueint > maximum)
        return false;
    out = value->valueint;
    return true;
}
bool boolean(const cJSON *root, const char *key, bool &out) {
    auto value = cJSON_GetObjectItemCaseSensitive(root, key);
    if (!cJSON_IsBool(value))
        return false;
    out = cJSON_IsTrue(value);
    return true;
}
std::string text(const cJSON *root, const char *key) {
    auto v = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
}
bool ip4(const std::string &text, uint32_t &value) {
    value = 0;
    size_t offset = 0;
    for (int i = 0; i < 4; ++i) {
        unsigned part = 0, digits = 0;
        size_t start = offset;
        while (offset < text.size() && text[offset] >= '0' && text[offset] <= '9') {
            part = part * 10 + text[offset++] - '0';
            if (++digits > 3 || part > 255)
                return false;
        }
        if (!digits || (digits > 1 && text[start] == '0'))
            return false;
        value = (value << 8) | part;
        if (i < 3) {
            if (offset >= text.size() || text[offset++] != '.')
                return false;
        }
    }
    return offset == text.size();
}
bool host_ip(uint32_t ip) {
    auto first = ip >> 24;
    return first > 0 && first < 224 && first != 127 && ip != 0xffffffff;
}
} // namespace
bool parse_settings(const cJSON *root, Settings &out, std::string &error) {
    Settings s;
    if (!cJSON_IsObject(root) || !boolean(root, "automatic", s.automatic) ||
        !boolean(root, "dynamic", s.dynamic) || !number(root, "hour", 0, 23, s.hour) ||
        !number(root, "minute", 0, 59, s.minute) || !number(root, "weekdays", 0, 127, s.weekdays) ||
        !number(root, "poll_minutes", 5, 60, s.poll_minutes) ||
        !number(root, "chunk_delay_ms", 1, 100, s.chunk_delay_ms) ||
        !number(root, "end_feed_steps", 0, 2000, s.end_feed_steps) ||
        (s.automatic && s.weekdays == 0)) {
        error = "Impostazioni non valide: controllare orario, giorni e intervalli";
        return false;
    }
    out = s;
    error.clear();
    return true;
}
cJSON *settings_json(const Settings &s) {
    auto root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "automatic", s.automatic);
    cJSON_AddBoolToObject(root, "dynamic", s.dynamic);
    cJSON_AddNumberToObject(root, "hour", s.hour);
    cJSON_AddNumberToObject(root, "minute", s.minute);
    cJSON_AddNumberToObject(root, "weekdays", s.weekdays);
    cJSON_AddNumberToObject(root, "poll_minutes", s.poll_minutes);
    cJSON_AddNumberToObject(root, "chunk_delay_ms", s.chunk_delay_ms);
    cJSON_AddNumberToObject(root, "end_feed_steps", s.end_feed_steps);
    return root;
}
bool parse_network(const cJSON *root, const NetworkConfig &old, NetworkConfig &out,
                   std::string &error) {
    NetworkConfig n = old;
    bool keep = true;
    if (!cJSON_IsObject(root) || !boolean(root, "dhcp", n.dhcp) ||
        !boolean(root, "keep_password", keep)) {
        error = "Configurazione di rete non valida";
        return false;
    }
    n.ssid = text(root, "ssid");
    if (!keep)
        n.password = text(root, "password");
    if (n.ssid.empty() || n.ssid.size() > 32 || n.password.size() > 63) {
        error = "Nome rete o password Wi-Fi non validi";
        return false;
    }
    for (unsigned char c : n.ssid)
        if (c < 32 || c == 127) {
            error = "Nome rete non valido";
            return false;
        }
    n.ip = text(root, "ip");
    n.gateway = text(root, "gateway");
    n.netmask = text(root, "netmask");
    n.dns = text(root, "dns");
    if (!n.dhcp) {
        uint32_t ip = 0, gw = 0, mask = 0, dns = 0;
        if (!ip4(n.ip, ip) || !ip4(n.gateway, gw) || !ip4(n.netmask, mask) || !ip4(n.dns, dns) ||
            !host_ip(ip) || !host_ip(gw) || !host_ip(dns)) {
            error = "Inserire indirizzi IPv4 validi";
            return false;
        }
        uint32_t host = ~mask;
        if (mask == 0 || host < 3 || (host & (host + 1)) != 0 || (ip & host) == 0 ||
            (ip & host) == host || (gw & host) == 0 || (gw & host) == host ||
            (gw & mask) != (ip & mask) || ip == gw) {
            error = "IP, gateway e maschera non sono compatibili";
            return false;
        }
    }
    out = n;
    error.clear();
    return true;
}
cJSON *network_json(const NetworkConfig &n, bool secrets) {
    auto root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "ssid", n.ssid.c_str());
    cJSON_AddBoolToObject(root, "dhcp", n.dhcp);
    cJSON_AddStringToObject(root, "ip", n.ip.c_str());
    cJSON_AddStringToObject(root, "gateway", n.gateway.c_str());
    cJSON_AddStringToObject(root, "netmask", n.netmask.c_str());
    cJSON_AddStringToObject(root, "dns", n.dns.c_str());
    if (secrets) {
        cJSON_AddStringToObject(root, "password", n.password.c_str());
        cJSON_AddBoolToObject(root, "keep_password", false);
    }
    return root;
}
bool valid_day(int day) {
    int year = day / 10000, month = day / 100 % 100, date = day % 100;
    if (year < 2000 || year > 2099 || month < 1 || month > 12 || date < 1)
        return false;
    const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maximum = lengths[month - 1];
    if (month == 2 && year % 4 == 0)
        ++maximum;
    return date <= maximum;
}
std::string day_string(int day) {
    if (!valid_day(day))
        return "";
    char out[32];
    snprintf(out, sizeof(out), "%04d-%02d-%02d", day / 10000, day / 100 % 100, day % 100);
    return out;
}
int parse_day(const std::string &text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
        return 0;
    int result = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (i == 4 || i == 7)
            continue;
        if (text[i] < '0' || text[i] > '9')
            return 0;
        result = result * 10 + text[i] - '0';
    }
    return valid_day(result) ? result : 0;
}
} // namespace agenda
