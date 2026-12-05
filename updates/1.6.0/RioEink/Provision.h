#pragma once
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <WiFi.h>
#include "Config.h"
#include "Alerts.h"
#include "Hub.h"

// Credentials stay on your device. Set manually in Config.h only if desired.
static String wifiSsid,wifiPassword;
static uint32_t alertMask=rio::ALERT_MASK_ALL;
static void loadAlertConfig(){Preferences p;if(p.begin("rio-alerts",true)){alertMask=p.getUInt("mask",rio::ALERT_MASK_ALL)&rio::ALERT_MASK_ALL;p.end();}}
static bool saveAlertConfig(uint32_t value){Preferences p;if(!p.begin("rio-alerts",false))return false;bool ok=p.putUInt("mask",value&rio::ALERT_MASK_ALL)==sizeof(uint32_t);p.end();if(ok&&riohub::loaded)ok=riohub::setLocalMask(value);if(ok)alertMask=value&rio::ALERT_MASK_ALL;return ok;}
static bool matchEnabled(){return ENABLE_GAME&&rio::enabledAlert(alertMask,rio::GAME);}
static String alertForm(){
 String s="<hr><h2>Avisos do painel</h2><p>Escolha o que deve aparecer. A previsão continuará funcionando normalmente.</p><form method='POST' action='/alerts'>";
 for(int i=0;i<rio::KIND_COUNT;i++){s+="<label style='font-weight:400;margin:8px 0'><input type='checkbox' style='width:auto;margin-right:8px' name='a";s+=i;s+="' value='1'";if(alertMask&(1u<<i))s+=" checked";s+=">";s+=rio::alertKindName(i);s+="</label>";}
 s+="<button>Salvar apenas os avisos</button></form><p><small>Sem alteração das credenciais Wi-Fi. O painel não é um sistema de emergência em tempo real.</small></p>";return s;
}
static String hubForm(){
 String s="<hr><h2>Rio E-Ink Hub (opcional)</h2><p>O painel continua autônomo. Informe o IPv4 privado do CasaOS e a credencial gerada pelo Hub.</p>";
 if(riohub::settings.enabled){s+="<p>Vínculo configurado: ";s+=riohub::settings.ip;s+=":";s+=riohub::settings.port;s+="</p><p>A chave não é exibida; para trocar, informe os novos dados.</p>";}
 s+="<form method='POST' action='/hub'><label for='hubip'>IPv4 CasaOS</label><input id='hubip' name='ip' required maxlength='15' placeholder='192.168.1.10' value='";
 s+=riohub::settings.ip;s+="'><label for='hubport'>Porta</label><input id='hubport' type='number' name='port' min='1' max='65535' required value='";s+=riohub::settings.port;
 s+="'><label for='hubid'>Identificador (16 caracteres)</label><input id='hubid' name='id' required maxlength='16' autocomplete='off' value='";s+=riohub::settings.id;
 s+="'><label for='hubkey'>Chave (64 caracteres)</label><input id='hubkey' type='password' name='key' required maxlength='64' autocomplete='new-password'><button>Salvar vínculo Hub</button></form>";
 if(riohub::settings.enabled)s+="<form method='POST' action='/hub-off'><button>Desvincular Hub (manter opções)</button></form>";
 s+="<p><small>Não altere o Wi-Fi neste formulário. A chave autentica o Hub local; não use o endereço de internet de um servidor.</small></p>";return s;
}
static bool stationHasIP(){return WiFi.STA.connected() && WiFi.STA.hasIP() && WiFi.localIP()!=IPAddress(0,0,0,0);}
static bool loadNetwork(){
 Preferences p;if(p.begin("rio-wifi",true)){wifiSsid=p.getString("ssid","");wifiPassword=p.getString("pass","");p.end();}
 if(wifiSsid.isEmpty()&&strcmp(WIFI_SSID,"SUA_REDE_2_4_GHZ")!=0){wifiSsid=WIFI_SSID;wifiPassword=WIFI_PASSWORD;}
 return !wifiSsid.isEmpty();
}
static const char PROVISION_PAGE[] PROGMEM=R"HTML(<!doctype html>
<html lang="pt-BR"><head><meta name="viewport" content="width=device-width,initial-scale=1"><meta charset="utf-8">
<title>Rio E-Ink · Wi-Fi</title><style>
*{box-sizing:border-box}body{background:#f4f4ef;color:#141414;font:16px system-ui;margin:0;padding:24px}main{max-width:420px;margin:8vh auto;border:1px solid #1a1a1a;background:#fff;padding:26px}h1{font-size:28px;letter-spacing:-1px;margin:0 0 14px}small{color:#444}label{font-weight:600;display:block;margin:18px 0 6px}input,button{width:100%;padding:14px;border:1px solid #222;border-radius:4px;font:inherit}button{background:#111;color:white;font-weight:700;margin-top:24px}p{line-height:1.5}</style></head>
<body><main><small>RIO E-INK / CONFIGURAÇÃO LOCAL</small><h1>Conectar ao Wi-Fi</h1>
<p>Digite o nome e a senha da rede de 2,4 GHz que o painel usará para consultar a previsão. A conexão será testada antes de salvar.</p>
<form method="POST" action="/save"><label for="ssid">Nome da rede (SSID)</label><input id="ssid" name="ssid" required maxlength="32" autocomplete="off">
<label for="pass">Senha (vazio para rede aberta)</label><input id="pass" type="password" name="pass" maxlength="63" autocomplete="new-password">
<button>Testar e salvar</button></form><p><small>A senha fica armazenada no dispositivo. Não é enviada ao TRMNL.</small></p></main></body></html>)HTML";
static bool provisionWifi(void (*show)(const char*,const char*,bool)){
 WiFi.persistent(false);WiFi.mode(WIFI_AP_STA);WiFi.setAutoReconnect(false);
 uint32_t rnd=esp_random();
 char ssid[24],pw[13];snprintf(ssid,sizeof ssid,"RioEink-%04lX",(unsigned long)(rnd&0xffff));
 snprintf(pw,sizeof pw,"%08lX",(unsigned long)esp_random());
 if(!WiFi.softAP(ssid,pw,1,false,1)){WiFi.mode(WIFI_OFF);show(ssid,pw,false);return false;}
 show(ssid,pw,true);
 WebServer server(80);
 enum Stage { FORM, PENDING, TESTING, FAILED, SAVED };
 Stage stage=FORM;String pendingSsid,pendingPass;
 uint32_t testStart=0, lastActivity=millis(), savedAt=0;
 const char* message="";
 auto statusPage=[&](){
  server.sendHeader("Cache-Control","no-store");
  String body="<!doctype html><html lang='pt-BR'><meta charset='utf-8'><meta name='viewport' content='width=device-width'>";
  if(stage==PENDING||stage==TESTING){
   body+="<meta http-equiv='refresh' content='2;url=/status'><h2>Testando a rede...</h2><p>Se o celular se desconectar temporariamente, volte à rede RioEink e abra http://192.168.4.1/status.</p>";
  }else if(stage==SAVED){
   body+="<h2>Wi-Fi conectado e salvo!</h2><p>O painel recebeu um endereço IP. Agora vai reiniciar e testar a internet, o horário e a previsão.</p>";
  }else if(stage==FAILED){
   body+="<h2>Não foi possível conectar</h2><p>";body+=message;body+="</p><p><a href='/'>Tentar novamente</a></p>";
  }else{
   body+="<p><a href='/'>Configurar Wi-Fi</a></p>";
  }
  body+="</html>";server.send(200,"text/html; charset=utf-8",body);
 };
 server.on("/",HTTP_GET,[&](){
  if(stage==PENDING||stage==TESTING||stage==SAVED){statusPage();return;}
  server.sendHeader("Cache-Control","no-store");String body=PROVISION_PAGE;body.replace("</main>",alertForm()+hubForm()+"</main>");server.send(200,"text/html; charset=utf-8",body);
 });
 server.on("/status",HTTP_GET,statusPage);
 server.on("/alerts",HTTP_POST,[&](){
  if(stage==PENDING||stage==TESTING||stage==SAVED){statusPage();return;}
  uint32_t mask=0;for(int i=0;i<rio::KIND_COUNT;i++){String name="a";name+=i;if(server.hasArg(name))mask|=1u<<i;}
  if(!saveAlertConfig(mask)){server.send(500,"text/plain; charset=utf-8","Não foi possível salvar. Tente novamente.");return;}
  if(!wifiSsid.isEmpty()){stage=SAVED;savedAt=millis();server.send(200,"text/html; charset=utf-8","<h2>Avisos salvos!</h2><p>O painel reiniciará. Wi-Fi preservado.</p>");}
  else{server.sendHeader("Location","/");server.send(303,"text/plain","");}
 });
 server.on("/hub",HTTP_POST,[&](){
  if(stage==PENDING||stage==TESTING||stage==SAVED){statusPage();return;}
  if(!riohub::configure(server.arg("ip"),server.arg("port").toInt(),server.arg("id"),server.arg("key"),false)){
   server.send(400,"text/plain; charset=utf-8","Vínculo inválido ou não salvo. Confira IPv4, porta, identificador e chave.");return;
  }
  stage=SAVED;savedAt=millis();server.send(200,"text/html; charset=utf-8","<h2>Vínculo salvo!</h2><p>O painel reiniciará e tentará contato com o Hub. Wi-Fi preservado.</p>");
 });
 server.on("/hub-off",HTTP_POST,[&](){
  if(stage==PENDING||stage==TESTING||stage==SAVED){statusPage();return;}
  if(!riohub::configure("",0,"","",true)){server.send(500,"text/plain; charset=utf-8","Falha ao desativar o Hub.");return;}
  stage=SAVED;savedAt=millis();server.send(200,"text/html; charset=utf-8","<h2>Hub desvinculado.</h2><p>O painel continuará autônomo.</p>");
 });
 server.on("/save",HTTP_POST,[&](){
  if(stage==PENDING||stage==TESTING||stage==SAVED){statusPage();return;}
  String ss=server.arg("ssid"),pass=server.arg("pass");
  if(ss.length()<1||ss.length()>32||(pass.length()!=0&&(pass.length()<8||pass.length()>63))){
   server.send(400,"text/plain; charset=utf-8","SSID inválido ou senha deve ter de 8 a 63 caracteres. Volte e tente novamente.");return;
  }
  // Send response first. AP and STA share a radio; association can change
  // the AP channel and temporarily disconnect the configuration client.
  pendingSsid=ss;pendingPass=pass;stage=PENDING;
  lastActivity=millis();testStart=lastActivity;
  statusPage();
 });
 server.onNotFound([&](){server.sendHeader("Location","http://192.168.4.1/");server.send(302,"text/plain","");});
 server.begin();
 while(millis()-lastActivity<180000u){
  server.handleClient();
  if(stage==PENDING&&millis()-testStart>=500u){
   WiFi.disconnect(false,false);
   WiFi.begin(pendingSsid.c_str(),pendingPass.c_str());
   testStart=millis();stage=TESTING;
  }
  if(stage==TESTING){
   if(stationHasIP()){
    Preferences p;bool ok=p.begin("rio-wifi",false);
    if(ok){
     // Preserve storage format for updates; credentials are written only
     // after an actual association and IP assignment.
     size_t n=p.putString("ssid",pendingSsid.c_str());
     size_t k=p.putString("pass",pendingPass.c_str());
     ok=n==pendingSsid.length()&&k==pendingPass.length();p.end();
    }
    if(ok){
     Serial.printf("[SETUP] Wi-Fi OK, IP %s\n",WiFi.localIP().toString().c_str());
     pendingPass="";stage=SAVED;savedAt=millis();
    }else{
     message="Falha ao salvar as credenciais. Tente novamente.";
     pendingPass="";stage=FAILED;WiFi.disconnect(false,false);
    }
   }else if(millis()-testStart>=22000u){
    const int reason=WiFi.status();
    Serial.printf("[SETUP] Wi-Fi timeout, status=%d\n",reason);
    message=WiFi.STA.connected()?"Rede conectada, mas sem endereço IP. Confira o DHCP.":"Confira SSID, senha, alcance e se o roteador oferece Wi-Fi 2,4 GHz.";
    WiFi.disconnect(false,false);pendingPass="";stage=FAILED;
   }
  }
  if(stage==SAVED&&millis()-savedAt>=6000u)break;
  delay(10);
 }
 bool done=stage==SAVED;
 server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);
 return done;
}
