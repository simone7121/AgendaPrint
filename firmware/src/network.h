#pragma once
#include "device_settings.h"
#include <functional>
namespace device_network {
struct State {
    bool connected=false,ap=false;
    std::string ip,gateway,netmask,dns,ap_ssid;
};
void start(const agenda::NetworkConfig&,const std::string& admin_password,const std::function<void(const std::string&)>& message);
void request(const agenda::NetworkConfig&);
void tick();
State snapshot();
}
