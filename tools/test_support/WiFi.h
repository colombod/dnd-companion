#pragma once
#include "Arduino.h"
#include <vector>
constexpr int WIFI_OFF=0, WIFI_STA=1, WIFI_AUTH_OPEN=0, WIFI_SCAN_RUNNING=-1;
constexpr int WIFI_ALL_CHANNEL_SCAN=1, WIFI_CONNECT_AP_BY_SIGNAL=0;
struct TestWiFi {
    struct AccessPoint {String ssid; int signal;};
    std::vector<AccessPoint> found;
    bool online=false, autoReconnect=false, failScan=false;
    String associated, attempted, supplied;
    int scan=-2, scans=0, joins=0, radioMode=WIFI_OFF;
    void persistent(bool) {}
    bool mode(int value){radioMode=value;if(value==WIFI_OFF)disconnect(false,false);return true;}
    void setScanMethod(int) {} void setSortMethod(int) {}
    void setAutoReconnect(bool enabled){autoReconnect=enabled;}
    bool isConnected(){return online;}
    String SSID(){return associated;}
    String SSID(int i){return found.at(i).ssid;}
    int RSSI(int i){return found.at(i).signal;}
    int encryptionType(int){return 1;}
    void begin(const char *name,const char *pass){attempted=name;supplied=pass;++joins;}
    void disconnect(bool,bool,int=100){online=false;associated="";}
    void scanDelete(){scan=-2;}
    int scanNetworks(bool,bool,bool,int){++scans;return scan=failScan?-2:WIFI_SCAN_RUNNING;}
    int scanComplete(){return scan;}
};
inline TestWiFi WiFi;
