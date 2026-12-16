#include <M5Unified.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <vector>
#include <algorithm>
#include "catalog.h"
#include "servidor.h"

using std::vector;

constexpr int PAGE=7, ROW_TOP=169, ROW_H=66;
constexpr uint32_t BG=0x101216, PANEL=0x191D23,KEY=0x292F37,EDGE=0x353A42,
 IVORY=0xF5F2EA, FADE=0xA6ABB6, HOT=0xDFFF57, MINT=0x91E3C1, DARK=0x141617;
M5Canvas c(&M5.Display),art(&M5.Display);
extern const unsigned char tipo20[],tipo26[],tipo32[],tipo40[];
lgfx::PointerWrapper fuenteDatos[4];
lgfx::VLWfont fuente[4];
void cargarFuentes(){
 const uint8_t *bytes[]={tipo20,tipo26,tipo32,tipo40};
 for(int i=0;i<4;i++){fuenteDatos[i].set(bytes[i]);fuente[i].loadFont(&fuenteDatos[i]);}
}
Preferences prefs;
String host=servidor::inicial, account, selected, fsId, token;
bool verified=false;
String statusMsg="Buscando red", songTitle, songArtist, songAlbum, artUrl, playerName;
int vol=-1,elapsed=0,duration=0;
bool playing=false,online=false,artOk=false,dirty=true,dim=false,clockDirty=false,pageDirty=true;
unsigned long lastTouch=0,polled=0,tick=0;
enum View {BROWSE, SPEAKERS, SETTINGS, TYPE, DETAIL, COVERS, DISCO};
enum Input {SEARCH,USER,PASS,SSID,WIFIKEY,ADDRESS};
enum Action {CHECK,LOGIN,REFRESH,LIBRARY,CHILD,PLAY,CONTROL,SETUP,PICTURE,QUEUE,APPEND,GETTONE,SETTONE,COUNTALB,PAGEALB,THUMB,TRACKCOUNT};
struct Item {String name, sub, uri, id, prov; int n=-1;};
struct Job {Action what; String cmd,body,server,bearer; int tag=0;};
struct Reply {Job job; int code=0; JsonDocument doc; String bytes;};
QueueHandle_t pending,complete;
vector<Item> speakers,remote;
vector<int> hits;
View view=BROWSE,backView=BROWSE;
Input input=SEARCH;
String query,field,ssid,pass,notice;
bool net=false,shift=false,sym=false,waiting=false,setupAvailable=false;
bool options=false,indexChanged=false,liveDetail=false;
uint32_t catalogChecked=0;
int kind=3,offset=0,detailOffset=0,detailKind=0;
int gen=0,queued=0;
Item parent,active;
vector<uint16_t> pendingTracks;
String pendingPlayer;
int nextTrack=0,queueLength=-1;
uint32_t queueCheck=0;
void cancelList(){pendingTracks.clear();pendingPlayer="";nextTrack=0;queueLength=-1;}
unsigned long noticeTime=0;
const char *kinds[]={"Artistas","Álbumes","Canciones","Listas"};
const char *domains[]={"artists","albums","tracks","playlists"};
const Group *groups[]={artists,albums,nullptr,lists};
const char *fieldNames[]={"Buscar","Usuario de Music Assistant","Contraseña de Music Assistant","Nombre de Wi-Fi (2.4 GHz)","Contraseña de Wi-Fi","IP local del NAS"};
String url(){return "http://"+host+":8095";}
String fmt(int n){char b[24];snprintf(b,sizeof b,"%d:%02d",n/60,n%60);return b;}
String val(JsonVariantConst j){return j.isNull()?String():j.as<String>();}
void say(String s){notice=s;noticeTime=millis();dirty=true;}
String fold(String s){
 s.toLowerCase();
 const char *a[]={"á","à","ä","â","é","è","ë","ê","í","ì","ï","î","ó","ò","ö","ô","ú","ù","ü","û","ñ","ç","Á","É","Í","Ó","Ú","Ñ","’"};
 const char *b="aaaaeeeeiiiioooouuuuncaeioun'";
 if(s.indexOf((char)0xc3)>=0 || s.indexOf((char)0xe2)>=0)
 for(int i=0;i<int(sizeof(a)/sizeof(a[0]));i++)s.replace(a[i],String(b[i]));
 return s;
}
void dropChar(String &s){int n=s.length()-1;if(n<0)return;while(n>0&&((s[n]&192)==128))--n;s.remove(n);}

char **searchKey[4]={};
uint16_t *artistIndex=nullptr;
uint32_t artistHash(const char* p){
 uint32_t h=2166136261u;while(*p)h=(h^uint8_t(*p++))*16777619u;return h;
}
constexpr int HASH_SIZE=16384;
int countOf(int k){return k==0?nartists:k==1?nalbums:k==2?nsongs:nlists;}
void buildKeys(){
 if(nartists<HASH_SIZE)artistIndex=(uint16_t*)ps_calloc(HASH_SIZE,sizeof(uint16_t));
 for(int k=0;k<4;k++){
  int total=countOf(k);
  searchKey[k]=(char**)ps_calloc(total,sizeof(char*));
  // Folded strings share one memory arena per category.
  size_t available=0;
  for(int i=0;i<total;i++)available+=1+strlen(pool+(k==2?songs[i].name:groups[k][i].name));
  char *next=(char*)ps_malloc(available);
  for(int i=0;i<total;i++){
   if(i%1000==0)delay(1);
   String s=k==2?String(pool+songs[i].name):String(pool+groups[k][i].name);
   s=fold(s);size_t len=s.length()+1;
   char *p=next&&len<=available?next:(char*)ps_malloc(len);
   if(!p)continue;
   if(p==next){next+=len;available-=len;}
   memcpy(p,s.c_str(),len);searchKey[k][i]=p;
   if(!k&&artistIndex){
    uint32_t j=artistHash(p)&(HASH_SIZE-1);
    while(artistIndex[j])j=(j+1)&(HASH_SIZE-1);
    artistIndex[j]=i+1;
   }
  }
 }
}
Item localSong(int i){
 const auto &t=songs[i];Item r;r.n=i;r.name=pool+t.name;r.sub=pool+t.artist;r.id=pool+t.album;return r;
}
Item localRow(int i){
 if(kind==2)return localSong(i);
 auto &g=groups[kind][i]; Item r;r.n=i;r.name=pool+g.name;r.sub=pool+g.sub;
 if(!g.count){if(!r.sub.length())r.sub="Music Assistant";return r;}
 if(r.sub.length())r.sub+="  /  ";
 r.sub+=String(g.count)+(g.count==1?" pista":" pistas");return r;
}
String trackURI(int i){
 const auto &s=songs[i];return fsId+"://track/"+(pool+s.folder)+(s.folder?"/":"")+(pool+s.file);
}
uint32_t *initials[4]={};
String lastLocal;
int exactLocal=-1;
int rankKey(const char* text,const char* q,int size){
 if(!text)return 0;
 for(const char *p=text;*p;p++){
  if((p==text||!isalnum((unsigned char)p[-1]))&&*p==*q&&!strncmp(p,q,size)){
   if(!p[size])return p==text?4:3;
   if(!isalnum((unsigned char)p[size]))return 3;
   return p==text?2:1;
  }

 }
 return 0;
}
void indexGroups(){
 for(int k=0;k<4;k++){
  initials[k]=(uint32_t*)ps_calloc(countOf(k),sizeof(uint32_t));
  if(initials[k])for(int i=0;i<countOf(k);i++){
   const char* s=searchKey[k][i];uint32_t bits=0;
   if(s)for(auto p=s;*p;p++)if(p==s||!isalnum((unsigned char)p[-1]))bits|=1u<<(*p&31);
   initials[k][i]=bits;
  }
 }
}
int findArtist(const String &q){
 if(q.isEmpty())return -1;
 if(artistIndex){
  uint32_t j=artistHash(q.c_str())&(HASH_SIZE-1);
  while(artistIndex[j]){
   int id=artistIndex[j]-1;if(!strcmp(searchKey[0][id],q.c_str()))return id;
   j=(j+1)&(HASH_SIZE-1);
  }
  return -1;
 }
 for(int i=0;i<nartists;i++)if(searchKey[0][i]&&!strcmp(searchKey[0][i],q.c_str()))return i;
 return -1;
}
vector<int> albumIndices(int idx){
 auto &a=discography[idx];
 return vector<int>(members+a.start,members+a.start+a.count);
}
void filterLocal(){
 hits.clear();String q=fold(query);q.trim();
 if(q!=lastLocal){exactLocal=findArtist(q);lastLocal=q;}
 if(!q.length()){
  hits.resize(countOf(kind));for(int i=0;i<countOf(kind);i++)hits[i]=i;return;
 }
 if(exactLocal>=0&&kind!=3){
  if(!kind)hits.push_back(exactLocal);
  else if(kind==1){auto ids=albumIndices(exactLocal);hits.insert(hits.end(),ids.begin(),ids.end());}
  else {auto &a=artists[exactLocal];for(int j=0;j<a.count;j++)hits.push_back(members[a.start+j]);}
  return;
 }
 static vector<uint16_t> buckets[3];
 for(auto &b:buckets)b.clear();
 uint32_t bit=1u<<(q[0]&31);
 for(int i=0;i<countOf(kind);i++){
  if(initials[kind]&&!(initials[kind][i]&bit))continue;
  int score=rankKey(searchKey[kind][i],q.c_str(),q.length());
  if(score==4)hits.push_back(i);else if(score)buckets[score-1].push_back(i);
 }
 for(int j=2;j>=0;j--)hits.insert(hits.end(),buckets[j].begin(),buckets[j].end());
}
#include "sonido.h"
void worker(void*){
 for(;;){
  Job *p=nullptr;if(!xQueueReceive(pending,&p,portMAX_DELAY))continue;
  Reply *r=new Reply;r->job=*p;delete p;Job &j=r->job;
  if(j.what==CHECK){
   if(j.cmd!="mdns"&&servidor::verificar(j.server,r->doc))r->code=200;
   else{
    r->bytes=servidor::buscar();
    if(r->bytes.length()&&servidor::verificar("http://"+r->bytes+":8095",r->doc))r->code=200;
   }
   xQueueSend(complete,&r,portMAX_DELAY);continue;
  }
  if(j.what==GETTONE||j.what==SETTONE){sonido::request(*r);xQueueSend(complete,&r,portMAX_DELAY);continue;}
  // HTTPClient can retain the borrowed socket after end() when the peer closes first.
  WiFiClient sock;HTTPClient http;http.setConnectTimeout(3500);http.setTimeout(j.what==PLAY?26000:13500);http.useHTTP10(true);
  const char *fields[]={"Date"};http.collectHeaders(fields,1);
  String path=j.what==LOGIN?"/auth/login":(j.what==PICTURE||j.what==THUMB)?j.cmd:"/api";
  if(WiFi.status()==WL_CONNECTED && http.begin(sock,j.server+path)){
   http.addHeader("Content-Type","application/json");
   if(j.bearer.length()&&j.what!=LOGIN)http.addHeader("Authorization","Bearer "+j.bearer);
   r->code=(j.what==PICTURE||j.what==THUMB)?http.GET():http.POST(j.body);
   if(r->code==200&&time(nullptr)<1700000000){
    struct tm dt={};String date=http.header("Date");
    if(strptime(date.c_str(),"%a, %d %b %Y %H:%M:%S GMT",&dt)){
     struct timeval t={mktime(&dt),0};settimeofday(&t,nullptr);
    }
   }
   if(r->code==200&&http.getSize()<5300000){
    String buf=http.getString();
    if((j.what==PICTURE||j.what==THUMB))r->bytes=std::move(buf);
    else if(buf.length()&&buf!="null"){
     DeserializationError err;
     if(j.what==REFRESH||j.what==QUEUE){
      JsonDocument filter;
      if(j.what==REFRESH){
       auto p=filter[0].to<JsonObject>();
       for(auto k:{"player_id","name","display_name","type","available","enabled","provider","volume_level","playback_state","state","elapsed_time","elapsed_time_last_updated"})p[k]=true;
       p["device_info"]["ip_address"]=true;p["device_info"]["model"]=true;
       p["output_protocols"][0]["name"]=true;p["output_protocols"][0]["available"]=true;
       for(auto k:{"title","artist","album","duration","image_url","elapsed_time"})p["current_media"][k]=true;
      }else{
       filter["active"]=true;filter["items"]=true;filter["current_index"]=true;
       filter["current_item"]["media_item"]["name"]=true;
      }
      err=deserializeJson(r->doc,buf,DeserializationOption::Filter(filter));
     }else if(j.what==CHILD||j.what==LIBRARY||j.what==PAGEALB){
      JsonDocument filter;
      auto shape=[](JsonObject o){
       for(auto k:{"name","uri","media_type","item_id","provider","owner"})o[k]=true;
       o["artists"][0]["name"]=true;
      };
      if(j.cmd=="music/search"){for(auto k:domains)shape(filter[k][0].to<JsonObject>());}
      else {shape(filter[0].to<JsonObject>());if(j.what==PAGEALB){
       filter[0]["metadata"]["images"][0]["type"]=true;
       filter[0]["metadata"]["images"][0]["proxy_id"]=true;
      }}
      err=deserializeJson(r->doc,buf,DeserializationOption::Filter(filter));
     }else err=deserializeJson(r->doc,buf);
     if(err)r->code=-10;
    }
   }else if(r->code==200)r->code=-11;
   http.end();
  }
  j.body.clear();j.bearer.clear();
  xQueueSend(complete,&r,portMAX_DELAY);
 }
}
bool submit(Action a,String cmd="",JsonDocument args=JsonDocument(),int tag=0){
 if(WiFi.status()!=WL_CONNECTED){if(a!=REFRESH&&a!=CHECK)say("Conecta la Tab5 a Wi-Fi en Ajustes");return false;}
 if(a!=CHECK&&!verified){if(a!=REFRESH)say("Buscando Music Assistant");return false;}
 if(a!=CHECK&&a!=LOGIN&&!token.length()){view=SETTINGS;say("Vincula Music Assistant");return false;}
 Job *j=new Job{a,cmd,"",url(),(a==CHECK||a==LOGIN)?String():token,tag};
 if(a==LOGIN)serializeJson(args,j->body);
 else if(a!=CHECK&&a!=PICTURE&&a!=THUMB){
  JsonDocument d;d["command"]=cmd;d["message_id"]="tab5";if(!args.isNull())d["args"]=args;
  serializeJson(d,j->body);
 }
 if(!(a==PLAY?xQueueSendToFront(pending,&j,0):xQueueSend(pending,&j,0))){delete j;say("Espera un momento");return false;}
 ++queued;return true;
}
bool polling=false,refreshAgain=false;
// También se usa al arrancar antes de recibir la primera lista del NAS.
void addOfflineMove(){
 if(!sonido::target[0])return;
 Item move;move.id=sonido::target;move.name="Sonos Move";
 if(selected.isEmpty())selected=move.id;
 speakers.insert(speakers.begin(),std::move(move));
 sonido::valid=false;
}
void poll(){
 if(polling){refreshAgain=true;return;}
 polled=millis();
 if(!verified||!token.length()){polling=submit(CHECK);return;}
 JsonDocument d;d["return_unavailable"]=false;
 polling=submit(REFRESH,"players/all",d);
}
void providers(){submit(SETUP,"providers");}
void connectAccount(){
 if(!account.length()||!pass.length()){say("Escribe usuario y contraseña");return;}
 JsonDocument j;j["provider_id"]="builtin";j["device_name"]="Andross Tab5";
 j["credentials"]["username"]=account;j["credentials"]["password"]=pass;pass="";field="";
 if(submit(LOGIN,"",j))say("Vinculando...");
}
// The NAS search result is shared across tabs. Discard stale work if the
// user navigates before a reply comes back.
vector<Item> found[4],discRows;
String cachedQ;
bool smart=false,insideArtist=false;
Item artistRoot;
int discOffset=0;
bool paged(){return net&&view==BROWSE&&!query.length();}
Item remoteItem(JsonVariant v){
 Item it;it.name=val(v["name"]);it.uri=val(v["uri"]);it.id=val(v["item_id"]);it.prov=val(v["provider"]);
 it.sub=val(v["artists"][0]["name"]);if(!it.sub.length())it.sub=val(v["owner"]);
 if(!it.uri.length())it.uri=it.prov+"://"+val(v["media_type"])+"/"+it.id;
 return it;
}
bool exactNet(){
 return query.length()&&cachedQ==query&&!found[0].empty()&&fold(found[0][0].name)==fold(query);
}
void fillResults(){
 if(smart){
  if(exactNet())kind=0;
  else if(found[kind].empty())for(int i=0;i<4;i++)if(!found[i].empty()){kind=i;break;}
 }
 smart=false;
 if(exactNet()&&(kind==1||kind==2)){
  JsonDocument d;d["item_id"]=found[0][0].id;d["provider_instance_id_or_domain"]=found[0][0].prov;
  waiting=submit(CHILD,kind==1?"music/artists/artist_albums":"music/artists/artist_tracks",d,gen);
 }else remote=found[kind];
}
void acceptSearch(JsonDocument &d){
 cachedQ=query;String q=fold(query);
 for(int k=0;k<4;k++){
  found[k].clear();vector<Item> other[3];
  for(JsonVariant v:d[domains[k]].as<JsonArray>()){
   Item i=remoteItem(v);auto n=fold(i.name);
   int score=rankKey(n.c_str(),q.c_str(),q.length());
   if(score==4)found[k].push_back(i);else if(score)other[score-1].push_back(i);
  }
  if(k==0&&!found[k].empty())continue;
  for(int j=2;j>=0;j--)found[k].insert(found[k].end(),other[j].begin(),other[j].end());
 }
 fillResults();
}
void listPage(){
 pageDirty=true;++gen;remote.clear();insideArtist=false;discRows.clear();waiting=false;dirty=true;
 if(!net){
  filterLocal();
  if(smart&&exactLocal>=0&&kind!=0){kind=0;filterLocal();}
  else if(smart&&query.length()&&hits.empty()){
   int before=kind;
   for(int j=0;j<4;j++){kind=j;filterLocal();if(hits.size())break;}
   if(hits.empty())kind=before;
  }
  smart=false;return;
 }
 JsonDocument d;
 if(query.length()){
  if(cachedQ==query){fillResults();return;}
  d["search_query"]=query;d["limit"]=80;d["library_only"]=true;
  for(auto name:{"artist","album","track","playlist"})d["media_types"].add(name);
  waiting=submit(LIBRARY,"music/search",d,gen);return;
 }
 smart=false;
 d["limit"]=PAGE+1;d["offset"]=offset;
 waiting=submit(LIBRARY,String("music/")+domains[kind]+"/library_items",d,gen);
}
// El índice y las consultas en vivo apuntan al mismo NAS. Si hay nuevas
// pistas se consulta el servidor al navegar, sin cambiar la vista en uso.
void selectKind(int k){
 liveDetail=false;net=indexChanged&&online&&k!=3;
 smart=false;kind=k;offset=0;view=BROWSE;listPage();
}
int rowCount(){
 if(view==SPEAKERS)return speakers.size();
 if(view==DISCO)return discRows.size();
 if(net)return remote.size();
 if(view==DETAIL)return groups[detailKind][parent.n].count;
 return hits.size();
}
int &start(){return view==DISCO?discOffset:view==DETAIL?detailOffset:offset;}
Item row(int pos){
 if(view==SPEAKERS)return speakers[pos];
 if(view==DISCO)return discRows[pos];
 if(net)return remote[pos];
 if(view==DETAIL)return localSong(members[groups[detailKind][parent.n].start+pos]);
 return localRow(hits[pos]);
}
void artistAlbums(Item it){
 pageDirty=true;
 artistRoot=it;discOffset=0;discRows.clear();insideArtist=true;view=DISCO;dirty=true;
 if(net){
  JsonDocument d;d["item_id"]=it.id;d["provider_instance_id_or_domain"]=it.prov;
  waiting=submit(CHILD,"music/artists/artist_albums",d,++gen);return;
 }
 for(int i:albumIndices(it.n)){
  auto &g=albums[i];Item a;a.n=i;a.name=pool+g.name;
  a.sub=fold(pool+g.sub)==searchKey[0][it.n]?it.name:String("Participación · ")+(pool+g.sub);
  if(g.count)a.sub+="  /  "+String(g.count)+" pistas";
  discRows.push_back(a);
 }
}
void showGroup(Item it,int k){
 if(!net&&it.n>=0){
  const auto &g=groups[k][it.n];
  if(!g.count&&g.serverId){
   if(!online){say("Conecta el NAS para abrir este elemento");return;}
   it.prov="library";it.id=String(g.serverId);
   it.uri=String("library://")+(k==3?"playlist":k==1?"album":"artist")+"/"+it.id;
   liveDetail=true;net=true;
  }
 }
 pageDirty=true;
 parent=it;detailKind=k;detailOffset=0;view=DETAIL;dirty=true;
 if(!net)return;
 remote.clear();++gen;JsonDocument d;d["item_id"]=it.id;d["provider_instance_id_or_domain"]=it.prov;
 String cmd=k==0?"music/artists/artist_tracks":k==1?"music/albums/album_tracks":"music/playlists/playlist_tracks";
 waiting=submit(CHILD,cmd,d,gen);
}
void goBack(){
 pageDirty=true;
 if(liveDetail){liveDetail=false;net=false;waiting=false;remote.clear();++gen;}
 if(view==DETAIL&&insideArtist){
  ++gen;waiting=false;view=DISCO;dirty=true;
  if(net&&discRows.empty())artistAlbums(artistRoot);
  return;
 }
 bool reload=net&&(view==DETAIL||view==DISCO);
 view=BROWSE;dirty=true;insideArtist=false;
 if(reload)listPage();
}
bool ready(){
 if(!servidor::id[0]){say("Demo sin audio");return false;}
 if(!token.length()){view=SETTINGS;say("Vincula Music Assistant para escuchar");return false;}
 if(sonido::waitingForMove()){say("Sonos Move sin conexión · Reintentando");return false;}
 if(!selected.length()||!playerName.length()){view=SPEAKERS;offset=0;poll();say("Elige una bocina disponible");return false;}
 return true;
}
void playAt(int pos,bool shuffle=false){
 if(!ready())return;
 cancelList();JsonDocument d;d["queue_id"]=selected;d["option"]="replace";d["shuffle"]=shuffle&&net;
 if(net){
  if(view==DETAIL&&detailKind!=0){
   d["media"]=parent.uri;
   if(!shuffle&&pos>0)d["start_item"]=row(pos).uri;
  }else if(view==DETAIL){
   JsonArray seq=d["media"].to<JsonArray>();
   for(int i=pos;i<rowCount()&&i<pos+100;i++)seq.add(row(i).uri);
  }else d["media"]=row(pos).uri;
 }else{
  if(!fsId.length()){providers();view=SETTINGS;say("Configura archivos locales en Music Assistant");return;}
  JsonArray seq=d["media"].to<JsonArray>();
  int total=rowCount();
  pendingPlayer=selected;
  pendingTracks.reserve(total-pos);
  if(view==DETAIL){
   auto &group=groups[detailKind][parent.n];
   pendingTracks.insert(pendingTracks.end(),members+group.start+pos,members+group.start+total);
  }else pendingTracks.insert(pendingTracks.end(),hits.begin()+pos,hits.end());
  if(shuffle)for(int i=pendingTracks.size()-1;i>0;i--)std::swap(pendingTracks[i],pendingTracks[random(i+1)]);
  while(nextTrack<(int)pendingTracks.size()&&nextTrack<25)seq.add(trackURI(pendingTracks[nextTrack++]));
  if(nextTrack==(int)pendingTracks.size())cancelList();
 }
 active=row(pos);
 if(submit(PLAY,"player_queues/play_media",d))say("Enviando a "+playerName);else cancelList();
}
void control(String what,int v=-1){
 if(!ready())return;
 JsonDocument d;d["player_id"]=selected;
 if(what=="volume_set")d["volume_level"]=v;
 if(what=="seek")d["position"]=v;
 if(submit(CONTROL,"players/cmd/"+what,d)){
  if(what=="volume_set")vol=v;
  else if(what=="seek"){elapsed=v;tick=millis();}
  else if(what=="play_pause"){playing=!playing;tick=millis();}
  else say(what=="next"?"Siguiente canción":"Canción anterior");
  dirty=true;
 }
}
void providerSetup(Reply &r){
 fsId="";
 for(JsonVariant v:r.doc.as<JsonArray>()){
  if(val(v["domain"])=="filesystem_local"&&val(v["instance_id"])==localConfig::source&&(v["available"]|true)){
   fsId=localConfig::source;break;
  }
 }
 setupAvailable=!fsId.length();
}
void imageRequest(String image){
 if(image==artUrl)return;
 artUrl=image;artOk=false;
 int pos=image.indexOf("/imageproxy/");
 if(pos<0)return;
 String path=image.substring(pos);int q=path.indexOf('?');if(q>=0)path.remove(q);
 if(path.length()>180||path.indexOf("..")>=0)return;
 submit(PICTURE,path+"?size=256&fmt=jpeg");
}
namespace covers {void receive(Reply& r);}
void reply(Reply &r){
 --queued;auto &d=r.doc;Action a=r.job.what;
 if(a==REFRESH||a==CHECK){
  polling=false;
  if(refreshAgain){refreshAgain=false;polled=millis()-4500;}
 }
 if(a!=QUEUE&&a!=APPEND)dirty=true;
 if(a==GETTONE||a==SETTONE){sonido::receive(r);return;}
 if(r.job.server!=url())return;
 if(a==CHECK){
  if(WiFi.status()!=WL_CONNECTED)return;
  verified=r.code==200;
  online=false;
  if(!verified){statusMsg="Buscando NAS";Serial.println("SERVIDOR sin respuesta");return;}
  if(r.bytes.length()&&host!=r.bytes){host=r.bytes;prefs.putString("host",host);}

  if(!token.length()){online=true;statusMsg=(d["onboard_done"]|false)?"Vincular cuenta":"Configura el NAS";return;}
  statusMsg="Conectando";poll();providers();return;
 }
 if(a==PAGEALB||a==COUNTALB||a==THUMB){covers::receive(r);return;}
 if(a==TRACKCOUNT){
  if(r.code==200&&d.as<int>()>0){
   indexChanged=d.as<int>()!=nsongs;
   if(indexChanged)cachedQ="";
  }
  return;
 }
 if(a==LIBRARY||a==CHILD){if(r.job.tag!=gen)return;waiting=false;pageDirty=true;}
 if(r.code<200||r.code>=300){
  if(a==REFRESH&&(r.code<=0||r.code==404)){verified=false;online=false;statusMsg="Buscando NAS";return;}
  if(a==PLAY||a==APPEND)cancelList();
  if(a==PICTURE)return;
  if(a==CONTROL)polled=millis()-4300;
  if(r.code==401){token="";prefs.remove("token");statusMsg="Inicia sesión";if(a==LOGIN)say("Revisa tu usuario y contraseña");}
  else if(r.code==503||r.code==403){statusMsg="Revisa la cuenta";say("Revisa el acceso a Music Assistant");}
  else if(r.code<=0){online=false;statusMsg="NAS sin respuesta";if(a!=CHECK&&a!=REFRESH)say("Sin respuesta del NAS");}
  else say("Music Assistant · error "+String(r.code));
  Serial.printf("RESP %d %d\n",int(a),r.code);return;
 }
 online=true;
 if(a==LOGIN){
  token=val(d["token"]);if(!token.length()){say("No se pudo iniciar sesión");return;}
  prefs.putString("token",token);prefs.putString("user",account);
  statusMsg="Conectado";view=SPEAKERS;offset=0;poll();providers();say("Elige una bocina");return;
 }
 if(a==QUEUE){
  if(selected!=pendingPlayer||pendingPlayer.isEmpty()||!playing||!d["active"].as<bool>())return;
  int n=d["items"]|0;int pos=d["current_index"]|-1;
  if(n<=0||pos<0||pos>=n)return;
  if(queueLength<0)queueLength=n;
  if(n!=queueLength){cancelList();return;}
  if(n-pos>8)return;
  String key=fold(val(d["current_item"]["media_item"]["name"]));
  bool matched=false;
  for(int i=std::max(0,nextTrack-32);i<nextTrack;i++){
   if(fold(pool+songs[pendingTracks[i]].name)==key){matched=true;break;}
  }
  if(!matched){cancelList();return;}
  JsonDocument args;args["queue_id"]=selected;args["option"]="add";auto ar=args["media"].to<JsonArray>();
  int end=std::min((int)pendingTracks.size(),nextTrack+25);
  for(int i=nextTrack;i<end;i++)ar.add(trackURI(pendingTracks[i]));
  if(submit(APPEND,"player_queues/play_media",args,end))queueCheck=millis();
  return;
 }
 if(a==APPEND){
  if(r.job.tag>nextTrack&&r.job.tag<=(int)pendingTracks.size()){nextTrack=r.job.tag;queueLength=-1;if(nextTrack>=(int)pendingTracks.size())cancelList();}return;
 }
 if(a==SETUP){providerSetup(r);return;}
 if(a==REFRESH){
  statusMsg="Conectado";speakers.clear();playerName="";sonido::address="";
  sonido::moveAvailable=false;
  for(JsonVariant v:d.as<JsonArray>()){
   if(!(v["available"]|true)||!(v["enabled"]|true))continue;
   Item p;p.id=val(v["player_id"]);p.name=val(v["name"]);if(p.name.isEmpty())p.name=val(v["display_name"]);
   p.sub=val(v["provider"]);if(!p.id.length())continue;
   if(p.id==sonido::target){
    if(sonido::moveAvailable)continue;
    sonido::moveAvailable=true;
    if(p.name.isEmpty())p.name="Sonos Move";
    if(selected.isEmpty())selected=p.id;
    speakers.insert(speakers.begin(),p);
   }else speakers.push_back(p);
   if(p.id!=selected)continue;
   if(p.id==sonido::target&&p.sub=="sonos")sonido::address=val(v["device_info"]["ip_address"]);
   playerName=p.name;vol=v["volume_level"]|-1;
   playing=val(v["playback_state"])=="playing"||val(v["state"])=="playing";
   auto m=v["current_media"];songTitle=val(m["title"]);songArtist=val(m["artist"]);songAlbum=val(m["album"]);
   duration=m["duration"]|0;elapsed=int(v["elapsed_time"].isNull()?m["elapsed_time"].as<float>():v["elapsed_time"].as<float>());
   double now=time(nullptr),stamp=v["elapsed_time_last_updated"].as<double>();
   if(playing&&stamp>0&&now>stamp&&now-stamp<86400)elapsed+=int(now-stamp);
   tick=millis();imageRequest(val(m["image_url"]));
  }
  if(!sonido::moveAvailable)addOfflineMove();
  if(view==SPEAKERS&&offset>=int(speakers.size()))offset=0;
  if(playerName.isEmpty()){vol=-1;playing=false;songTitle="";songArtist="";songAlbum="";duration=0;elapsed=0;imageRequest("");}
  return;
 }
 if(a==LIBRARY||a==CHILD){
  if(r.job.cmd=="music/search"){acceptSearch(d);return;}
  auto &rows=view==DISCO?discRows:remote;rows.clear();
  for(JsonVariant v:d.as<JsonArray>())rows.push_back(remoteItem(v));
  return;
 }
 if(a==PICTURE){
  if(r.bytes.length()>16&&artUrl.indexOf(r.job.cmd.substring(0,r.job.cmd.indexOf('?')))>=0){
   art.fillScreen(PANEL);artOk=art.drawJpg((const uint8_t*)r.bytes.c_str(),r.bytes.length(),0,0,256,256,0,0,1,1,lgfx::datum_t::middle_center);
  }return;
 }
 if(a==PLAY)say("Enviado a "+playerName);
 if(a!=CONTROL||!queued)poll();else polled=millis()-4201;
}

M5Canvas *target=&c;
// Decode VLW metrics once. Blend the glyph mask directly into the landscape
// RGB565 sprite instead of asking the display driver to read each pixel.
namespace lettering {
struct Glyph {const uint8_t* mask;uint16_t code;int8_t dx,dy;uint8_t w,h,advance;};
Glyph glyphs[4][210];uint16_t count[4];
int baseline[4];
uint32_t word(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
void init(){
 const uint8_t *bytes[]={tipo20,tipo26,tipo32,tipo40};
 for(int i=0;i<4;i++){
  auto b=bytes[i];int n=word(b);auto mask=b+24+n*28;
  baseline[i]=int(word(b+16))-int(word(b+8))/2;
  count[i]=std::min(n,210);
  for(int j=0;j<count[i];j++){
   auto p=b+24+j*28;auto& g=glyphs[i][j];
   g={mask,uint16_t(word(p)),int8_t(word(p+20)),int8_t(word(p+16)),uint8_t(word(p+8)),uint8_t(word(p+4)),uint8_t(word(p+12))};
   mask+=g.w*g.h;
  }
 }
}
int decode(const uint8_t*& p){
 int n=*p++;if(n<128)return n;
 int k=n>=240?3:n>=224?2:1;n&=127>>(k+1);
 while(k--){if((*p&192)!=128)return '?';n=n*64+(*p++&63);}return n;
}
int find(int f,int n){
 if(n>=33&&n<=126)return n-33;
 if(n==32||n==160)return -1;
 if(n>=161&&n<=255)return n-161+94;
 for(int j=189;j<count[f];j++)if(glyphs[f][j].code==n)return j;
 return '?'-33;
}
__attribute__((optimize("O3"))) void print(const String& s,int cx,int cy,int width,uint32_t color,int f,bool middle){
 uint8_t ids[196];int len=0,total=0,space=(f==0?5:f==1?7:f==2?8:10);
 const uint8_t* p=(const uint8_t*)s.c_str();
 auto advance=[&](int id){return id==255?space:int(glyphs[f][id].advance);};
 while(*p){
  uint8_t id=find(f,decode(p));int w=advance(id);
  if(total+w>width||len>=192){
   int extra=advance('.'-33)*3;
   while(len&&total+extra>width)total-=advance(ids[--len]);
   for(int i=0;i<3;i++)ids[len++]='.'-33;
   total+=extra;break;
  }
  ids[len++]=id;total+=w;
 }
 int x=cx-(middle?total/2:0),base=cy+baseline[f];
 uint32_t fg=((color>>8)&0xf800)|((color>>5)&0x7e0)|((color>>3)&31);
 uint32_t packed=(fg|(fg<<16))&0x07e0f81f;
 auto frame=(uint16_t*)target->getBuffer();
 for(int j=0;j<len;j++){
  if(ids[j]==255){x+=space;continue;}
  const auto& g=glyphs[f][ids[j]];int left=x+g.dx,top=base-g.dy;
  x+=g.advance;
  if(left<0||top<0||top+g.h>720||left+g.w>1280)continue;
  auto src=g.mask;
  for(int y=0;y<g.h;y++){
   auto dst=frame+(top+y)*1280+left;
   for(int i=0;i<g.w;i++){
    int v=*src++;if(!v)continue;
    if(v==255){dst[i]=__builtin_bswap16(fg);continue;}
    uint32_t bg=__builtin_bswap16(dst[i]);bg=(bg|(bg<<16))&0x07e0f81f;
    uint32_t q=(((packed-bg)*((v+4)>>3)>>5)+bg)&0x07e0f81f;
    dst[i]=__builtin_bswap16(uint16_t(q|(q>>16)));
   }
  }
 }
}
}
void txt(const String& s,int x,int y,int w,uint32_t col=IVORY,int sz=24,bool mid=false){
 lettering::print(s,x,y,w,col,sz==18?0:sz==24?1:sz==30?2:3,mid);
}
void box(int x,int y,int w,int h,uint32_t col,int r=14){target->fillRoundRect(x,y,w,h,r,col);}
void btn(String s,int x,int y,int w,int h,bool on=false,int size=24){
 box(x,y,w,h,on?HOT:KEY);txt(s,x+w/2,y+h/2,w-12,on?DARK:IVORY,size,true);
}
// Rotate the landscape RGB565 canvas onto the portrait DSI panel via the
// ESP32-P4 pixel accelerator. Keep normal M5GFX as a portable fallback.
#include <driver/ppa.h>
#include <lgfx/v1/platforms/esp32p4/Panel_DSI.hpp>
namespace panelFast {
ppa_client_handle_t handle=nullptr;
void *fb=nullptr;
int orientation=0;
uint32_t transfer=0;
bool blit(int x,int y,int w,int h){
 ppa_srm_oper_config_t s={};
 s.in.buffer=c.getBuffer();s.in.pic_w=1280;s.in.pic_h=720;
 s.in.block_offset_x=x;s.in.block_offset_y=y;s.in.block_w=w;s.in.block_h=h;
 s.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
 s.out.buffer=fb;s.out.buffer_size=1280*720*2;s.out.pic_w=720;s.out.pic_h=1280;
 s.out.block_offset_x=orientation==3?y:720-y-h;
 s.out.block_offset_y=orientation==3?1280-x-w:x;
 s.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
 s.scale_x=s.scale_y=1.0f;s.byte_swap=true;
 s.rotation_angle=orientation==3?PPA_SRM_ROTATION_ANGLE_90:PPA_SRM_ROTATION_ANGLE_270;
 s.mode=PPA_TRANS_MODE_BLOCKING;
 return ppa_do_scale_rotate_mirror(handle,&s)==ESP_OK;
}
void init(){
 auto base=M5.Display.panel();auto cfg=base->config();
 if(!base->getBus()||base->getBus()->busType()!=lgfx::bus_type_t::bus_dsi||
   cfg.panel_width!=720||cfg.panel_height!=1280)return;
 orientation=(M5.Display.getRotation()+cfg.offset_rotation)&3;
 if(orientation!=1&&orientation!=3)return;
 fb=static_cast<lgfx::Panel_DSI*>(base)->config_detail().buffer;
 if(!fb||!c.getBuffer())return;
 ppa_client_config_t p={};p.oper_type=PPA_OPERATION_SRM;p.max_pending_trans_num=1;
 if(ppa_register_client(&p,&handle)!=ESP_OK){handle=nullptr;return;}
 // Validate byte order, partial update offsets and rotation against the logical display.
 c.fillScreen(BG);c.fillRect(17,30,16,15,HOT);c.fillRect(57,47,20,12,MINT);
 if(!blit(0,0,96,64)||M5.Display.readPixel(20,32)!=c.readPixel(20,32)||
    M5.Display.readPixel(60,52)!=c.readPixel(60,52)){
   ppa_unregister_client(handle);handle=nullptr;
 }
}
}
void present(int x=0,int y=0,int w=1280,int h=720){
 uint32_t t=micros();
 if(!panelFast::handle||!panelFast::blit(x,y,w,h)){
  M5.Display.setClipRect(x,y,w,h);c.pushSprite(0,0);M5.Display.clearClipRect();
 }
 panelFast::transfer=micros()-t;
}
#include "visual.h"
#include "portadas.h"
namespace battery {
constexpr uint32_t LOW_COLOR=0xFF4141;
uint32_t sampledAt=0;
int bars=-1;
// -1: sin lectura, 0: reserva roja, 1..4: cuartos de carga.
constexpr int level(int percent){
 return percent<0||percent>100 ? -1 : percent<=10 ? 0 : (percent+24)/25;
}
bool sample(uint32_t now){
 sampledAt=now;
 int next=level(M5.Power.getBatteryLevel());
 if(next==bars)return false;
 bars=next;
 return true;
}
void draw(){
 uint32_t rim=bars==0?LOW_COLOR:FADE;
 box(24,27,52,28,rim,6);box(26,29,48,24,BG,4);
 box(78,35,4,12,rim,2);
 for(int i=0;i<4;i++){
  uint32_t color=bars==0&&i==0?LOW_COLOR:i<bars?HOT:EDGE;
  box(29+i*11,32,9,18,color,2);
 }
}
void idle(){
 uint32_t now=millis();
 if(now-sampledAt<30000 || now-lastTouch<500)return;
 if(sample(now)){draw();present(24,26,60,30);}
}
}
void logo(){
 battery::draw();
 txt("ANDROSS",95,41,166,IVORY,30);
 c.fillCircle(268,41,5,WiFi.status()==WL_CONNECTED?(online?MINT:HOT):FADE);
 box(289,13,62,56,KEY);
 constexpr int heights[]={12,24,36,20,28,12};
 for(int i=0;i<6;i++)box(300+i*7,41-heights[i]/2,4,heights[i],HOT,2);
 uint32_t ink=options?DARK:IVORY;
 box(363,13,62,56,options?HOT:KEY);
 for(int x:{-1,1})for(int y:{-1,1})c.fillCircle(394+x*11,41+y*11,4,ink);
 box(390,22,8,38,ink,2);box(375,37,38,8,ink,2);
 c.fillCircle(394,41,15,ink);c.fillCircle(394,41,7,options?HOT:KEY);
}
void progressLine(){
 int prog=duration>0?constrain(elapsed*330/duration,0,330):0;
 box(58,505,330,5,EDGE,2);if(prog)box(58,505,prog,5,HOT,2);c.fillCircle(58+prog,507,6,HOT);
 txt(fmt(elapsed),58,529,97,FADE,18);txt(duration?fmt(duration):"--:--",330,529,78,FADE,18);
}
void transport();
void sound(){
 box(22,88,403,609,PANEL,24);
 if(artOk)art.pushSprite(&c,95,112);
 else{
  int cx=223,cy=239;
  box(95,111,256,256,0x22272F,16);
  for(int i=0;i<23;i++){
   int x=163+i*5;
   uint32_t cl=i<6?0xF1FFAD:i<13?HOT:i<17?0xA2C636:0x657D26;
   c.drawEllipse(x,cy,43,101-(i%3),cl);
   c.drawEllipse(x+1,cy,43,101-(i%3),cl);
  }
  c.fillCircle(cx,cy,20,PANEL);c.fillCircle(cx,cy,6,IVORY);
 }
 txt(songTitle.length()?songTitle:"Elige una canción",223,407,355,IVORY,30,true);
 txt(songArtist.length()?songArtist:"Música del NAS",223,446,354,FADE,24,true);
 txt(!online?statusMsg:sonido::waitingForMove()?"Sonos Move · Sin conexión":songAlbum,223,477,350,FADE,18,true);
 progressLine();transport();
}
void transport(){
 c.fillSmoothCircle(223,587,40,HOT);
 if(playing){box(210,572,9,30,DARK,2);box(228,572,9,30,DARK,2);}
 else c.fillTriangle(214,570,214,604,240,587,DARK);
 c.fillTriangle(130,573,130,601,108,587,IVORY);box(103,572,5,30,IVORY,1);
 c.fillTriangle(316,573,316,601,338,587,IVORY);box(338,572,5,30,IVORY,1);
 btn("-",43,641,62,43);btn("+",340,641,62,43);
 box(126,660,141,5,EDGE,2);if(vol>0)box(126,660,vol*141/100,5,MINT,2);
 txt(vol<0?"--":String(vol),300,663,65,IVORY,18,true);
}
void glass(int x,int y){c.drawCircle(x,y,10,FADE);c.drawCircle(x,y,9,FADE);c.drawLine(x+6,y+7,x+15,y+16,FADE);c.drawLine(x+7,y+7,x+16,y+16,FADE);}
void optionsPanel(){
 txt("Opciones",457,48,590,IVORY,40);btn("Volver",1100,16,155,60);
 const char* titles[]={"Bocina","Ecualizador","Ajustes"};
 for(int i=0;i<3;i++){
  int y=103+i*129;
  bool disabled=i==1&&!sonido::supported();
  box(452,y,804,113,PANEL,18);
  txt(titles[i],483,y+37,685,disabled?FADE:IVORY,30);
  String info;
  if(!i)info=sonido::waitingForMove()?"Sonos Move · Sin conexión":playerName.length()?playerName:"Elegir salida";
  else if(i==1)info=disabled?"Disponible con la Sonos Move conectada":"Sonos Move · Graves, agudos y perfiles";
  else info="Wi-Fi, servidor y cuenta";
  txt(info,484,y+79,680,!i&&online&&playerName.length()?MINT:FADE,18);
  if(!disabled)txt(">",1212,y+55,52,HOT,30,true);
 }
 txt("Música del NAS",458,556,755,IVORY,24);
 txt(online?"Music Assistant · Conectado":statusMsg,459,600,755,online?MINT:FADE,18);
 txt(indexChanged?"Catálogo actualizado en el servidor":String(nsongs)+" canciones   /   "+String(nalbums)+" álbumes   /   "+String(nlists)+" listas",459,642,755,FADE,18);
}
int keyboardX(int j){return 26+j*112;}
const char* keyRows[2][3]={{"qwertyuiop","asdfghjkl","zxcvbnm"},{"1234567890","@#$%&*-_+",".,:;!?/"}};
const char *extras[]={"'","\"","(",")","=","[","]","<",">","\\","|","~","^"};
String keyName(int rowNo,int j){
 char ch=keyRows[sym][rowNo][j];if(shift&&!sym)ch=toupper(ch);
 return String(ch);
}
void *mainPlane=nullptr,*keyPlane=nullptr;
bool keyboardCached=false,inKeyPlane=false;
int fieldWidth=0;
void keyboard(bool typing=false){
 bool cached=keyboardCached&&inKeyPlane;
 int oldWidth=fieldWidth;
 if(!typing){
 btn("Volver",26,18,148,60);
 txt(input==SEARCH?String("Buscar · ")+kinds[kind]:String(fieldNames[input]),198,48,825,IVORY,30);
 btn("Borrar",1081,18,173,60);
 box(26,91,1228,76,PANEL);glass(60,126);
 }
 String v=field;
 if(input==PASS||input==WIFIKEY){v="";for(size_t i=0;i<field.length();i++)v+="*";}
 if(v.length()>58){int pos=v.length()-58;while((v[pos]&192)==128)pos++;v=v.substring(pos);}
 fieldWidth=std::min(1136,40+int(v.length())*38);
 if(typing){
  c.fillRect(88,104,std::max(oldWidth,fieldWidth)+8,52,PANEL);
  if(input==SEARCH&&!net)c.fillRect(26,178,1228,72,BG);
 }
 txt(v+"|",92,130,1136,IVORY,30);
 if(input==SEARCH&&!net){
  if(exactLocal>=0&&kind!=0){txt("Artista",32,213,195,MINT,24);btn(pool+artists[exactLocal].name,240,182,331,64,true,24);txt("Toca para ver sus álbumes",603,214,635,FADE,24);}
  else{txt(String(hits.size())+" resultados",32,213,201,MINT,18);
  for(int i=0;i<3&&i<(int)hits.size();i++)btn(localRow(hits[i]).name,240+i*341,182,331,64,false,18);}
 }else if(!typing)txt(input==SEARCH?"Pulsa Buscar para consultar Music Assistant":"Solo se conecta por la red local de casa.",34,215,1200,FADE);
 if(typing||cached)return;
 if(inKeyPlane)keyboardCached=true;
 for(int k=0;k<3;k++){
  int off=k==0?26:k==1?78:189;
  int n=strlen(keyRows[sym][k]);
  for(int j=0;j<n;j++)btn(keyName(k,j),off+j*112,268+k*108,103,96,shift&&!sym,30);
 }
 btn("<-",1147,268,107,96);
 btn(sym?"=":shift?"Ñ":"ñ",1087,376,167,96);
 btn(sym?"Más":shift?"ABC":"abc",26,484,154,96,shift);
 btn(sym?"'":"-",973,484,134,96);
 btn(sym?"\"":".",1116,484,138,96);
 btn(sym?"ABC":"123",26,592,196,102);
 btn("Espacio",233,592,673,102);
 btn(input==SEARCH?"Buscar":"Listo",917,592,337,102,true,30);
 if(sym&&shift){
  for(int i=0;i<10;i++)btn(extras[i],26+i*112,268,103,96,false,30);
  for(int i=0;i<3;i++)btn(extras[10+i],78+i*112,376,103,96,false,30);
 }
}
void settings(){
 txt("Ajustes",458,48,575,IVORY,40);btn("Volver",1104,16,151,58);
 txt(statusMsg,458,126,766,online?MINT:FADE,24);
 if(!servidor::id[0]){txt("Genera tu índice para conectar Music Assistant.",458,210,766,IVORY,24);return;}
 btn(WiFi.status()==WL_CONNECTED?"Wi-Fi   /   "+WiFi.SSID():"Configurar Wi-Fi",457,178,797,66);
 btn("NAS   /   "+host,457,256,797,66);
 txt("MUSIC ASSISTANT",461,358,340,FADE,18);
 txt(token.length()?"Sesión vinculada":"Sin vincular",878,358,370,token.length()?MINT:HOT,18);
 if(!token.length()){
  btn(account.isEmpty()?"Usuario":"Usuario   /   "+account,457,389,797,65);
  btn("Contraseña e iniciar sesión",457,468,797,68,true);
  txt("Usa la cuenta local de Music Assistant.",461,582,787,FADE);
  txt("Registro inicial en "+url(),461,626,786,FADE);
 }else{
  btn(fsId.length()?"Biblioteca conectada":"Revisar fuente de música",457,389,797,65,!fsId.length());
  btn("Actualizar bocinas",457,468,797,68);
  btn("Desvincular esta Tab5",457,554,797,64);
  txt("La música del NAS se lee sin modificarla.",461,655,789,FADE,18);
 }
}
// Preserve the buttons and row backgrounds between populated library pages.
void browse(bool rowsOnly=false,int reuse=0){
 bool list=view==BROWSE,details=view==DETAIL,disco=view==DISCO;
 if(!rowsOnly){
 if(list){
  if(reuse){
   c.fillRect(1034,16,222,68,BG);
   c.fillRect(452,106,804,54,BG);
  }
  bool canCover=kind==1&&token.length()&&(!query.length()||!(net?exactNet():exactLocal>=0));
  box(452,16,canCover?598:804,68,PANEL);glass(487,47);
  if(canCover)btn("Portadas",1061,16,195,68);
  txt(query.length()?String(kinds[kind])+" · "+query:String("Buscar en ")+kinds[kind],517,50,canCover?440:642,query.length()?IVORY:FADE);
  if(query.length())txt("×",canCover?1015:1216,48,44,HOT,30,true);
  for(int i=0;i<4;i++){
   int x=452+i*203;
   txt(kinds[i],x+94,129,192,kind==i?IVORY:FADE,24,true);
   if(kind==i)box(x+13,155,164,4,HOT,2);
  }
 }else{
  btn("Volver",453,18,154,60);
  txt(disco?artistRoot.name:details?parent.name:"Elige la bocina",630,47,624,IVORY,30);
  if(disco){btn("Álbumes",454,95,390,61,true);btn("Todas las canciones",857,95,395,61);}
  else if(details){btn("Reproducir",454,95,390,61,true);btn("Aleatorio",857,95,395,61);}
  else{
   txt("Salidas de Music Assistant",456,127,598,FADE,18);
   btn(polling?"Buscando...":"Actualizar",1055,95,197,60);
  }
 }
 }
 int total=rowCount(),first=paged()?0:start();
 if(!total){
  txt(waiting?"Consultando...":disco?"Sin álbumes · toca Todas las canciones":view==SPEAKERS?"Sin bocinas disponibles":query.length()?"Sin coincidencias":"Sin elementos",847,372,770,IVORY,30,true);
  if(!waiting&&!disco)txt(view==SPEAKERS?"Revisa Sonos y AirPlay en el NAS":query.length()?"Cambia de pestaña o prueba con menos letras":net?"Revisa la fuente de música":"Prueba con menos letras",847,423,762,FADE,24,true);
 }
 for(int k=0;k<PAGE && first+k<total;k++){
  int y=ROW_TOP+ROW_H*k;Item r=row(first+k);
  if(k<reuse)c.fillRect(526,y,710,63,k%2?BG:PANEL);
  else if(k%2==0)box(451,y,804,63,PANEL,10);
  bool picked=view==SPEAKERS&&r.id==selected;
  if(view==SPEAKERS&&r.id==sonido::target&&(!online||!sonido::moveAvailable)){
   txt("–",491,y+31,67,FADE,18,true);
   txt(r.name,536,y+20,655,FADE);
   txt(picked?"Sin conexión · Se reconectará automáticamente":"Sin conexión · Toca para elegirla al volver",537,y+47,650,FADE,18);
   if(picked)txt("*",1212,y+31,53,HOT,24,true);
   continue;
  }
  int num=start()+k+1;
  if(k>=reuse)txt(picked?"OK":(num<10?"0":"")+String(num),491,y+31,67,picked?MINT:FADE,18,true);
  txt(r.name,536,y+20,655,picked?MINT:IVORY);
  txt(r.sub,537,y+47,650,FADE,18);
  txt(view==SPEAKERS?(picked?"*":"+"):((disco||(list&&kind!=2))?">":"+"),1212,y+31,53,HOT,24,true);
  if(!disco&&view!=SPEAKERS&&(!list||kind==2)){
   c.fillRect(1190,y+12,47,40,k%2?BG:PANEL);
   c.fillTriangle(1207,y+22,1207,y+42,1222,y+32,HOT);
  }
 }
 int lo=start(),hi=lo+std::min(PAGE,std::max(0,total-first));
 if(reuse){
  int rows=hi-lo;
  if(rows<reuse)c.fillRect(450,ROW_TOP+rows*ROW_H,806,(reuse-rows)*ROW_H,BG);
  c.fillRect(604,644,496,46,BG);
 }else{btn("<",453,639,142,58);btn(">",1112,639,142,58);}
 String label=total?String(lo+1)+" - "+String(hi):"0";
 if(!paged())label+="   /   "+String(total);
 if(list&&query.length())label=String(total)+" "+(total==1?"resultado":"resultados")+(total>PAGE?"   ·   "+String(lo+1)+" - "+String(hi):"");
 txt(label,852,667,480,FADE,24,true);
}
void render(){
 dirty=false;
 // Use separate damage regions for typing, navigation and the playback clock.
 static int previous=-1,prevInput=-1,prevVol=-2,prevElapsed=-1,prevDuration=0;
 static bool prevNet=false,prevPlaying=false,prevOnline=false,prevShift=false,prevSym=false,prevNotice=false,prevArt=false,prevEQ=false;
 static String prevTitle,prevSinger,prevAlbum,prevPlayer,prevStatus,prevURL;
 int screen=sonido::open?18:visual::open?17:options?19:int(view);
 bool overlay=notice.length()||prevNotice;
 bool sameTrack=prevDuration==duration&&prevArt==artOk&&prevURL==artUrl&&prevTitle==songTitle&&prevSinger==songArtist&&prevAlbum==songAlbum;
 bool sameAudio=sameTrack&&prevVol==vol&&prevPlaying==playing;
 bool sameHeader=prevNet==net&&prevOnline==online&&prevPlayer==playerName&&prevStatus==statusMsg&&prevEQ==sonido::supported();
 bool typing=screen==TYPE&&previous==TYPE&&prevInput==input&&prevShift==shift&&prevSym==sym&&!overlay;
 bool page=(screen==BROWSE||screen==DETAIL||screen==DISCO);
 static String prevQuery,prevParent;
 static int prevKind=-1,prevMode=-1;
 static bool wasFull=false;
 bool pageBase=page&&(previous==BROWSE||previous==DETAIL||previous==DISCO)&&sameHeader&&!overlay;
 bool samePage=pageBase&&previous==screen&&prevKind==kind&&prevQuery==query&&prevParent==parent.name;
 bool refreshLine=prevElapsed!=elapsed;
 bool side=pageBase&&sameAudio;
 static int prevRows=0,prevStart=0;
 int rows=screen==BROWSE?std::min(PAGE,std::max(0,rowCount()-(paged()?0:offset))):0;
 int reuse=side&&previous==BROWSE&&rows&&offset==prevStart?prevRows:0;
 prevRows=rows;prevStart=offset;
 bool visSame=screen==17&&previous==17&&!overlay&&sameAudio&&sameHeader&&prevMode==visual::mode&&wasFull==visual::maximized;
 bool visClock=visSame&&!visual::maximized&&refreshLine;
 bool visSkip=visSame&&(!refreshLine||visual::maximized);
 prevKind=kind;prevQuery=query;prevParent=parent.name;wasFull=visual::maximized;prevMode=visual::mode;
 bool controlsOnly=samePage&&sameTrack&&!pageDirty&&!sameAudio;
 bool clockOnly=page&&previous==screen&&sameAudio&&sameHeader&&!overlay&&prevElapsed!=elapsed&&clockDirty&&!pageDirty;
 bool skip=page&&previous==screen&&sameAudio&&sameHeader&&!overlay&&prevElapsed==elapsed&&!pageDirty;
 previous=screen;prevInput=input;prevShift=shift;prevSym=sym;prevNotice=notice.length();prevEQ=sonido::supported();
 prevVol=vol;prevPlaying=playing;prevDuration=duration;prevArt=artOk;prevURL=artUrl;prevTitle=songTitle;prevSinger=songArtist;prevAlbum=songAlbum;
 prevNet=net;prevOnline=online;prevPlayer=playerName;prevStatus=statusMsg;prevElapsed=elapsed;clockDirty=false;pageDirty=false;
 bool useKeys=screen==TYPE&&input==SEARCH&&!sym&&!shift&&!overlay&&keyPlane;
 if(useKeys!=inKeyPlane){
  c.setBuffer(useKeys?keyPlane:mainPlane,1280,720,16);inKeyPlane=useKeys;
  typing=false;
 }
 if(skip||visSkip)return;
 if(visClock){c.fillRect(0,550,1280,47,BG);visual::progress();present(0,550,1280,48);return;}
 if(typing){
  int old=fieldWidth;keyboard(true);
  int right=std::min(1240,(std::max(old,fieldWidth)+99)&~1);
  present(88,104,right-88,52);
  if(input==SEARCH&&!net)present(26,178,1228,72);
  return;
 }
 if(controlsOnly){
  c.fillRect(42,494,362,192,PANEL);progressLine();transport();present(42,494,362,192);return;
 }
 if(side&&(clockOnly||refreshLine)){
  c.fillRect(40,494,364,51,PANEL);progressLine();present(40,494,364,52);
  if(clockOnly)return;
 }
 if(side){
  if(reuse){
   browse(samePage,reuse);
   if(!samePage)present(452,16,804,144);
   if(rows==reuse)present(526,168,710,ROW_H*rows);
   else present(450,168,806,ROW_H*std::max(rows,reuse));
   present(604,644,496,46);
   return;
  }
  int y=samePage?164:10;
  c.fillRect(450,y,808,700-y,BG);browse(samePage);present(450,y,808,700-y);return;
 }
 if(inKeyPlane&&keyboardCached)c.fillRect(0,0,1280,260,BG);
 else c.fillScreen(BG);
 if(sonido::open)sonido::draw();
 else if(visual::open)visual::draw();
 else if(view==COVERS)covers::draw();
 else if(view==TYPE)keyboard();else{logo();sound();if(options)optionsPanel();else if(view==SETTINGS)settings();else browse();}
 if(notice.length()&&millis()-noticeTime<2700){
  box(320,626,640,72,IVORY,18);txt(notice,640,662,615,DARK,24,true);
 }
 present();
}

String oldQuery;
void editing(Input i,String initial=""){
 input=i;backView=view;view=TYPE;field=initial;shift=sym=false;oldQuery=query;notice="";dirty=true;
}
void commit(){
 pageDirty=true;
 view=backView;
 if(input==SEARCH){
  query=field;query.trim();smart=query.length();offset=0;view=BROWSE;
  net=online&&(net||(indexChanged&&kind!=3));
  listPage();
 }
 if(input==USER){account=field;editing(PASS);return;}
 if(input==PASS){pass=field;connectAccount();}
 if(input==SSID){ssid=field;editing(WIFIKEY);return;}
 if(input==WIFIKEY&&ssid.length()){
  prefs.putString("wifi",ssid);prefs.putString("key",field);WiFi.disconnect();WiFi.begin(ssid.c_str(),field.c_str());say("Conectando a Wi-Fi");
 }
 if(input==ADDRESS){
  IPAddress ip;
  if(ip.fromString(field)&&(ip[0]==10||(ip[0]==192&&ip[1]==168)||(ip[0]==172&&ip[1]>=16&&ip[1]<=31))){
   if(host!=ip.toString()){
    host=ip.toString();verified=false;online=false;statusMsg="Buscando NAS";poll();
   }
  }else say("Escribe una dirección IP local");
 }
 field="";
}
void choose(int pos){
 pageDirty=true;
 Item r=row(pos);
 if(view==SPEAKERS){
  if(selected!=r.id)cancelList();
  selected=r.id;playerName=sonido::waitingForMove()?"":r.name;
  prefs.putString("player",selected);offset=0;view=BROWSE;
  songTitle="";songArtist="";songAlbum="";imageRequest("");vol=-1;duration=elapsed=0;playing=false;
  poll();selectKind(kind);say(sonido::waitingForMove()?"Esperando a Sonos Move":"Salida: "+r.name);return;
 }
 if(view==DISCO){showGroup(r,1);return;}
 if(view==DETAIL||kind==2){playAt(pos);return;}
 if(kind==0){artistAlbums(r);return;}
 showGroup(r,kind);
}
void keyTouch(int x,int y){
 if(y<87){
  if(x<200){view=backView;field="";if(input==SEARCH){query=oldQuery;if(!net)filterLocal();}return;}
  if(x>1060)field="";
 }else if(y<264){
  if(input==SEARCH&&!net&&y>=180&&x>=240){
   int i=(x-240)/341;
   if(exactLocal>=0&&kind!=0){
    // Suggestions belong to the local index even if the server count just changed.
    if(!i){view=BROWSE;kind=0;offset=0;smart=false;listPage();if(!hits.empty())choose(0);}
    return;
   }
   if(i<3&&i<(int)hits.size()){offset=0;view=BROWSE;choose(i);return;}
  }return;
 }else if(y>=586){
  if(x<229){sym=!sym;shift=false;return;}
  if(x>913){commit();return;}
  field+=" ";
 }else{
  int k=(y-264)/108;if(k>2)return;
  int off=k==0?26:k==1?78:189;
  if(k==0&&x>=1143)dropChar(field);
  else if(k==1&&x>=1083)field+=sym?"=":shift?"Ñ":"ñ";
  else if(k==2&&x<187){shift=!shift;return;}
  else if(k==2&&x>=970)field+=x<1113?(sym?"'":"-"):(sym?"\"":".");
  else if(x>=off){
   int j=(x-off)/112;
   if(j<(int)strlen(keyRows[sym][k])){
    if(sym&&shift&&k<2&&(k==0||j<3))field+=extras[k*10+j];
    else field+=keyName(k,j);
   }
  }
 }
 if(field.length()>128)dropChar(field);
 if(input==SEARCH&&!net){query=field;filterLocal();}
}
void touch(int x,int y){
 bool pendingPage=pageDirty;
 pageDirty=true;dirty=true;notice="";
 if(sonido::open){sonido::tap(x,y);return;}
 if(visual::open){
  if(!visual::maximized&&y<84&&x>1084&&sonido::supported())sonido::enter();
  else visual::tap(x,y);
  return;
 }
 if(view==COVERS){covers::tap(x,y);return;}
 if(view==TYPE){keyTouch(x,y);return;}
 if(y<85&&x<438){
  if(x>=357)options=!options;
  else if(x>=281){options=false;visual::enter();}
  return;
 }
 if(options&&x>=438){
  if(y<90&&x>=1080){options=false;return;}
  if(y>=103&&y<216){
   options=false;covers::from=false;
   if(!token.length()){view=SETTINGS;return;}
   view=SPEAKERS;offset=0;poll();
  }else if(y>=232&&y<345&&sonido::supported()){
   options=false;sonido::enter();
  }else if(y>=361&&y<474){
   options=false;covers::from=false;view=SETTINGS;
  }
  return;
 }
 if(x<438){
  pageDirty=pendingPage;
  if(y>=632&&vol>=0){if(x<117)control("volume_set",std::max(0,vol-3));if(x>328)control("volume_set",std::min(100,vol+3));}
  else if(y>=548&&y<632)control(x<163?"previous":x<284?"play_pause":"next");
  else if(y>481&&y<548&&duration&&x>=58&&x<=388)control("seek",(x-58)*duration/330);
  return;
 }
 if(view==SETTINGS){
  if(!servidor::id[0]&&y>=162){say("Demo · genera tu índice para conectar");return;}
  if(y<162){if(y<90&&x>1080){offset=0;selectKind(kind);}return;}
  if(y<250){editing(SSID,WiFi.SSID());return;}
  if(y<330){editing(ADDRESS,host);return;}
  if(y<385)return;
  if(!token.length()){
   if(y<460)editing(USER,account);
   else if(y<551)editing(account.length()?PASS:USER);
  }else if(y<460){
   providers();
  }else if(y<548){view=SPEAKERS;offset=0;poll();providers();}
  else if(y<622){
   static uint32_t first=0;
   if(first&&millis()-first<3000){
    token="";fsId="";prefs.remove("token");selected="";prefs.remove("player");playerName="";speakers.clear();songTitle=songArtist=songAlbum="";imageRequest("");net=false;vol=-1;playing=false;elapsed=duration=0;statusMsg="Sin vincular";first=0;
   }else{first=millis();say("Toca otra vez para desvincular");}
  }
  return;
 }
 if(y<ROW_TOP){
  if(view==BROWSE){
   if(y<90){
    bool canCover=kind==1&&token.length()&&(!query.length()||!(net?exactNet():exactLocal>=0));
    if(canCover&&x>=1057){covers::enter();return;}
    if(x>(canCover?979:1175)&&query.length()){query="";selectKind(kind);}
    else editing(SEARCH,query);
   }else selectKind(constrain((x-452)/203,0,3));
  }else if(y<90&&x<620){
   if(view==DETAIL&&covers::from){covers::back();return;}
   if(view==SPEAKERS)selectKind(kind);
   else goBack();
  }
  else if(y>=90&&view==DISCO&&x>=850)showGroup(artistRoot,0);
  else if(y>=90&&view==DETAIL&&rowCount())playAt(0,x>=850);
  else if(y>=90&&view==SPEAKERS&&x>=1040)poll();
  return;
 }
 int first=paged()?0:start();
 if(y<634){
  int pos=first+(y-ROW_TOP)/ROW_H;
  if(pos<rowCount()&&pos<first+PAGE)choose(pos);
 }else if(x<615||x>1086){
  if(x<615)start()=std::max(0,start()-PAGE);
  else if(first+PAGE<rowCount())start()+=PAGE;else return;
  if(paged())listPage();
 }
}
void setup(){
 auto cfg=M5.config();M5.begin(cfg);Serial.begin(115200);
 M5.Display.setRotation(3);if(M5.Display.width()<M5.Display.height())M5.Display.setRotation(1);
 M5.Display.setBrightness(185);
 c.setPsram(true);c.setColorDepth(16);
 void *canvas=heap_caps_aligned_alloc(128,1280*720*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 if(canvas)c.setBuffer(canvas,1280,720,16);else c.createSprite(1280,720);
 mainPlane=canvas;
 if(canvas)keyPlane=heap_caps_aligned_alloc(128,1280*720*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 panelFast::init();M5.Touch.begin(&M5.Display);
 art.setPsram(true);art.setColorDepth(16);art.createSprite(256,256);
 battery::sample(millis());
 cargarFuentes();lettering::init();c.fillScreen(BG);logo();txt("Abriendo tu biblioteca",640,335,1110,IVORY,40,true);
 txt(String(nsongs)+" canciones   /   "+String(nlists)+" listas",640,405,1000,HOT,24,true);present();
 prefs.begin(localConfig::storage,false);visual::mode=std::min(2,int(prefs.getUChar("vis",0)));host=prefs.getString("host",host);token=prefs.getString("token","");account=prefs.getString("user","");selected=prefs.getString("player","");
 if(token.length())addOfflineMove();
 ssid=prefs.getString("wifi","");String key=prefs.getString("key","");
 if(servidor::id[0]){
  WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);
  if(ssid.length())WiFi.begin(ssid.c_str(),key.c_str());
 }else{WiFi.mode(WIFI_OFF);statusMsg="Demo sin conexión";}
 key="";
 heap_caps_malloc_extmem_enable(768);
 pending=xQueueCreate(5,sizeof(Job*));complete=xQueueCreate(5,sizeof(Reply*));
 xTaskCreatePinnedToCore(worker,"musica",16384,nullptr,2,nullptr,0);
 hits.reserve(nsongs);buildKeys();indexGroups();selectKind(1);lastTouch=millis();Serial.println("ANDROSS READY");
}
void loop(){
 M5.update();
 static bool linked=false,down=false,slept=false;static int tx,ty;
 bool wifi=WiFi.status()==WL_CONNECTED;
 if(linked!=wifi){linked=wifi;verified=false;online=false;dirty=true;if(wifi){statusMsg="Buscando NAS";poll();}else statusMsg="Sin Wi-Fi";}
 if(wifi&&online&&!queued&&token.length()&&!fsId.length()&&!setupAvailable&&millis()-polled>2100){providers();polled=millis();}
 if(servidor::id[0]&&!wifi&&millis()>12000&&statusMsg!="Sin Wi-Fi"){statusMsg="Sin Wi-Fi";dirty=true;}
 if(wifi&&!queued&&millis()-polled>(token.length()?(view==SPEAKERS?2250:4200):18000)&&view!=TYPE)poll();
 if(online&&verified&&!queued&&token.length()&&view==BROWSE&&!visual::open&&!sonido::open&&
    (!catalogChecked||millis()-catalogChecked>=300000)&&millis()-lastTouch>2500){
  catalogChecked=millis();submit(TRACKCOUNT,"music/tracks/count");
 }
 if(wifi&&!queued&&playing&&pendingPlayer.length()&&selected==pendingPlayer&&millis()-queueCheck>15000){
  queueCheck=millis();JsonDocument d;d["queue_id"]=selected;submit(QUEUE,"player_queues/get",d);
 }
 Reply *p;while(xQueueReceive(complete,&p,0)){reply(*p);delete p;}
 // M5.update already sampled the touch controller.
 const auto &tp=M5.Touch.getDetail();
 if(M5.Touch.getCount()&&tp.isPressed()){
  if(!down){
   down=true;tx=tp.x;ty=tp.y;slept=dim;
   if(dim){dim=false;M5.Display.setBrightness(185);}
   else if(!sonido::open&&!visual::open&&(view==TYPE||(view!=COVERS&&tx<438&&ty>=548)||(view==BROWSE&&!options&&tx>440&&ty<ROW_TOP))){
    touch(tx,ty);slept=true;
   }
   lastTouch=millis();
  }
  else if(view==COVERS&&!visual::open&&!sonido::open&&ty>92&&ty<643&&!slept&&abs(int(tp.x)-tx)>67){
   int diff=tx-int(tp.x);
   covers::go(covers::pos+(diff>0?1:-1));tx=tp.x;ty=0;
  }else if(view==COVERS&&!visual::open&&!sonido::open&&ty==0&&!slept&&abs(int(tp.x)-tx)>116){
   covers::go(covers::pos+(tx>tp.x?1:-1));tx=tp.x;
  }else if(view!=COVERS&&!options&&!visual::open&&!sonido::open&&abs(int(tp.y)-ty)>65&&view!=TYPE&&view!=SETTINGS&&tx>440&&ty>=ROW_TOP&&ty<634&&!slept){
   touch(tp.y<ty?1190:505,670);slept=true;
  }
 }else if(down){down=false;if(!slept&&!(view==COVERS&&ty==0))touch(tx,ty);}
 if(visual::open&&playing&&online&&!sonido::open)lastTouch=millis();
 if(!dim&&millis()-lastTouch>1000UL*120){M5.Display.setBrightness(40);dim=true;}
 if(playing&&millis()-tick>=1000){uint32_t seconds=(millis()-tick)/1000;elapsed+=seconds;tick+=seconds*1000;if(view!=TYPE&&view!=COVERS&&!sonido::open&&!(visual::open&&visual::maximized)){dirty=true;clockDirty=true;}}
 if(notice.length()&&millis()-noticeTime>=2700){notice="";dirty=true;}
 covers::step();
 if(dirty)render();
 else if(!sonido::open){
  if(visual::open)visual::animate();
  else if(!down&&view!=TYPE&&view!=COVERS)battery::idle();
 }
 delay(5);
}
