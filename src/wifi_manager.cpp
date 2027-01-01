#include "wifi_manager.h"
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <cstring>

namespace WiFiManagerPico {
static Preferences prefs;
static bool wifiEnabled=true, hotspotActive=false, repeaterEnabled=false, natEnabled=false;
static bool connecting=false;
static uint32_t connectStarted=0, lastReconnectAttempt=0;
static String lastError="", hotspotSSID="PICO-Hotspot", hotspotPassword="PICO12345", repeaterSSID="", repeaterPassword="";
static int networkCount=0;
static constexpr uint8_t MAX_SAVED_NETWORKS=8, MAX_AP_CLIENTS=10;
static const IPAddress AP_IP(192,168,4,1), AP_GATEWAY(192,168,4,1), AP_SUBNET(255,255,255,0);
static esp_netif_t* apNetif(){ return esp_netif_get_handle_from_ifkey("WIFI_AP_DEF"); }
static esp_netif_t* staNetif(){ return esp_netif_get_handle_from_ifkey("WIFI_STA_DEF"); }
static void keyFor(const char* prefix,uint8_t i,char* out,size_t n){ snprintf(out,n,"%s%u",prefix,(unsigned)i); }
static void setError(const char* e){ lastError=e?e:"Unknown Wi-Fi error"; Serial.printf("[PICO WiFi] %s\n",lastError.c_str()); }
static void configureDNS(){ auto ap=apNetif(); auto sta=staNetif(); if(!ap||!sta)return; esp_netif_dns_info_t d={}; if(esp_netif_get_dns_info(sta,ESP_NETIF_DNS_MAIN,&d)==ESP_OK) esp_netif_set_dns_info(ap,ESP_NETIF_DNS_MAIN,&d); }
static void disableNAT(){ if(!natEnabled)return; auto ap=apNetif(); if(ap){ esp_err_t e=esp_netif_napt_disable(ap); if(e!=ESP_OK) Serial.printf("[PICO WiFi] NAPT disable: %s\n",esp_err_to_name(e)); } natEnabled=false; }
static bool enableNAT(){ if(natEnabled)return true; if(!repeaterEnabled||!hotspotActive||WiFi.status()!=WL_CONNECTED)return false; auto ap=apNetif(); auto sta=staNetif(); if(!ap||!sta){setError("AP/STA network interface unavailable");return false;} configureDNS(); esp_err_t e=esp_netif_napt_enable(ap); if(e!=ESP_OK){setError(esp_err_to_name(e));return false;} natEnabled=true; lastError=""; Serial.println("[PICO WiFi] NAPT enabled"); return true; }
static void clearScan(){ WiFi.scanDelete(); networkCount=0; }
void begin(){ WiFi.persistent(false); WiFi.setAutoReconnect(true); WiFi.mode(WIFI_STA); wifiEnabled=true; prefs.begin("pico_wifi",true); hotspotSSID=prefs.getString("ap_ssid","PICO-Hotspot"); hotspotPassword=prefs.getString("ap_pass","PICO12345"); prefs.end(); lastError=""; Serial.println("[PICO WiFi] Ready"); }
void update(){
 if(!wifiEnabled)return;
 const wl_status_t status=WiFi.status();
 if(connecting){
   if(status==WL_CONNECTED){connecting=false;lastError="";}
   else if(status==WL_CONNECT_FAILED){connecting=false;setError("Connection failed. Check the password and try again.");}
   else if(status==WL_NO_SSID_AVAIL){connecting=false;setError("Selected Wi-Fi network is not available.");}
   else if(millis()-connectStarted>25000){connecting=false;setError("Connection timed out. Check password or signal.");}
 }
 if(!repeaterEnabled)return;
 if(status==WL_CONNECTED){
   if(!natEnabled)enableNAT();
 }else{
   disableNAT();
   const uint32_t now=millis();
   // Avoid repeatedly restarting an active connection attempt.
   if(!connecting && now-lastReconnectAttempt>=15000){
     lastReconnectAttempt=now;
     WiFi.disconnect(false,false);
     WiFi.begin(repeaterSSID.c_str(),repeaterPassword.c_str());
     connecting=true;
     connectStarted=now;
   }
 }
}
void setEnabled(bool enabled){ if(wifiEnabled==enabled)return; wifiEnabled=enabled; if(!enabled){stopRepeater();stopHotspot();WiFi.disconnect(true,false);WiFi.mode(WIFI_OFF);connecting=false;}else{WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);} }
bool isEnabled(){return wifiEnabled;}
int scan(){
 if(!wifiEnabled){setError("Wi-Fi is disabled");return -1;}
 if(repeaterEnabled){setError("Stop repeater before scanning");return -1;}
 // Delete the previous scan result before starting a new scan so stale
 // entries and driver-side scan buffers are not retained.
 clearScan();
 int n=WiFi.scanNetworks(false,true);
 if(n<0){networkCount=0;setError("Wi-Fi scan failed");return n;}
 networkCount=n;
 lastError="";
 return n;
}
int getNetworkCount(){return networkCount;} String getNetworkSSID(int i){return i<0||i>=networkCount?String():WiFi.SSID(i);} int getNetworkRSSI(int i){return i<0||i>=networkCount?-100:WiFi.RSSI(i);} bool isNetworkSecure(int i){return i>=0&&i<networkCount&&WiFi.encryptionType(i)!=WIFI_AUTH_OPEN;}
bool connect(const char* ssid,const char* password){
 if(!wifiEnabled||!ssid||!*ssid){setError("Invalid network name or Wi-Fi disabled");return false;}
 if(repeaterEnabled){setError("Stop repeater before normal connection");return false;}
 WiFi.mode(hotspotActive?WIFI_AP_STA:WIFI_STA);
 WiFi.setAutoReconnect(true);
 WiFi.disconnect(false,false);
 delay(80);
 const wl_status_t result=WiFi.begin(ssid,password?password:"");
 if(result==WL_CONNECT_FAILED){setError("Wi-Fi driver rejected connection request");connecting=false;return false;}
 connecting=true;
 connectStarted=millis();
 lastError="";
 return true;
}
void disconnect(){connecting=false;disableNAT();WiFi.disconnect(false,false);}
bool isConnected(){return wifiEnabled&&WiFi.status()==WL_CONNECTED;} bool isConnecting(){return connecting&&!isConnected()&&millis()-connectStarted<26000;} String getSSID(){return isConnected()?WiFi.SSID():String();} String getIP(){return isConnected()?WiFi.localIP().toString():String("0.0.0.0");} int getRSSI(){return isConnected()?WiFi.RSSI():-100;}
bool saveNetwork(const char* ssid,const char* password){if(!ssid||!*ssid)return false;prefs.begin("pico_wifi",false);uint8_t n=prefs.getUChar("count",0);int found=-1;for(uint8_t i=0;i<n;i++){char k[12];keyFor("ssid",i,k,sizeof(k));if(prefs.getString(k,"")==ssid){found=i;break;}}uint8_t i;if(found>=0)i=(uint8_t)found;else{if(n>=MAX_SAVED_NETWORKS){prefs.end();return false;}i=n++;prefs.putUChar("count",n);}char sk[12],pk[12];keyFor("ssid",i,sk,sizeof(sk));keyFor("pass",i,pk,sizeof(pk));prefs.putString(sk,ssid);prefs.putString(pk,password?password:"");prefs.end();return true;}
bool removeSavedNetwork(const char* ssid){if(!ssid)return false;prefs.begin("pico_wifi",false);uint8_t n=prefs.getUChar("count",0);int f=-1;for(uint8_t i=0;i<n;i++){char k[12];keyFor("ssid",i,k,sizeof(k));if(prefs.getString(k,"")==ssid){f=i;break;}}if(f<0){prefs.end();return false;}for(uint8_t i=(uint8_t)f;i+1<n;i++){char a[12],b[12],c[12],d[12];keyFor("ssid",i,a,sizeof(a));keyFor("pass",i,b,sizeof(b));keyFor("ssid",i+1,c,sizeof(c));keyFor("pass",i+1,d,sizeof(d));prefs.putString(a,prefs.getString(c,""));prefs.putString(b,prefs.getString(d,""));}--n;char a[12],b[12];keyFor("ssid",n,a,sizeof(a));keyFor("pass",n,b,sizeof(b));prefs.remove(a);prefs.remove(b);prefs.putUChar("count",n);prefs.end();return true;}
int getSavedNetworkCount(){prefs.begin("pico_wifi",true);int n=prefs.getUChar("count",0);prefs.end();return n;}
String getSavedNetworkSSID(int i){if(i<0||i>=getSavedNetworkCount())return "";prefs.begin("pico_wifi",true);char k[12];keyFor("ssid",i,k,sizeof(k));String s=prefs.getString(k,"");prefs.end();return s;}
bool connectSavedNetwork(int i){if(i<0||i>=getSavedNetworkCount())return false;prefs.begin("pico_wifi",true);char a[12],b[12];keyFor("ssid",i,a,sizeof(a));keyFor("pass",i,b,sizeof(b));String s=prefs.getString(a,""),p=prefs.getString(b,"");prefs.end();return s.length()&&connect(s.c_str(),p.c_str());}
void clearSavedNetworks(){prefs.begin("pico_wifi",false);for(uint8_t i=0;i<MAX_SAVED_NETWORKS;i++){char a[12],b[12];keyFor("ssid",i,a,sizeof(a));keyFor("pass",i,b,sizeof(b));prefs.remove(a);prefs.remove(b);}prefs.putUChar("count",0);prefs.end();}
bool startHotspot(const char* ssid,const char* password){if(!wifiEnabled||!ssid||!*ssid)return false;if(password&&*password&&strlen(password)<8){setError("Hotspot password must contain at least 8 characters");return false;}if(repeaterEnabled)stopRepeater();WiFi.mode(WIFI_AP_STA);if(!WiFi.softAPConfig(AP_IP,AP_GATEWAY,AP_SUBNET)){setError("Hotspot IP configuration failed");return false;}if(!WiFi.softAP(ssid,(password&&*password)?password:nullptr,1,false,4)){setError("Hotspot start failed");return false;}hotspotSSID=ssid;hotspotPassword=password?password:"";hotspotActive=true;prefs.begin("pico_wifi",false);prefs.putString("ap_ssid",hotspotSSID);prefs.putString("ap_pass",hotspotPassword);prefs.end();return true;}
void stopHotspot(){if(repeaterEnabled){stopRepeater();return;}if(hotspotActive){WiFi.softAPdisconnect(false);hotspotActive=false;}disableNAT();WiFi.mode(WIFI_STA);}
bool isHotspotActive(){return hotspotActive;} bool setHotspotConfig(const char* s,const char* p){if(!s||!*s||(p&&*p&&strlen(p)<8))return false;if(hotspotActive)return startHotspot(s,p);hotspotSSID=s;hotspotPassword=p?p:"";prefs.begin("pico_wifi",false);prefs.putString("ap_ssid",hotspotSSID);prefs.putString("ap_pass",hotspotPassword);prefs.end();return true;} String getHotspotSSID(){return hotspotSSID;} String getHotspotIP(){return hotspotActive?WiFi.softAPIP().toString():String("0.0.0.0");} int getHotspotClientCount(){return hotspotActive?WiFi.softAPgetStationNum():0;}
bool startRepeater(const char* up,const char* upPass,const char* ap,const char* apPass){if(!wifiEnabled||!up||!*up||!ap||!*ap)return false;if(apPass&&*apPass&&strlen(apPass)<8){setError("Repeater hotspot password must be at least 8 characters");return false;}stopRepeater();repeaterSSID=up;repeaterPassword=upPass?upPass:"";hotspotSSID=ap;hotspotPassword=apPass?apPass:"";WiFi.mode(WIFI_AP_STA);WiFi.setSleep(false);WiFi.setAutoReconnect(true);if(!WiFi.softAPConfig(AP_IP,AP_GATEWAY,AP_SUBNET)){setError("Repeater AP IP configuration failed");return false;}if(!WiFi.softAP(hotspotSSID.c_str(),hotspotPassword.length()>=8?hotspotPassword.c_str():nullptr,1,false,4)){setError("Repeater hotspot failed to start");return false;}hotspotActive=true;repeaterEnabled=true;natEnabled=false;connecting=true;connectStarted=millis();lastReconnectAttempt=millis();if(WiFi.begin(repeaterSSID.c_str(),repeaterPassword.c_str())==WL_CONNECT_FAILED){setError("Upstream connection request failed");stopRepeater();return false;}return true;}
void stopRepeater(){disableNAT();if(repeaterEnabled||hotspotActive){WiFi.softAPdisconnect(false);WiFi.disconnect(false,false);}repeaterEnabled=false;hotspotActive=false;connecting=false;if(wifiEnabled){WiFi.mode(WIFI_STA);WiFi.setSleep(true);}}
bool isRepeaterEnabled(){return repeaterEnabled;} bool isRepeaterConnected(){return repeaterEnabled&&WiFi.status()==WL_CONNECTED;} bool isInternetSharingActive(){return repeaterEnabled&&hotspotActive&&natEnabled&&WiFi.status()==WL_CONNECTED;}
int getClientCount(){if(!hotspotActive)return 0;wifi_sta_list_t l={};return esp_wifi_ap_get_sta_list(&l)==ESP_OK?l.num:0;}
bool getClientInfo(int i,ClientInfo& out){if(!hotspotActive||i<0||i>=MAX_AP_CLIENTS)return false;wifi_sta_list_t l={};if(esp_wifi_ap_get_sta_list(&l)!=ESP_OK||i>=l.num)return false;memcpy(out.mac,l.sta[i].mac,6);out.rssi=l.sta[i].rssi;return true;}
String getLastError(){return lastError;}
}
