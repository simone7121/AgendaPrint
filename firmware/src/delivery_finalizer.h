#pragma once
#include "spool.h"
namespace agenda {
// Remember a physical send outcome until its queue transition is durable.
// This object performs persistence only. Callers must flush a pending outcome
// before attempting another send. Across reboot, SpoolStore's at-least-once
// Sending recovery remains authoritative; this RAM intent cannot survive reset.
class DeliveryFinalizer {
public:
    enum class Outcome { Sent,Retry,Cancelled };
    bool settle(SpoolStore& store,uint32_t id,Outcome outcome,uint64_t now,std::string& error);
    bool flush(SpoolStore& store,std::string& error);
    bool pending() const {return pending_;}
private:
    bool pending_=false;
    uint32_t id_=0;
    Outcome outcome_=Outcome::Retry;
    uint64_t now_=0;
};
}
