#include "spool.h"
#include "observer.h"
#include "delivery_finalizer.h"
#include <cassert>
#include <cstdio>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#endif
#include <fstream>
using namespace agenda;
int main(int argc,char** argv) {
    assert(argc==2); std::string path=argv[1],err,payload; uint32_t id=0,id2=0;

    SpoolStore s(path); assert(s.init(err));
    assert(s.enqueue(Source::Manual,20261127,"today","[]","",id,err));
    assert(s.start(id,err)); assert(s.jobs()[0].attempts==1);
    SpoolStore recovered(path); assert(recovered.init(err));
    assert(!recovered.jobs()[0].sending); assert(recovered.snapshot(id,payload,err)&&payload=="[]");
    assert(recovered.retry(id,100,err)); assert(!recovered.front_due(129)); assert(recovered.front_due(130));
    for(int i=0;i<300;i++){ assert(recovered.start(id,err)); assert(recovered.retry(id,200+i*30,err)); }
    assert(recovered.jobs().size()==1); // no expiry or retry limit
    assert(recovered.enqueue(Source::Dynamic,20261127,"new","[{}]","event-key",id2,err));
    uint32_t duplicate=0; assert(recovered.enqueue(Source::Dynamic,20261127,"new","[{}]","event-key",duplicate,err)); assert(duplicate==id2&&recovered.jobs().size()==2);
    assert(recovered.save_observer("{\"day\":20261127}",err));
    assert(recovered.complete(id,err));
    SpoolStore again(path); assert(again.init(err)); assert(again.jobs().size()==1&&again.jobs()[0].id==id2); assert(again.observer_state()=="{\"day\":20261127}");
    assert(!again.enqueue(Source::Test,1,"huge",std::string(49153,'x'),"",id,err));
    for(int i=0;i<15;i++) assert(again.enqueue(Source::Test,1,"fill","[]","",id,err));
    assert(!again.enqueue(Source::Test,1,"overflow","[]","",id,err));
    // Failed metadata commit must leave RAM and previous durable queue intact.
    assert(std::rename(path.c_str(),(path+"-hidden").c_str())==0); assert(!again.remove(id2,err)); assert(again.jobs().size()==16);
    assert(std::rename((path+"-hidden").c_str(),path.c_str())==0); SpoolStore intact(path); assert(intact.init(err)); assert(intact.jobs().size()==16);
    SpoolStore damaged(path+"-corrupt"); assert(damaged.init(err));
    uint32_t damaged_id=0; assert(damaged.enqueue(Source::Manual,1,"test","[]","",damaged_id,err));
    {std::ofstream f(path+"-corrupt/job-"+std::to_string(damaged_id)+".json");f<<"{}";}
    assert(!damaged.snapshot(damaged_id,payload,err));
    SpoolStore damaged_boot(path+"-corrupt"); assert(!damaged_boot.init(err));
    {std::ofstream f(path+"-corrupt/index0.json");f<<"garbage";}
    {std::ofstream f(path+"-corrupt/index1.json");f<<"garbage";}
    assert(!damaged_boot.init(err));
    // A torn inactive index retains the preceding complete generation.
    SpoolStore older(path+"-recovery"); assert(older.init(err));
    uint32_t older_id=0;assert(older.enqueue(Source::Manual,1,"saved","[]","",older_id,err));
    assert(older.start(older_id,err));
    {std::ofstream f(path+"-recovery/index0.json"); f<<"torn";}
    SpoolStore fallback(path+"-recovery");assert(fallback.init(err));assert(fallback.jobs().size()==1&&fallback.jobs()[0].id==older_id);
    // Once both valid generations say removed, reboot cannot resurrect it.
    assert(fallback.complete(older_id,err));assert(fallback.save_observer("done",err));
    SpoolStore empty(path+"-recovery");assert(empty.init(err));assert(empty.jobs().empty());
    // Completing A must retain the snapshot still needed by the fallback
    // checkpoint. Damage to the latest index must not strand pending B.
    const auto retained_path=path+"-retained";
    SpoolStore retained(retained_path);assert(retained.init(err));
    uint32_t retained_a=0,retained_b=0;
    assert(retained.enqueue(Source::Manual,1,"A","[1]","",retained_a,err));
    assert(retained.enqueue(Source::Manual,1,"B","[2]","",retained_b,err));
    assert(retained.complete(retained_a,err));
    // Generations: init index0, A index1, B index0, complete A index1.
    {std::ofstream f(retained_path+"/index1.json");f<<"torn completion";}
    SpoolStore restored(retained_path);assert(restored.init(err));
    assert(restored.snapshot(retained_b,payload,err)&&payload=="[2]");
    assert(restored.snapshot(retained_a,payload,err)&&payload=="[1]");
    assert(restored.complete(retained_a,err));
    assert(restored.save_observer("advance",err));
    // Once neither surviving checkpoint refers to A, reclaim its storage.
    {std::ifstream f(retained_path+"/job-"+std::to_string(retained_a)+".json");assert(!f.good());}
    // Physical outcomes survive transient index persistence failures in RAM.
    // Flushing changes metadata only: it does not need another print attempt.
    const auto finalizer_path=path+"-finalizer";
    SpoolStore deliveries(finalizer_path);assert(deliveries.init(err));
    DeliveryFinalizer finalizer;
    for(auto outcome:{DeliveryFinalizer::Outcome::Sent,DeliveryFinalizer::Outcome::Retry,DeliveryFinalizer::Outcome::Cancelled}) {
        uint32_t delivery_id=0;
        assert(deliveries.enqueue(Source::Manual,1,"deliver","[]","",delivery_id,err));
        assert(deliveries.start(delivery_id,err));
        assert(std::rename(finalizer_path.c_str(),(finalizer_path+"-hidden").c_str())==0);
        assert(!finalizer.settle(deliveries,delivery_id,outcome,100,err));
        assert(finalizer.pending());assert(deliveries.jobs()[0].sending);
        assert(!finalizer.flush(deliveries,err));assert(finalizer.pending());
        // A second outcome cannot overwrite the first unresolved one.
        assert(!finalizer.settle(deliveries,delivery_id,DeliveryFinalizer::Outcome::Cancelled,999,err));
        assert(std::rename((finalizer_path+"-hidden").c_str(),finalizer_path.c_str())==0);
        assert(finalizer.flush(deliveries,err));assert(!finalizer.pending());
        if(outcome==DeliveryFinalizer::Outcome::Retry) {
            assert(deliveries.jobs().size()==1&&!deliveries.jobs()[0].sending);
            assert(deliveries.jobs()[0].attempts==1); // persistence retry never sends
            assert(!deliveries.front_due(129));assert(deliveries.front_due(130));
            assert(deliveries.remove(delivery_id,err));
        } else assert(deliveries.jobs().empty());
        assert(finalizer.flush(deliveries,err));assert(!finalizer.pending());
        SpoolStore reboot(finalizer_path);assert(reboot.init(err));assert(reboot.jobs().empty());
    }
    EventObserver o; Event a{"a","One","08:00","09:00",false,{},{}}, b{"b","Two","10:00","11:00",false,{},{}};
    assert(o.observe(1,{a},true).empty()); assert(o.observe(1,{a,b},true).size()==1);
    assert(o.observe(1,{a,b},true).size()==1); // only durable enqueue acknowledges
    o.acknowledge(b); assert(o.observe(1,{a,b},true).empty());
    a.title="edited"; assert(o.observe(1,{a,b},true).empty());
    assert(o.observe(2,{a,b},true).empty()); assert(o.observe(2,{},false).empty()); assert(o.observe(2,{a,b},true).empty());
}
