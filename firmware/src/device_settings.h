#pragma once
#include <string>
#include "cJSON.h"
namespace agenda {
struct Settings {
    bool automatic=true,dynamic=false;
    int hour=7,minute=0,weekdays=127,poll_minutes=5,chunk_delay_ms=5,end_feed_steps=96;
};
struct NetworkConfig {
    std::string ssid,password,ip,gateway,netmask="255.255.255.0",dns;
    bool dhcp=true;
};
bool parse_settings(const cJSON* json,Settings& result,std::string& error);
cJSON* settings_json(const Settings& value);
bool parse_network(const cJSON* json,const NetworkConfig& old,NetworkConfig& result,std::string& error);
cJSON* network_json(const NetworkConfig& value,bool secrets=false);
bool valid_day(int day);
std::string day_string(int day);
int parse_day(const std::string& day);
}
