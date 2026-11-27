#pragma once
#include "core.h"
#include "cJSON.h"
#include <cstring>
namespace agenda {
// Shared wire/storage representation. Optional detail fields preserve v0.4 jobs.
inline cJSON* encode_event(const Event& event) {
    auto item=cJSON_CreateObject();
    cJSON_AddStringToObject(item,"id",event.id.c_str());
    cJSON_AddStringToObject(item,"title",event.title.c_str());
    cJSON_AddStringToObject(item,"start",event.start.c_str());
    cJSON_AddStringToObject(item,"end",event.end.c_str());
    cJSON_AddStringToObject(item,"description",event.description.c_str());
    cJSON_AddStringToObject(item,"location",event.location.c_str());
    cJSON_AddBoolToObject(item,"all_day",event.all_day);
    return item;
}
inline bool decode_event(const cJSON* item,Event& event) {
    if(!cJSON_IsObject(item)) return false;
    Event parsed;
    struct Field {const char* name;std::string* value;size_t limit;};
    const Field fields[]={{"id",&parsed.id,1024},{"title",&parsed.title,160},
        {"start",&parsed.start,64},{"end",&parsed.end,64},
        {"description",&parsed.description,2048},{"location",&parsed.location,512}};
    for(const auto& field:fields) {
        const auto value=cJSON_GetObjectItemCaseSensitive(item,field.name);
        if(!value) continue;
        if(!cJSON_IsString(value) || std::strlen(value->valuestring)>field.limit) return false;
        *field.value=value->valuestring;
    }
    parsed.all_day=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item,"all_day"));
    event=std::move(parsed);return true;
}
}
