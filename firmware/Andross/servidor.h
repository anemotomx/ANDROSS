#pragma once
#include <WiFiUdp.h>
#include "local.h"

namespace servidor {
constexpr auto &id=localConfig::serverId;
constexpr auto &inicial=localConfig::host;

// Consulta PTR desde un puerto efímero para recibir la respuesta por unicast.
// Si DHCP cambió sin reiniciar Music Assistant, su registro A puede estar
// desactualizado. Usar el remitente local y verificar después /info sin sesión.
String buscar(){
 if(!id[0])return "";
 static const uint8_t pregunta[]={
  0x41,0x4e,0,0,0,1,0,0,0,0,0,0,
  5,'_','m','a','s','s',4,'_','t','c','p',5,'l','o','c','a','l',0,0,12,0,1
 };
 WiFiUDP udp;
 IPAddress local=WiFi.localIP(),mask=WiFi.subnetMask();
 if(!udp.begin(local,0))return "";
 for(int intento=0;intento<2;++intento){
  if(!udp.beginPacket(IPAddress(224,0,0,251),5353))break;
  udp.write(pregunta,sizeof pregunta);
  if(!udp.endPacket())break;
  unsigned long inicio=millis();
  while(millis()-inicio<950){
   if(!udp.parsePacket()){delay(20);continue;}
   uint8_t data[1460];
   int n=udp.read(data,sizeof data);
   IPAddress ip=udp.remoteIP();
   if(n<12||udp.remotePort()!=5353||data[0]!=pregunta[0]||data[1]!=pregunta[1]||!(data[2]&128))continue;
   if((uint32_t(ip)&uint32_t(mask))!=(uint32_t(local)&uint32_t(mask)))continue;
   if(std::search(data+12,data+n,id,id+sizeof(id)-1)!=data+n)return ip.toString();
  }
 }
 return "";
}

bool verificar(const String& base,JsonDocument& info){
 if(!id[0])return false;
 WiFiClient socket;
 HTTPClient http;
 http.setConnectTimeout(1400);http.setTimeout(2300);http.useHTTP10(true);
 if(!http.begin(socket,base+"/info"))return false;
 bool ok=http.GET()==200&&http.getSize()<=8192&&
     !deserializeJson(info,http.getStream())&&info["server_id"]==id;
 http.end();
 return ok;
}
}
