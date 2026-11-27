#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace agenda {
enum class Source { Manual,Daily,Dynamic,Test };
struct PendingJob {
    uint32_t id=0;
    Source source=Source::Manual;
    int day=0;
    std::string label,key;
    bool sending=false;
    uint32_t attempts=0;
    uint32_t payload_crc=0,payload_size=0;
    uint64_t next_attempt=0;
};
// Caller serializes access. Payloads remain on disk except for the active job.
// Interrupted sends recover pending: whole-job retries provide at-least-once
// delivery, and may duplicate paper after an ambiguous disconnect/power loss.
class SpoolStore {
public:
    explicit SpoolStore(std::string base="/spool");
    bool init(std::string& error);
    bool enqueue(Source source,int day,const std::string& label,const std::string& payload,const std::string& key,uint32_t& id,std::string& error);
    bool start(uint32_t id,std::string& error);
    bool complete(uint32_t id,std::string& error);
    bool remove(uint32_t id,std::string& error);
    bool retry(uint32_t id,uint64_t now,std::string& error);
    bool retry_now(uint32_t id,std::string& error);
    bool snapshot(uint32_t id,std::string& payload,std::string& error) const;
    bool save_observer(const std::string& state,std::string& error);
    const std::vector<PendingJob>& jobs() const {return jobs_;}
    const PendingJob* front_due(uint64_t now) const;
    const std::string& observer_state() const {return observer_;}
private:
    std::string base_,observer_;
    std::vector<PendingJob> jobs_;
    uint32_t next_id_=1;
    uint64_t generation_=0;
    int slot_=-1;
    bool ready_=false;
    std::string path(uint32_t id) const;
    void collect_snapshots() const;
    bool commit(const std::vector<PendingJob>& jobs,uint32_t next,const std::string& observer,std::string& error);
};
}
