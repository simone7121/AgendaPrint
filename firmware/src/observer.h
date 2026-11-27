#pragma once
#include "core.h"
#include <set>
namespace agenda {
// Pure observation: callers acknowledge only after the snapshot is durable.
class EventObserver {
public:
    int day=0;
    bool initialized=false,enabled=false;
    std::set<std::string> seen;
    static std::string key(const Event& event);
    std::vector<Event> observe(int today,const std::vector<Event>& events,bool active);
    void acknowledge(const Event& event);
};
}
