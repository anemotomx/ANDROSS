#pragma once
namespace sonido {
constexpr auto &target=localConfig::moveId;
constexpr char service[]="urn:schemas-upnp-org:service:RenderingControl:1";
String address;
// La salida elegida persiste aunque Music Assistant omita la Move.
bool moveAvailable=false;
bool waitingForMove(){return target[0]&&selected==target&&(!online||!moveAvailable);}
bool open=false,busy=false,valid=false;
int bass=0,high=0,preset=-1,oldB=0,oldH=0;
const char* names[]={"Cálido","Plano","Más graves","Clásica","Rock","Electrónica","Personalizado"};
constexpr int values[][2]={{3,1},{0,0},{5,0},{1,2},{3,3},{5,2}};
String signedN(int n){return (n>0?String("+"):String(""))+String(n);}
bool supported(){return target[0]&&selected==target&&online&&moveAvailable&&playerName.length()&&address.length();}
bool soap(const String &base,const char* band,int &value,bool write=false){
 WiFiClient conn;HTTPClient h;h.setTimeout(2600);h.setConnectTimeout(1600);h.useHTTP10(true);
 String a=String(write?"Set":"Get")+band;
 if(!h.begin(conn,base+"/MediaRenderer/RenderingControl/Control"))return false;
 h.addHeader("Content-Type","text/xml; charset=utf-8");
 h.addHeader("SOAPACTION",String("\"")+service+"#"+a+"\"");
 String body=String("<s:Envelope xmlns:s='http://schemas.xmlsoap.org/soap/envelope/' s:encodingStyle='http://schemas.xmlsoap.org/soap/encoding/'><s:Body><u:")+a+" xmlns:u='"+service+"'><InstanceID>0</InstanceID>";
 if(write)body+=String("<Desired")+band+">"+value+"</Desired"+band+">";
 body+="</u:"+a+"></s:Body></s:Envelope>";
 int status=h.POST(body);String xml=status==200?h.getString():String();h.end();
 if(status!=200)return false;
 if(write)return xml.indexOf(a+"Response")>=0;
 String tag=String("Current")+band+">";int pos=xml.indexOf("<"+tag);
 if(pos<0)return false;pos+=tag.length()+1;
 int end=xml.indexOf("</"+tag,pos);if(end<=pos)return false;
 String number=xml.substring(pos,end);int n=number.toInt();
 if(String(n)!=number||n<-10||n>10)return false;
 value=n;return true;
}
void request(Reply &r){
 // No NAS credentials are ever sent to the speaker.
 auto &j=r.job;String base="http://"+j.cmd+":1400";r.code=-1;
 WiFiClient conn;HTTPClient h;h.setConnectTimeout(1700);h.setTimeout(2500);h.useHTTP10(true);
 if(!h.begin(conn,base+"/xml/device_description.xml"))return;
 bool match=h.GET()==200&&h.getString().indexOf(String("uuid:")+target+"<")>=0;h.end();
 if(!match)return;
 int b=0,t=0;
 auto read=[&](){return soap(base,"Bass",b)&&soap(base,"Treble",t);};
 if(!read())return;
 if(j.what==SETTONE){
  int nb=0,nt=0,expectedB=0,expectedT=0;
  if(sscanf(j.body.c_str(),"%d %d %d %d",&nb,&nt,&expectedB,&expectedT)!=4||abs(nb)>10||abs(nt)>10)return;
  if(b==expectedB&&t==expectedT){
   bool first=nb==b||soap(base,"Bass",nb,true);
   if(first&&nt!=t&&!soap(base,"Treble",nt,true)&&nb!=b)soap(base,"Bass",b,true);
   if(!read())return;
  }
 }
 r.doc["b"]=b;r.doc["t"]=t;r.code=200;
}
void start(bool write=false){
 if(!supported()||busy||(!valid&&write))return;
 IPAddress ip;
 if(!ip.fromString(address)||!(ip[0]==10||(ip[0]==192&&ip[1]==168)||(ip[0]==172&&ip[1]>=16&&ip[1]<=31)))return;
 Job* job=new Job{write?SETTONE:GETTONE,ip.toString(),"",url(),"",0};
 if(write)job->body=String(bass)+" "+high+" "+oldB+" "+oldH;
 if(!xQueueSend(pending,&job,0)){delete job;say("Espera un momento");return;}
 ++queued;busy=true;dirty=true;
}
void receive(Reply &r){
 busy=false;valid=r.code==200&&supported()&&address==r.job.cmd;
 if(!valid){if(open)say("Revisa la conexión de la Sonos");return;}
 oldB=r.doc["b"];oldH=r.doc["t"];
 if(r.job.what==SETTONE){
  if(oldB==bass&&oldH==high){
   if(preset==6)prefs.putUShort("tono",uint16_t((bass+10)*21+high+10));
   say("Ajuste confirmado por la Sonos");
  }else say("Cambió el ajuste. Revisa los valores");
 }
 high=oldH;bass=oldB;preset=6;
 for(int i=0;i<6;i++)if(values[i][0]==bass&&values[i][1]==high)preset=i;
}
void enter(){open=true;valid=false;preset=-1;start();}
void tap(int x,int y){
 if(y<95&&x<248){open=false;return;}
 if(busy)return;
 if(!valid||!supported()){if(y>340)start();return;}
 if(y>=132&&y<331&&x>=66){
  int i=(x-66)/288+4*((y-132)/98);
  if(i>6||x>=1218)return;
  preset=i;
  if(i<6){bass=values[i][0];high=values[i][1];}
  else{int n=prefs.getUShort("tono",uint16_t((oldB+10)*21+oldH+10));bass=n/21-10;high=n%21-10;}
 }else if(y>=356&&y<566&&x>=251&&x<1216){
  int &v=y<461?bass:high;
  v=x<354?std::max(-10,v-1):x>1101?std::min(10,v+1):constrain(int(roundf((x-732)/34.f)),-10,10);preset=6;
 }else if(y>590&&x>=952)start(true);
}
}
