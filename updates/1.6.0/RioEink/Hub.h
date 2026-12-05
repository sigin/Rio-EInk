#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <lwip/sockets.h>
#include <fcntl.h>
#include <errno.h>
#include <strings.h>
#include <unistd.h>
#include "HubProtocol.h"

namespace riohub {
static Settings settings;
static bool loaded=false,active=false;
static Pending pending;
static uint32_t budget=1500; // each exchange; no retry, no DNS, no blocking socket writes
static bool persist(const Settings& s){
 if(!valid(s))return false;
 Preferences p;if(!p.begin("rio-hub",false))return false;
 bool ok=p.putBytes("settings",&s,sizeof(s))==sizeof(s);p.end();
 if(ok){settings=s;loaded=true;}return ok;
}
static void load(uint32_t localMask,bool localAdaptive){
 settings=Settings{};settings.mask=localMask;settings.adaptive=localAdaptive;
 Preferences p;if(p.begin("rio-hub",true)){
  Settings tmp{};if(p.getBytesLength("settings")==sizeof(tmp)&&p.getBytes("settings",&tmp,sizeof(tmp))==sizeof(tmp)&&valid(tmp)){settings=tmp;loaded=true;}p.end();
 }
}
static bool setLocalMask(uint32_t mask){
 Settings next=settings;next.mask=mask&MASK;return persist(next);
}
static bool configure(const String& ip,int port,const String& id,const String& key,bool disable){
 Settings next=settings;
 if(disable){next.enabled=false;next.revision=0;next.ack=0;memset(next.ip,0,sizeof next.ip);memset(next.id,0,sizeof next.id);memset(next.key,0,sizeof next.key);return persist(next);}
 if(!privateIp(ip.c_str())||port<1||port>65535||!hex(id.c_str(),16)||!hex(key.c_str(),64))return false;
 bool same=next.enabled&&!strcmp(next.ip,ip.c_str())&&next.port==port&&!strcmp(next.id,id.c_str())&&!strcmp(next.key,key.c_str());
 if(!same){next.revision=0;next.ack=0;}
 next.enabled=true;next.port=port;snprintf(next.ip,sizeof next.ip,"%s",ip.c_str());snprintf(next.id,sizeof next.id,"%s",id.c_str());snprintf(next.key,sizeof next.key,"%s",key.c_str());
 return persist(next);
}
static bool acknowledge(uint32_t id){
 if(!id||id<=settings.ack)return true;
 Settings next=settings;next.ack=id;return persist(next);
}
static void hexEncode(const uint8_t* b,size_t n,char* out){
 static const char digits[]="0123456789abcdef";
 for(size_t i=0;i<n;i++){out[2*i]=digits[b[i]>>4];out[2*i+1]=digits[b[i]&15];}out[2*n]=0;
}
static bool sign(const char* nonce,const char* data,size_t n,char out[65]){
 mbedtls_md_context_t ctx;mbedtls_md_init(&ctx);
 auto info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 uint8_t mac[32];bool ok=info&&mbedtls_md_setup(&ctx,info,1)==0&&
   mbedtls_md_hmac_starts(&ctx,(const uint8_t*)settings.key,64)==0&&
   mbedtls_md_hmac_update(&ctx,(const uint8_t*)nonce,32)==0&&
   mbedtls_md_hmac_update(&ctx,(const uint8_t*)"\n",1)==0&&
   mbedtls_md_hmac_update(&ctx,(const uint8_t*)data,n)==0&&mbedtls_md_hmac_finish(&ctx,mac)==0;
 mbedtls_md_free(&ctx);if(ok)hexEncode(mac,32,out);return ok;
}
static bool equalMac(const char* a,const char* b){
 if(!hex(a,64)||!hex(b,64))return false;
 uint8_t diff=0;for(int i=0;i<64;i++)diff|=(uint8_t)(a[i]^b[i]);return diff==0;
}
static bool waitReady(int fd,bool write,uint32_t start){
 while((uint32_t)(millis()-start)<budget){
  uint32_t left=budget-(uint32_t)(millis()-start);
  if(left>budget)break;
  fd_set fds;FD_ZERO(&fds);FD_SET(fd,&fds);
  timeval tv{(long)(left/1000),(long)((left%1000)*1000)};
  int r=select(fd+1,write?nullptr:&fds,write?&fds:nullptr,nullptr,&tv);
  if(r>0)return true;if(r==0||errno!=EINTR)return false;
 }return false;
}
struct Socket {int fd=-1;~Socket(){if(fd>=0)close(fd);}};
static bool sendAll(int fd,const char* p,size_t n,uint32_t start){
 while(n){
  if(!waitReady(fd,true,start))return false;
  int w=send(fd,p,n,0);if(w>0){p+=w;n-=w;}else if(w==0||(errno!=EWOULDBLOCK&&errno!=EAGAIN&&errno!=EINTR))return false;
 }return true;
}
// Signed request/response. The LAN transport intentionally contains no Wi-Fi
// credentials. HMAC authenticates, but does not encrypt telemetry.
static bool exchange(const JsonDocument& req,JsonDocument& res){
 if(!settings.enabled||!valid(settings)||WiFi.status()!=WL_CONNECTED)return false;
 uint32_t started=millis();String body;size_t n=measureJson(req);
 if(!n||n>7900||!body.reserve(n+1)||serializeJson(req,body)!=n)return false;
 uint8_t random[16];esp_fill_random(random,sizeof random);char nonce[33],mac[65];hexEncode(random,16,nonce);
 if(!sign(nonce,body.c_str(),body.length(),mac))return false;
 Socket sock;sock.fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(sock.fd<0||sock.fd>=FD_SETSIZE)return false;
 if(fcntl(sock.fd,F_SETFL,O_NONBLOCK)<0)return false;
 sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(settings.port);
 if(inet_pton(AF_INET,settings.ip,&addr.sin_addr)!=1)return false;
 int rc=connect(sock.fd,(sockaddr*)&addr,sizeof(addr));
 if(rc<0){
  if(errno!=EINPROGRESS&&errno!=EWOULDBLOCK)return false;
  if(!waitReady(sock.fd,true,started))return false;
  int err=0;socklen_t len=sizeof(err);if(getsockopt(sock.fd,SOL_SOCKET,SO_ERROR,&err,&len)<0||err)return false;
 }
 char header[512];int h=snprintf(header,sizeof header,"POST /api/device/sync HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: %u\r\nX-Rio-ID: %s\r\nX-Rio-Nonce: %s\r\nX-Rio-Signature: %s\r\n\r\n",settings.ip,settings.port,(unsigned)body.length(),settings.id,nonce,mac);
 if(h<0||h>=(int)sizeof header||!sendAll(sock.fd,header,h,started)||!sendAll(sock.fd,body.c_str(),body.length(),started))return false;
 // Small signed JSON, HTTP Content-Length, no redirects or chunked responses.
 String raw;if(!raw.reserve(2048))return false;int split=-1,expected=-1;String signature;
 while(waitReady(sock.fd,false,started)){
  char buf[256];int got=recv(sock.fd,buf,sizeof buf,0);
  if(got<0){if(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK)continue;return false;}
  if(!got)break;
  if(raw.length()+got>2048||!raw.concat(buf,(unsigned)got))return false;
  if(split<0){
   split=raw.indexOf("\r\n\r\n");
   if(split>=0){
    if(!raw.startsWith("HTTP/1.1 200 ")&&!raw.startsWith("HTTP/1.0 200 "))return false;
    int pos=raw.indexOf("\r\n")+2;
    while(pos<split){
     int end=raw.indexOf("\r\n",pos);if(end<0||end>split)return false;
     String line=raw.substring(pos,end);int colon=line.indexOf(':');
     if(colon>0){String key=line.substring(0,colon),value=line.substring(colon+1);key.toLowerCase();value.trim();
      if(key=="content-length"){if(expected!=-1||!value.length()||value.length()>4)return false;for(size_t i=0;i<value.length();i++)if(value[i]<'0'||value[i]>'9')return false;expected=value.toInt();}
      if(key=="x-rio-signature"){if(signature.length())return false;signature=value;}
      if(key=="transfer-encoding")return false;
     }pos=end+2;
    }
    if(expected<=0||expected>1024||!hex(signature.c_str(),64))return false;
   }
  }
  if(split>=0&&raw.length()>=(size_t)(split+4+expected))break;
 }
 if(split<0||expected<=0||raw.length()!=(size_t)(split+4+expected))return false;
 const char* payload=raw.c_str()+split+4;
 if(!sign(nonce,payload,expected,mac)||!equalMac(mac,signature.c_str()))return false;
 return !deserializeJson(res,payload,expected,DeserializationOption::NestingLimit(6))&&!res.overflowed();
}
struct Trace {const char* name;int http,issue,detail;uint32_t ms;bool ok;};
static Trace traces[MAX_TRACE];static unsigned traceCount=0;
struct TraceScope {
 const char* name;uint32_t start=millis();int http=0,issue=0,detail=0;bool ok=false;
 explicit TraceScope(const char* n):name(n){}
 ~TraceScope(){if(traceCount<MAX_TRACE)traces[traceCount++]={name,http,issue,detail,millis()-start,ok};}
};
static void addTrace(JsonArray out){
 for(unsigned i=0;i<traceCount;i++){const auto& t=traces[i];auto a=out.add<JsonObject>();a["name"]=t.name;a["http"]=t.http;a["issue"]=t.issue;a["detail"]=t.detail;a["ms"]=t.ms;a["ok"]=t.ok;}
}
static void common(JsonDocument& req,const char* phase,int pct,float volts){
 req["phase"]=phase;req["firmware"]="1.6.0";req["revision"]=settings.revision;req["alert_mask"]=settings.mask;req["adaptive"]=settings.adaptive;req["command_ack"]=settings.ack;
 req["battery_pct"]=pct<0?-1:pct;req["battery_mv"]=(volts>0&&volts<6)?(int)(volts*1000+0.5f):0;
 int rssi=WiFi.RSSI();req["rssi"]=rssi< -128?-128:rssi>0?0:rssi;
 req["heap"]=ESP.getFreeHeap();req["psram"]=ESP.getFreePsram();
}
static bool check(int pct,float volts){
 if(!settings.enabled||pct<10)return false;
 JsonDocument req,res;common(req,"check",pct,volts);
 if(!exchange(req,res)){Serial.println("[HUB] check unavailable; autonomous mode");return false;}
 Settings next;Pending cmd;if(!parseCheck(res,settings,next,cmd)){Serial.println("[HUB] invalid response");return false;}
 if(next.revision!=settings.revision&&!persist(next)){Serial.println("[HUB] configuration not persisted");return false;}
 pending=cmd;active=true;Serial.printf("[HUB] revision=%lu command=%lu\n",(unsigned long)settings.revision,(unsigned long)pending.id);return true;
}
static bool report(JsonDocument& req){
 if(!active)return false;JsonDocument res;
 bool ok=exchange(req,res)&&res["ok"].is<bool>()&&res["ok"].as<bool>();
 Serial.printf("[HUB] report %s\n",ok?"OK":"unavailable");return ok;
}
}
