#include "spool.h"
#include "cJSON.h"
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sys/stat.h>
#include <dirent.h>
#include <set>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif
#ifndef AGENDAPRINT_HOST
#include "esp_spiffs.h"
#include "esp_partition.h"
#endif
namespace agenda {
namespace {
constexpr size_t max_payload=48*1024,max_index=64*1024,max_jobs=16;
uint32_t crc(const std::string& s){uint32_t v=~0U;for(unsigned char c:s){v^=c;for(int i=0;i<8;i++)v=(v>>1)^(0xedb88320U& (0U-(v&1U)));}return ~v;}
bool read_file(const std::string& path,std::string& data,size_t limit){
    FILE* f=std::fopen(path.c_str(),"rb");if(!f)return false;
    data.clear();char buffer[512];size_t n;
    while((n=std::fread(buffer,1,sizeof(buffer),f))){if(n>limit-data.size()){std::fclose(f);return false;}data.append(buffer,n);}
    bool ok=!std::ferror(f);std::fclose(f);return ok;
}
bool write_file(const std::string& path,const std::string& data){
    FILE* f=std::fopen(path.c_str(),"wb");if(!f)return false;
    bool ok=std::fwrite(data.data(),1,data.size(),f)==data.size()&&std::fflush(f)==0;
#if defined(_WIN32)
    #if defined(__MINGW32__)
    if(ok)ok=_commit(f->_file)==0;
#else
    if(ok)ok=_commit(_fileno(f))==0;
#endif
#else
    if(ok)ok=fsync(fileno(f))==0;
#endif
    if(std::fclose(f)!=0)ok=false;
    return ok;
}
std::string json_text(cJSON* value){char* p=cJSON_PrintUnformatted(value);if(!p)return {};std::string s=p;cJSON_free(p);return s;}
struct Json {cJSON* p; explicit Json(cJSON* v):p(v){} ~Json(){cJSON_Delete(p);} };
cJSON* item(cJSON* p,const char* k){return cJSON_GetObjectItemCaseSensitive(p,k);}
bool number(cJSON* p,const char* k,double max,double& out){auto v=item(p,k);if(!cJSON_IsNumber(v)||!std::isfinite(v->valuedouble)||v->valuedouble<0||v->valuedouble>max||std::floor(v->valuedouble)!=v->valuedouble)return false;out=v->valuedouble;return true;}
bool string(cJSON* p,const char* k,size_t max,std::string& out){auto v=item(p,k);if(!cJSON_IsString(v)||!v->valuestring||std::strlen(v->valuestring)>max)return false;out=v->valuestring;return true;}
struct State {uint64_t generation=0;uint32_t next=1;std::string observer;std::vector<PendingJob> jobs;};
bool decode_state(const std::string& raw,State& out){
    Json wrapper(cJSON_ParseWithLengthOpts(raw.c_str(),raw.size()+1,nullptr,true)); if(!wrapper.p)return false;
    std::string body;double checksum;
    if(!string(wrapper.p,"body",max_index,body)||!number(wrapper.p,"crc",UINT32_MAX,checksum)||crc(body)!=static_cast<uint32_t>(checksum))return false;
    Json root(cJSON_ParseWithLengthOpts(body.c_str(),body.size()+1,nullptr,true));if(!root.p)return false;
    double v;if(!number(root.p,"version",1,v)||v!=1||!number(root.p,"generation",9007199254740991.0,v)||v<1)return false;out.generation=static_cast<uint64_t>(v);
    if(!number(root.p,"next",UINT32_MAX,v)||v<1)return false;
    out.next=static_cast<uint32_t>(v);
    if(!string(root.p,"observer",16*1024,out.observer))return false;
    auto jobs=item(root.p,"jobs");if(!cJSON_IsArray(jobs)||cJSON_GetArraySize(jobs)>static_cast<int>(max_jobs))return false;
    cJSON* node=nullptr;cJSON_ArrayForEach(node,jobs){
        PendingJob j;if(!number(node,"id",UINT32_MAX,v)||v<1||v>=out.next)return false;j.id=static_cast<uint32_t>(v);
        if(!number(node,"source",3,v))return false;
        j.source=static_cast<Source>(static_cast<int>(v));
        if(!number(node,"day",INT32_MAX,v))return false;
        j.day=static_cast<int>(v);
        if(!number(node,"attempts",UINT32_MAX,v))return false;
        j.attempts=static_cast<uint32_t>(v);
        if(!number(node,"payload_crc",UINT32_MAX,v))return false;
        j.payload_crc=static_cast<uint32_t>(v);
        if(!number(node,"payload_size",max_payload,v))return false;
        j.payload_size=static_cast<uint32_t>(v);
        auto sending=item(node,"sending");if(!cJSON_IsBool(sending))return false;j.sending=cJSON_IsTrue(sending);
        if(!string(node,"label",256,j.label)||!string(node,"key",128,j.key))return false;
        for(const auto& prior:out.jobs)if(prior.id==j.id||(!j.key.empty()&&prior.key==j.key))return false;
        out.jobs.push_back(j);
    }return true;
}
std::string encode_state(const std::vector<PendingJob>& jobs,uint32_t next,uint64_t generation,const std::string& observer){
    Json root(cJSON_CreateObject());cJSON_AddNumberToObject(root.p,"version",1);cJSON_AddNumberToObject(root.p,"generation",static_cast<double>(generation));cJSON_AddNumberToObject(root.p,"next",next);cJSON_AddStringToObject(root.p,"observer",observer.c_str());
    auto list=cJSON_AddArrayToObject(root.p,"jobs");for(const auto& j:jobs){auto n=cJSON_CreateObject();cJSON_AddNumberToObject(n,"id",j.id);cJSON_AddNumberToObject(n,"source",static_cast<int>(j.source));cJSON_AddNumberToObject(n,"day",j.day);cJSON_AddNumberToObject(n,"attempts",j.attempts);cJSON_AddNumberToObject(n,"payload_crc",j.payload_crc);cJSON_AddNumberToObject(n,"payload_size",j.payload_size);cJSON_AddBoolToObject(n,"sending",j.sending);cJSON_AddStringToObject(n,"label",j.label.c_str());cJSON_AddStringToObject(n,"key",j.key.c_str());cJSON_AddItemToArray(list,n);}
    std::string body=json_text(root.p);Json wrap(cJSON_CreateObject());cJSON_AddStringToObject(wrap.p,"body",body.c_str());cJSON_AddNumberToObject(wrap.p,"crc",crc(body));return json_text(wrap.p);
}
}
SpoolStore::SpoolStore(std::string base):base_(std::move(base)){}
std::string SpoolStore::path(uint32_t id) const{return base_+"/job-"+std::to_string(id)+".json";}
bool SpoolStore::init(std::string& error){
    ready_=false;error.clear();
#ifndef AGENDAPRINT_HOST
    esp_vfs_spiffs_conf_t config={};config.base_path=base_.c_str();config.partition_label="spool";config.max_files=5;config.format_if_mount_failed=false;
    esp_err_t mount=esp_vfs_spiffs_register(&config);
    if(mount!=ESP_OK){
        const esp_partition_t* p=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spool");
        uint8_t bytes[256];bool blank=p!=nullptr;
        // Verify the entire partition; an erased first sector alone is not proof
        // of a new filesystem. Never format a damaged previously used spool.
        for(size_t offset=0;blank&&offset<p->size;offset+=sizeof(bytes)){
            size_t n=std::min<size_t>(sizeof(bytes),p->size-offset);
            if(esp_partition_read(p,offset,bytes,n)!=ESP_OK){blank=false;break;}
            for(size_t i=0;i<n;i++)if(bytes[i]!=0xff){blank=false;break;}
        }
        if(!blank||esp_spiffs_format("spool")!=ESP_OK||esp_vfs_spiffs_register(&config)!=ESP_OK){error="Spool filesystem unavailable; pending data preserved";return false;}
    }
#endif
    State chosen;int found=-1;bool any=false;
    for(int i=0;i<2;i++){
        std::string p=base_+"/index"+std::to_string(i)+".json",raw;struct stat info={};
        if(stat(p.c_str(),&info)==0)any=true;
        State candidate;if(read_file(p,raw,max_index)&&decode_state(raw,candidate)&&(found<0||candidate.generation>chosen.generation)){chosen=std::move(candidate);found=i;}
    }
    if(found<0&&any){error="Spool index corrupt; pending data preserved";return false;}
    if(found>=0){
        for(auto& j:chosen.jobs){std::string payload;if(!read_file(path(j.id),payload,max_payload)||payload.size()!=j.payload_size||crc(payload)!=j.payload_crc){error="Pending snapshot unavailable";return false;}j.sending=false;j.next_attempt=0;}
        jobs_=std::move(chosen.jobs);observer_=std::move(chosen.observer);next_id_=chosen.next;generation_=chosen.generation;slot_=found;
    }else{jobs_.clear();observer_.clear();next_id_=1;generation_=0;slot_=-1;}
    ready_=true;if(found<0&&!commit(jobs_,next_id_,observer_,error)){ready_=false;return false;}return true;
}
bool SpoolStore::commit(const std::vector<PendingJob>& jobs,uint32_t next,const std::string& observer,std::string& error){
    if(!ready_){error="Spool not initialized";return false;}
    auto raw=encode_state(jobs,next,generation_+1,observer);
    if(raw.empty()||raw.size()>max_index){error="Spool index too large";return false;}
    int target=slot_==0?1:0;std::string file=base_+"/index"+std::to_string(target)+".json",check;State verified;
    if(!write_file(file,raw)||!read_file(file,check,max_index)||check!=raw||!decode_state(check,verified)){error="Cannot persist spool index";return false;}
    jobs_=jobs;next_id_=next;observer_=observer;generation_++;slot_=target;collect_snapshots();error.clear();return true;
}
void SpoolStore::collect_snapshots() const {
    // Both durable checkpoints are recovery candidates. A completed snapshot
    // remains necessary until the older checkpoint has also dropped its id.
    // An interrupted checkpoint recovery may repeat A, but must not strand B.
    std::set<uint32_t> retained;
    for(const auto& j:jobs_) retained.insert(j.id);
    for(int i=0;i<2;i++) {
        State state;std::string raw;
        if(read_file(base_+"/index"+std::to_string(i)+".json",raw,max_index)&&decode_state(raw,state))
            for(const auto& j:state.jobs) retained.insert(j.id);
    }
    DIR* directory=opendir(base_.c_str());
    if(!directory)return; // Cleanup is optional; never undo a durable commit.
    std::vector<std::string> obsolete;
    while(auto* entry=readdir(directory)) {
        std::string name=entry->d_name;
        if(name.compare(0,4,"job-")!=0)continue;
        size_t end=4;
        while(end<name.size()&&name[end]>='0'&&name[end]<='9')end++;
        if(end==4||end-4>10)continue;
        const auto suffix=name.substr(end);
        if(suffix!=".json"&&suffix!=".json.tmp")continue;
        const auto digits=name.substr(4,end-4);
        const auto id=std::strtoull(digits.c_str(),nullptr,10);
        if(id==0||id>UINT32_MAX)continue;
        if(suffix==".json.tmp"||!retained.count(static_cast<uint32_t>(id)))
            obsolete.push_back(base_+"/"+name);
    }
    closedir(directory);
    for(const auto& file:obsolete)std::remove(file.c_str());
}
bool SpoolStore::enqueue(Source source,int day,const std::string& label,const std::string& payload,const std::string& key,uint32_t& id,std::string& error){
    if(!ready_){error="Spool not initialized";return false;}
    if(!key.empty())for(const auto& j:jobs_)if(j.key==key){id=j.id;error.clear();return true;}
    if(jobs_.size()>=max_jobs||payload.size()>max_payload||label.size()>256||key.size()>128||day<0||next_id_==UINT32_MAX||static_cast<unsigned>(source)>3){error="Spool capacity or input limit exceeded";return false;}
    auto temporary=path(next_id_)+".tmp",destination=path(next_id_);std::string check;
    if(!write_file(temporary,payload)||!read_file(temporary,check,max_payload)||check!=payload){std::remove(temporary.c_str());error="Cannot persist print snapshot";return false;}
    // id is not referenced by the current durable index: any stale orphan can
    // be replaced safely, including Windows' non-overwriting rename behavior.
    std::remove(destination.c_str());
    if(std::rename(temporary.c_str(),destination.c_str())!=0){error="Cannot publish print snapshot";return false;}
    PendingJob j;j.id=next_id_;j.source=source;j.day=day;j.label=label;j.key=key;j.payload_size=static_cast<uint32_t>(payload.size());j.payload_crc=crc(payload);auto proposed=jobs_;proposed.push_back(j);
    if(!commit(proposed,next_id_+1,observer_,error))return false;
    id=j.id;return true;
}
const PendingJob* SpoolStore::front_due(uint64_t now) const{
    if(!ready_||jobs_.empty()||jobs_[0].sending||jobs_[0].next_attempt>now)return nullptr;
    return &jobs_[0];
}
bool SpoolStore::start(uint32_t id,std::string& error){auto next=jobs_;for(auto& j:next)if(j.id==id){if(j.sending){error="Job already sending";return false;}j.sending=true;if(j.attempts<UINT32_MAX)j.attempts++;return commit(next,next_id_,observer_,error);}error="Unknown job";return false;}
bool SpoolStore::retry(uint32_t id,uint64_t now,std::string& error){auto next=jobs_;for(auto& j:next)if(j.id==id){j.sending=false;j.next_attempt=now>UINT64_MAX-30?UINT64_MAX:now+30;return commit(next,next_id_,observer_,error);}error="Unknown job";return false;}
bool SpoolStore::retry_now(uint32_t id,std::string& error){auto next=jobs_;for(auto& j:next)if(j.id==id){j.sending=false;j.next_attempt=0;return commit(next,next_id_,observer_,error);}error="Unknown job";return false;}
bool SpoolStore::remove(uint32_t id,std::string& error){auto next=jobs_;auto p=std::find_if(next.begin(),next.end(),[id](const PendingJob& j){return j.id==id;});if(p==next.end()){error="Unknown job";return false;}next.erase(p);return commit(next,next_id_,observer_,error);}
bool SpoolStore::complete(uint32_t id,std::string& error){return remove(id,error);}
bool SpoolStore::snapshot(uint32_t id,std::string& payload,std::string& error) const{for(const auto& j:jobs_)if(j.id==id){if(read_file(path(id),payload,max_payload)&&payload.size()==j.payload_size&&crc(payload)==j.payload_crc){error.clear();return true;}error="Pending snapshot unavailable";return false;}error="Unknown job";return false;}
bool SpoolStore::save_observer(const std::string& state,std::string& error){if(state.size()>16*1024){error="Observer state too large";return false;}return commit(jobs_,next_id_,state,error);}
}
