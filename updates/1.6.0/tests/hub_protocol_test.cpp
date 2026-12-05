#include "../RioEink/HubProtocol.h"
#include <cassert>
#include <cstdio>
using namespace riohub;
int main(){
 assert(privateIp("192.168.31.41"));assert(privateIp("10.0.0.1"));assert(privateIp("172.31.0.1"));assert(!privateIp("8.8.8.8"));assert(!privateIp("172.32.0.1"));assert(!privateIp("192.168.001.1"));assert(!privateIp("192.168.1.1:80"));assert(!privateIp("192.168.1.256"));
 Settings old{};old.revision=1;old.mask=4095;old.ack=4;Settings next;Pending cmd;
 JsonDocument j;deserializeJson(j,R"({"ok":true,"revision":2,"alert_mask":1023,"adaptive":false,"command_id":5,"command":"full"})");
 assert(parseCheck(j,old,next,cmd));assert(next.revision==2&&next.mask==1023&&!next.adaptive&&cmd.id==5&&cmd.command==Command::Full);
 j["revision"]=1;assert(parseCheck(j,old,next,cmd));assert(next.mask==old.mask&&next.adaptive==old.adaptive);
 j["revision"]=0;assert(!parseCheck(j,old,next,cmd));j["revision"]=2;j["alert_mask"]=4096;assert(!parseCheck(j,old,next,cmd));
 j["alert_mask"]=4095;j["command_id"]=4;assert(parseCheck(j,old,next,cmd)&&cmd.id==0);
 j["command"]="firmware";assert(!parseCheck(j,old,next,cmd));j["command"]="redraw";j["adaptive"]="false";assert(!parseCheck(j,old,next,cmd));
 puts("Hub protocol: private IP, revisions, invalid settings, command whitelist and duplicate acknowledgment OK");
}
