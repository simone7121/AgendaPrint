#include "observer.h"
#include <cstdio>
namespace agenda {
std::string EventObserver::key(const Event& e) {
    // Calendar ids remain stable when titles/times change. Missing ids use a
    // content identity; this fallback cannot distinguish edits from new events.
    std::string identity=e.id.empty()?e.start+"\n"+e.end+"\n"+e.title:e.id;
    uint64_t hash=14695981039346656037ULL;
    for(unsigned char c:identity){hash^=c;hash*=1099511628211ULL;}
    std::string hex(16,'0'); for(int i=15;i>=0;i--){hex[i]="0123456789abcdef"[hash&15];hash>>=4;} return hex;
}
void EventObserver::acknowledge(const Event& event){ if(seen.size()<256) seen.insert(key(event)); }
std::vector<Event> EventObserver::observe(int today,const std::vector<Event>& events,bool active){
    std::vector<Event> result;
    if(!initialized||day!=today||!active||!enabled){
        if(!initialized||day!=today) seen.clear();
        day=today; initialized=true; enabled=active;
        for(const auto& e:events) acknowledge(e);
        return result;
    }
    std::set<std::string> emitted;
    for(const auto& e:events){auto k=key(e);if(!seen.count(k)&&emitted.insert(k).second) result.push_back(e);}
    return result;
}
}
