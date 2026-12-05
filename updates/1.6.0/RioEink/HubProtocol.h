#pragma once
#include <stdint.h>
#include <string.h>
#include <ArduinoJson.h>
namespace riohub {
constexpr uint32_t MAGIC=0x52485531;
constexpr uint32_t MASK=4095;
constexpr int MAX_REV=2147483647;
constexpr unsigned MAX_TRACE=20;
enum class Command : uint8_t { None, Full, Redraw, Diagnostic };
struct Settings {
 uint32_t magic=MAGIC;
 uint32_t revision=0,mask=MASK,ack=0;
 uint16_t port=8787;
 bool adaptive=true,enabled=false;
 char ip[16]{},id[17]{},key[65]{};
};
inline bool hex(const char* s,size_t n){
 if(!s||strlen(s)!=n)return false;
 for(size_t i=0;i<n;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
 return true;
}
// Accept a literal private IPv4 address, avoiding DNS waits, redirects and public connections.
inline bool privateIp(const char* s,uint8_t* out=nullptr){
 if(!s||strlen(s)>15||!s[0])return false;
 uint8_t a[4];const char* p=s;
 for(int i=0;i<4;i++){
  int k=0,n=0;const char* start=p;
  while(*p>='0'&&*p<='9'){if(++k>3)return false;n=n*10+(*p++-'0');}
  if(!k||n>255||(k>1&&*start=='0'))return false;
  a[i]=(uint8_t)n;
  if(i<3){if(*p++!='.')return false;}else if(*p)return false;
 }
 bool local=a[0]==10||(a[0]==172&&a[1]>=16&&a[1]<=31)||(a[0]==192&&a[1]==168);
 if(local&&out)memcpy(out,a,4);
 return local;
}
inline bool valid(const Settings& s){
 if(s.magic!=MAGIC||s.revision>MAX_REV||s.ack>MAX_REV||s.mask>MASK)return false;
 if(!s.enabled)return true;
 return s.port>=1&&s.ip[15]==0&&s.id[16]==0&&s.key[64]==0&&privateIp(s.ip)&&hex(s.id,16)&&hex(s.key,64);
}
inline Command kind(const char* s){
 if(!s)return Command::None;
 if(!strcmp(s,"full"))return Command::Full;
 if(!strcmp(s,"redraw"))return Command::Redraw;
 if(!strcmp(s,"diagnostic"))return Command::Diagnostic;
 return Command::None;
}
struct Pending {uint32_t id=0;Command command=Command::None;};
inline bool parseCheck(const JsonDocument& response,const Settings& current,Settings& next,Pending& pending){
 pending={};next=current;
 if(!response["ok"].is<bool>()||!response["ok"].as<bool>())return false;
 if(!response["revision"].is<uint32_t>()||!response["alert_mask"].is<uint32_t>()||!response["adaptive"].is<bool>()||!response["command_id"].is<uint32_t>()||!response["command"].is<const char*>())return false;
 uint32_t rev=response["revision"],mask=response["alert_mask"],cid=response["command_id"];
 if(rev>MAX_REV||rev<current.revision||rev==0||mask>MASK||cid>MAX_REV)return false;
 if(rev>current.revision){next.revision=rev;next.mask=mask;next.adaptive=response["adaptive"].as<bool>();}
 const char* cmd=response["command"];Command c=kind(cmd);
 if((cid==0&&cmd[0])||(cid!=0&&c==Command::None))return false;
 if(cid>current.ack)pending={cid,c};
 return true;
}
}
