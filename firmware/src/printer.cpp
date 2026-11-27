#include "printer.h"
#include "printer_target.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cstdio>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
namespace printer {
static EventGroupHandle_t events;
static SemaphoreHandle_t text_mutex;
static constexpr EventBits_t READY=1, FW=2, STATE=4, SYNC=8, READ=16;
static std::atomic<bool> stopping{false};
static std::atomic<uint16_t> conn{BLE_HS_CONN_HANDLE_NONE},tx{0},rx{0};
static std::atomic<unsigned> writes{0},notices{0},decoded{0},last_rx_handle{0};
static std::atomic<int> last_error{0};
static uint16_t rx_end=0,svc_start=0,svc_end=0;
static uint8_t own_addr_type=0;
static std::string fw, state,read_result,control_tx;
static agenda::Bytes buffer;
static int gap_event(ble_gap_event*,void*);
static void fail() { if(conn!=BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(conn,BLE_ERR_REM_USER_CONN_TERM); }
void disconnect() {fail();}
bool ready() {return events && (xEventGroupGetBits(events)&READY);}
std::string firmware() {xSemaphoreTake(text_mutex,portMAX_DELAY);auto s=fw;xSemaphoreGive(text_mutex);return s;}
std::string raw_state() {xSemaphoreTake(text_mutex,portMAX_DELAY);auto s=state;xSemaphoreGive(text_mutex);return s;}
std::string diagnostics() {
    char text[180];snprintf(text,sizeof(text),"conn=%u tx=%u rx=%u writes=%u notifications=%u decoded=%u last_rx_handle=%u rc=%d",unsigned(conn.load()),unsigned(tx.load()),unsigned(rx.load()),writes.load(),notices.load(),decoded.load(),last_rx_handle.load(),last_error.load());
    xSemaphoreTake(text_mutex,portMAX_DELAY);std::string out=std::string(text)+" control_tx="+control_tx+" "+read_result;xSemaphoreGive(text_mutex);return out;
}
static void received(const uint8_t* bytes,size_t size) {
    buffer.insert(buffer.end(),bytes,bytes+size);
    while(buffer.size()>=2) {
        if(buffer[0]!=0x51 || buffer[1]!=0x78) {buffer.erase(buffer.begin());continue;}
        if(buffer.size()<6) break;
        size_t count=buffer[4]+256*buffer[5]+8;
        if(count>1032 || buffer[3]>1) {buffer.erase(buffer.begin());continue;}
        if(buffer.size()<count) break;
        agenda::Bytes raw(buffer.begin(),buffer.begin()+count);agenda::Frame frame;
        if(!agenda::decode(raw,frame)) {buffer.erase(buffer.begin());continue;}
        ++decoded;
        buffer.erase(buffer.begin(),buffer.begin()+count);
        if(frame.direction!=1) continue;
        xSemaphoreTake(text_mutex,portMAX_DELAY);
        if(frame.opcode==0xa8) {
            fw.clear();bool started=false;
            for(auto c:frame.payload) {if(c>='0'&&c<='9') started=true;if(started && ((c>='0'&&c<='9')||c=='.')) fw+=c;else if(started) break;}
            xEventGroupSetBits(events,FW);
        } else if(frame.opcode==0xa3) {
            state.clear();char hex[4];
            for(auto c:frame.payload) {snprintf(hex,sizeof(hex),"%02X ",c);state+=hex;}
            xEventGroupSetBits(events,STATE);
        }
        xSemaphoreGive(text_mutex);
    }
    if(buffer.size()>1032) buffer.clear();
}
static int subscribed(uint16_t,const ble_gatt_error* error,ble_gatt_attr*,void*) {
    if(error->status==0) xEventGroupSetBits(events,READY);else fail();return 0;
}
static int descriptor(uint16_t handle,const ble_gatt_error* error,uint16_t,const ble_gatt_dsc* dsc,void*) {
    if(error->status==0 && ble_uuid_u16(&dsc->uuid.u)==0x2902) {
        const uint8_t value[]={1,0};
        if(ble_gattc_write_flat(handle,dsc->handle,value,2,subscribed,nullptr)!=0) fail();
    } else if(error->status!=0 && error->status!=BLE_HS_EDONE) fail();
    return 0;
}
static int characteristic(uint16_t handle,const ble_gatt_error* error,const ble_gatt_chr* chr,void*) {
    if(error->status==0) {
        auto uuid=ble_uuid_u16(&chr->uuid.u);
        if(uuid==0xae01 && (chr->properties & BLE_GATT_CHR_PROP_WRITE_NO_RSP)) tx=chr->val_handle;
        if(uuid==0xae02 && (chr->properties & BLE_GATT_CHR_PROP_NOTIFY)) rx=chr->val_handle;
        if(rx && chr->def_handle>rx) rx_end=std::min<uint16_t>(rx_end,chr->def_handle-1);
    } else if(error->status==BLE_HS_EDONE) {
        if(!tx || !rx || ble_gattc_disc_all_dscs(handle,rx,rx_end,descriptor,nullptr)!=0) fail();
    } else fail();
    return 0;
}
static int service(uint16_t handle,const ble_gatt_error* error,const ble_gatt_svc* svc,void*) {
    if(error->status==0) {svc_start=svc->start_handle;svc_end=svc->end_handle;rx_end=svc_end;}
    else if(error->status==BLE_HS_EDONE) {
        if(!svc_start || ble_gattc_disc_all_chrs(handle,svc_start,svc_end,characteristic,nullptr)!=0) fail();
    } else fail();
    return 0;
}
static int mtu_exchanged(uint16_t handle,const ble_gatt_error*,uint16_t,void*) {
    ble_uuid16_t uuid=BLE_UUID16_INIT(0xae30);
    if(ble_gattc_disc_svc_by_uuid(handle,&uuid.u,service,nullptr)!=0) fail();
    return 0;
}
static int gap_event(ble_gap_event* event,void*) {
    if(event->type==BLE_GAP_EVENT_DISC) {
        if(printer_target::matches(event->disc.addr.val)) {
            ble_gap_disc_cancel();
            ble_gap_connect(own_addr_type,&event->disc.addr,10000,nullptr,gap_event,nullptr);
        }
    } else if(event->type==BLE_GAP_EVENT_CONNECT) {
        if(event->connect.status==0) {
            conn=event->connect.conn_handle;tx=rx=svc_start=svc_end=0;buffer.clear();
            if(ble_gattc_exchange_mtu(conn,mtu_exchanged,nullptr)!=0) mtu_exchanged(conn,nullptr,23,nullptr);
        }
    } else if(event->type==BLE_GAP_EVENT_DISCONNECT) {
        conn=BLE_HS_CONN_HANDLE_NONE;tx=rx=0;buffer.clear();
        xEventGroupClearBits(events,READY|FW|STATE);
    } else if(event->type==BLE_GAP_EVENT_NOTIFY_RX) {
        ++notices;last_rx_handle.store(event->notify_rx.attr_handle);
        if(event->notify_rx.attr_handle==rx) {
            uint16_t len=OS_MBUF_PKTLEN(event->notify_rx.om);
            if(len<=512) {uint8_t data[512];os_mbuf_copydata(event->notify_rx.om,0,len,data);received(data,len);}
        }
    }
    return 0;
}
static void sync() {ble_hs_util_ensure_addr(0);ble_hs_id_infer_auto(0,&own_addr_type);xEventGroupSetBits(events,SYNC);}
static void host(void*) {nimble_port_run();nimble_port_freertos_deinit();}
void start() {
    events=xEventGroupCreate();text_mutex=xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb=sync;
    nimble_port_freertos_init(host);
}
bool ensure_ready(unsigned timeout_ms) {
    if(!printer_target::configured()) return false;
    if(ready()) return true;
    if(!(xEventGroupWaitBits(events,SYNC,pdFALSE,pdTRUE,pdMS_TO_TICKS(5000))&SYNC)) return false;
    if(conn!=BLE_HS_CONN_HANDLE_NONE) fail();
    ble_gap_disc_params parameters{};parameters.itvl=0x50;parameters.window=0x30;parameters.passive=0;parameters.filter_duplicates=1;
    int rc=ble_gap_disc(own_addr_type,timeout_ms,&parameters,gap_event,nullptr);
    if(rc!=0 && rc!=BLE_HS_EALREADY) return false;
    bool ok=xEventGroupWaitBits(events,READY,pdFALSE,pdTRUE,pdMS_TO_TICKS(timeout_ms))&READY;
    if(!ok) {ble_gap_disc_cancel();fail();}
    return ok;
}
static bool send(const agenda::Bytes& data,unsigned delay_ms=5) {
    if(!ready()) return false;
    if(data.size()>=3&&(data[2]==0xa8||data[2]==0xa3)) {
        xSemaphoreTake(text_mutex,portMAX_DELAY);control_tx.clear();char hex[4];for(auto b:data) {snprintf(hex,sizeof(hex),"%02X",b);control_tx+=hex;}xSemaphoreGive(text_mutex);
    }
    for(size_t offset=0;offset<data.size();offset+=20) {
        size_t n=std::min<size_t>(20,data.size()-offset);int rc=0;
        for(int retry=0;retry<20;++retry) {
            if(!ready()) return false;
            rc=ble_gattc_write_no_rsp_flat(conn,tx,data.data()+offset,n);
            last_error.store(rc);if(rc==0) ++writes;
            if(rc!=BLE_HS_ENOMEM && rc!=BLE_HS_EBUSY) break;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if(rc!=0) {fail();return false;}
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
    return true;
}
bool probe() {
    if(!ensure_ready()) return false;
    xEventGroupClearBits(events,FW|STATE);
    if(!send(agenda::frame(0xa8,{0}))) return false;
    bool a=xEventGroupWaitBits(events,FW,pdFALSE,pdTRUE,pdMS_TO_TICKS(4000))&FW;
    if(!send(agenda::frame(0xa3,{0}))) return false;
    bool b=xEventGroupWaitBits(events,STATE,pdFALSE,pdTRUE,pdMS_TO_TICKS(4000))&STATE;
    return a&&b;
}
static int read_complete(uint16_t,const ble_gatt_error* error,ble_gatt_attr* attr,void* arg) {
    char text[64];snprintf(text,sizeof(text),"read%u=%d:",unsigned(reinterpret_cast<uintptr_t>(arg)),error->status);
    xSemaphoreTake(text_mutex,portMAX_DELAY);read_result+=text;
    if(error->status==0&&attr&&attr->om) {
        uint8_t data[32];unsigned count=std::min<unsigned>(sizeof(data),OS_MBUF_PKTLEN(attr->om));os_mbuf_copydata(attr->om,0,count,data);
        for(unsigned i=0;i<count;++i) {snprintf(text,sizeof(text),"%02X",data[i]);read_result+=text;}
    }
    read_result+=' ';xSemaphoreGive(text_mutex);xEventGroupSetBits(events,READ);return 0;
}
bool probe_request() {
    if(!ensure_ready()) return false;
    xSemaphoreTake(text_mutex,portMAX_DELAY);read_result.clear();xSemaphoreGive(text_mutex);
    for(unsigned attr:{unsigned(tx.load()-1),unsigned(tx.load()),unsigned(rx.load()),unsigned(rx.load()+1)}) {
        xEventGroupClearBits(events,READ);
        if(ble_gattc_read(conn,attr,read_complete,reinterpret_cast<void*>(uintptr_t(attr)))!=0) return false;
        if(!(xEventGroupWaitBits(events,READ,pdFALSE,pdTRUE,pdMS_TO_TICKS(3000))&READ)) return false;
    }
    return true;
}
void cancel() {stopping.store(true);}
void begin_job() {stopping.store(false);}
bool cancelled() {return stopping.load();}
bool print_raster(unsigned total,const std::function<agenda::Row(unsigned)>& row,
                  const std::function<void(int,int)>& progress,const PrintOptions& options) {
    if(!total||total>16000||options.chunk_delay_ms<1||options.chunk_delay_ms>100||options.end_feed_steps>2000||!row||!ensure_ready()||stopping.load()) return false;
    for(unsigned y=0;y<total;++y) {
        if(stopping.load()) return false;
        auto pixels=row(y);
        if(!send(agenda::frame(0xa2,agenda::Bytes(pixels.begin(),pixels.end())),options.chunk_delay_ms)) return false;
        progress(y+1,total);
    }
    if(stopping.load()) return false;
    if(!options.end_feed_steps) return true;
    return send(agenda::frame(0xa1,{static_cast<uint8_t>(options.end_feed_steps),static_cast<uint8_t>(options.end_feed_steps>>8)}),options.chunk_delay_ms);
}
bool print_text(const std::vector<std::string>& lines,const std::function<void(int,int)>& progress) {
    if(lines.empty()||lines.size()>200) return false;
    return print_raster(lines.size()*20,[&](unsigned y){return agenda::text_row(lines[y/20],y%20);},progress);
}
}
