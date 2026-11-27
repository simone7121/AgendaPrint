#include "delivery_finalizer.h"
namespace agenda {
bool DeliveryFinalizer::settle(SpoolStore& store,uint32_t id,Outcome outcome,uint64_t now,std::string& error) {
    if(pending_) {
        error="Previous delivery outcome awaits persistence";
        return false;
    }
    // Save the original outcome and retry timestamp before any disk operation.
    // Repeated metadata failures must neither resend Sent nor postpone Retry.
    id_=id;
    outcome_=outcome;
    now_=now;
    pending_=true;
    return flush(store,error);
}
bool DeliveryFinalizer::flush(SpoolStore& store,std::string& error) {
    if(!pending_) {
        error.clear();
        return true;
    }
    bool saved=false;
    switch(outcome_) {
        case Outcome::Sent: saved=store.complete(id_,error);break;
        case Outcome::Retry: saved=store.retry(id_,now_,error);break;
        case Outcome::Cancelled: saved=store.remove(id_,error);break;
    }
    if(saved)pending_=false;
    return saved;
}
}
