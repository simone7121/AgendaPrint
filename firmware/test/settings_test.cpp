#include "device_settings.h"
#include <cassert>
#include <iostream>
using namespace agenda;
int main() {
    std::string error;Settings settings;
    cJSON* json=cJSON_Parse(R"({"automatic":true,"dynamic":true,"hour":7,"minute":15,"weekdays":31,"poll_minutes":5,"chunk_delay_ms":5,"end_feed_steps":96})");
    assert(parse_settings(json,settings,error));assert(settings.dynamic&&settings.minute==15);cJSON_Delete(json);
    json=settings_json(settings);cJSON_ReplaceItemInObject(json,"poll_minutes",cJSON_CreateNumber(4));
    Settings saved=settings;assert(!parse_settings(json,settings,error));assert(settings.minute==saved.minute);cJSON_Delete(json);
    json=settings_json(settings);cJSON_ReplaceItemInObject(json,"hour",cJSON_CreateNumber(7.5));assert(!parse_settings(json,settings,error));cJSON_Delete(json);
    json=settings_json(settings);cJSON_ReplaceItemInObject(json,"weekdays",cJSON_CreateNumber(0));assert(!parse_settings(json,settings,error));cJSON_Delete(json);
    NetworkConfig old;old.ssid="Home";old.password="private";NetworkConfig net;
    json=cJSON_Parse(R"({"ssid":"New home","keep_password":true,"dhcp":false,"ip":"192.168.10.50","gateway":"192.168.10.1","netmask":"255.255.255.0","dns":"192.168.10.1"})");
    assert(parse_network(json,old,net,error));assert(net.password=="private"&&!net.dhcp);
    cJSON_ReplaceItemInObject(json,"gateway",cJSON_CreateString("192.168.1.1"));assert(!parse_network(json,old,net,error));cJSON_Delete(json);
    json=cJSON_Parse(R"({"ssid":"Home","password":"newpass","keep_password":false,"dhcp":false,"ip":"192.168.1.0","gateway":"192.168.1.1","netmask":"255.255.255.0","dns":"8.8.8.8"})");
    assert(!parse_network(json,old,net,error));cJSON_ReplaceItemInObject(json,"ip",cJSON_CreateString("192.168.1.12"));
    cJSON_ReplaceItemInObject(json,"netmask",cJSON_CreateString("255.0.255.0"));assert(!parse_network(json,old,net,error));cJSON_Delete(json);
    json=network_json(old);assert(cJSON_GetObjectItem(json,"password")==nullptr);cJSON_Delete(json);
    assert(parse_day("2028-02-29")==20280229);assert(parse_day("2026-02-29")==0);assert(parse_day("2026-13-01")==0);
    assert(day_string(20261127)=="2026-11-27");assert(!valid_day(20260431));
    std::cout<<"Settings, dates and static network validation OK\n";
}
