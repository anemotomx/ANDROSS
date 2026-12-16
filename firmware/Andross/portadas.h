#pragma once
// Three neighboring pages of album metadata, twelve decoded thumbnails in PSRAM.
namespace covers {
constexpr int N=24, SLOTS=12;
struct Album { Item item; String picture; };
struct Page {int start=-1;vector<Album> albums;} pages[3];
struct Tile {M5Canvas surface;String id;uint32_t used=0;bool real=false;} tiles[SLOTS];
int pos=0,total=-1,epoch=0,pendingPage=-1,requested=-1,origOffset=0;
float visible=0;
bool from=false,wasNet=false,counting=false,failed=false;
String search;
uint32_t mt=0,sequence=0,moved=0;
Album* at(int index){
 if(index<0||(total>=0&&index>=total))return nullptr;
 auto &p=pages[(index/N)%3];int n=index-p.start;
 if(p.start<0||n<0||n>=int(p.albums.size()))return nullptr;
 return &p.albums[n];
}
void enter(){
 wasNet=net;origOffset=offset;from=false;view=COVERS;
 if(search!=query||failed){
  ++epoch;search=query;total=-1;pos=0;
  for(auto& p:pages){p.start=-1;p.albums.clear();}
  pendingPage=requested=-1;counting=false;
 }
 if(wasNet&&offset>0)pos=offset;
 if(total>=0)pos=std::min(pos,std::max(0,total-1));
 visible=pos;mt=millis();failed=false;dirty=true;
}
void back(){
 if(from){
  from=false;view=COVERS;net=wasNet;remote.clear();gen++;waiting=false;
 }else{
  net=wasNet;offset=origOffset;view=BROWSE;listPage();
 }
 dirty=true;
}
void go(int dest){
 if(total>=0)dest=std::min(dest,total-1);
 else dest=std::min(dest,(pos/N+1)*N);
 pos=std::max(0,dest);
 if(fabsf(visible-pos)>5)visible=pos;
 dirty=true;moved=millis();
}
Tile* lookup(const String& id){
 for(auto& t:tiles)if(t.id==id&&t.surface.getBuffer()){t.used=++sequence;return &t;}
 return nullptr;
}
void add(Album& a,const String& jpeg){
 Tile *slot=&tiles[0];for(auto& t:tiles)if(t.used<slot->used)slot=&t;
 auto &s=slot->surface;
 if(!s.getBuffer()){
  s.setPsram(true);s.setColorDepth(16);if(!s.createSprite(256,256))return;
 }
 slot->used=++sequence;slot->id=a.item.id;
 s.fillScreen(PANEL);
 slot->real=jpeg.length()>16&&s.drawJpg((const uint8_t*)jpeg.c_str(),jpeg.length(),0,0,256,256);
 if(slot->real)return;
 const uint32_t bg[]={0x345D64u,0xA13B38u,0x403774u,0x365F44u,0x964421u,0x274776u};
 uint32_t color=bg[uint32_t(a.item.id.toInt())%6];
 s.fillScreen(color);
 for(int i=0;i<16;i++)s.drawCircle(191,195,49+6*i,0xADB4A6u);
 s.fillRect(0,0,256,87,color);
 s.setFont(&fuente[1]);s.setTextColor(IVORY);s.setTextWrap(false);
 s.drawString(a.item.name,15,17);
 s.setFont(&fuente[0]);s.drawString(a.item.sub,15,53);
 s.fillCircle(191,195,32,IVORY);s.fillCircle(191,195,7,color);
}
void receive(Reply& r){
 auto &j=r.job;if(j.tag!=epoch)return;
 if(j.what==COUNTALB){
  counting=false;
  if(r.code==200)total=r.doc.as<int>();else total=-2;
  if(total>=0&&pos>=total){pos=std::max(0,total-1);visible=pos;}
 }else if(j.what==PAGEALB){
  int start=pendingPage;pendingPage=-1;
  if(start<0||r.code!=200||!r.doc.is<JsonArray>()){failed=true;return;}
  auto& page=pages[(start/N)%3];page.start=start;page.albums.clear();page.albums.reserve(N);
  for(JsonVariant v:r.doc.as<JsonArray>()){
   Album a;auto &i=a.item;
   i.name=val(v["name"]);i.sub=val(v["artists"][0]["name"]);
   i.id=val(v["item_id"]);i.prov=val(v["provider"]);i.uri=val(v["uri"]);
   if(!i.uri.length())i.uri=i.prov+"://album/"+i.id;
   for(JsonVariant img:v["metadata"]["images"].as<JsonArray>()){
    if(val(img["type"])=="thumb"){a.picture=val(img["proxy_id"]);break;}
   }
   page.albums.push_back(std::move(a));
  }
  if(page.albums.size()<N)total=start+int(page.albums.size());
  if(total>=0&&pos>=total){pos=std::max(0,total-1);visible=pos;}
 }else{
  if(auto a=at(requested))add(*a,r.bytes);
  requested=-1;
 }
}
bool page(int index){
 if(index<0||(total>=0&&index>=total)||at(index)||pendingPage>=0)return false;
 JsonDocument args;int start=index/N*N;
 args["limit"]=N;args["offset"]=start;if(search.length())args["search"]=search;
 if(!submit(PAGEALB,"music/albums/library_items",args,epoch))return false;
 pendingPage=start;return true;
}
void step(){
 if(view!=COVERS||visual::open||sonido::open)return;
 uint32_t now=millis();
 if(visible!=pos&&now-mt>=25){
  float diff=pos-visible;
  visible+=diff*std::min(1.f,(now-mt)*.014f);mt=now;
  if(fabsf(visible-pos)<.035f)visible=pos;
  dirty=true;
 }else if(visible==pos)mt=now;
 if(queued||failed||!online||!token.length()||now-moved<90)return;
 if(page(pos))return;
 if(total==-1&&!search.length()&&!counting){
  counting=submit(COUNTALB,"music/albums/count",JsonDocument(),epoch);return;
 }
 if(requested>=0)return;
 for(int d:{0,1,-1,2,-2,3,-3,4,-4}){
  int j=pos+d;if(j<0||(total>=0&&j>=total))continue;
  auto a=at(j);if(!a){if(page(j))return;continue;}
  if(lookup(a->item.id))continue;
  if(a->picture.length()!=64){add(*a,"");dirty=true;continue;}
  if(submit(THUMB,"/imageproxy/"+a->picture+"?size=256&fmt=jpeg",JsonDocument(),epoch))requested=j;
  return;
 }
}
uint16_t shade(uint16_t pixel,int k){
 uint32_t a=__builtin_bswap16(pixel);
 return __builtin_bswap16(uint16_t(((((a&0xf81f)*k)>>5)&0xf81f)|((((a&0x7e0)*k)>>5)&0x7e0)));
}
__attribute__((optimize("O3"))) void project(int i){
 auto a=at(i);if(!a)return;
 auto slot=lookup(a->item.id);
 float dx=i-visible,z=fabsf(dx),f=std::min(1.f,z);
 int middle=640+lroundf(dx*143+(dx<0?-1:1)*f*161);
 int w=358-int(177*f+std::max(0.f,z-1)*12);
 int h=358-int(67*f+std::max(0.f,z-1)*24);
 int left=middle-w/2;
 if(left>=1280||left+w<0||w<40)return;
 if(!slot){box(left,300-h/2,w,h,PANEL,5);return;}
 auto data=(uint16_t*)slot->surface.getBuffer();
 int fade=32-std::min(18,int(z*6));
 // Sequential framebuffer writes avoid a PSRAM cache miss on every pixel.
 struct Column {int16_t top,end;uint16_t source,step;};
 static Column cols[358];
 int lo=std::max(0,left),hi=std::min(1280,left+w);
 int y0=720,y1=0;
 for(int x=lo;x<hi;x++){
  float frac=float(x-left)/w,slope=(dx>0?frac:1-frac)-.5f;
  int height=h+int(f*62*slope);
  int top=299-height/2;
  cols[x-lo]={int16_t(top),int16_t(top+height),uint16_t(frac*256),uint16_t((256<<14)/height)};
  y0=std::min(y0,top);y1=std::max(y1,top+height+55);
 }
 for(int y=y0;y<y1;y++){
  auto out=visual::line(y);
  for(int x=lo;x<hi;x++){
   auto &col=cols[x-lo];
   if(y<col.top)continue;
   if(y<col.end){
    uint16_t pix=data[(((y-col.top)*col.step)>>14)*256+col.source];
    out[x]=fade==32?pix:shade(pix,fade);
   }else{
    int j=y-col.end-3;
    if(j>=0&&j<52)out[x]=shade(data[(255-((j*col.step)>>14))*256+col.source],(52-j)*fade/180);
   }
  }
 }
}
void draw(){
 btn("<  Volver",25,14,186,56);
 txt(search.length()?search:"Portadas",640,43,785,IVORY,30,true);
 btn("Visualizador",1058,14,198,56,false,18);
 int m=lroundf(visible);
 for(int k=4;k>=1;k--){project(m+k);project(m-k);}
 project(m);
 auto a=at(pos);
 if(!a){
  txt(failed||!online?"Reintentar":total==0?"Sin álbumes":"Cargando portadas...",640,302,670,IVORY,30,true);
 }else{
  txt(a->item.name,640,549,900,IVORY,30,true);
  txt(a->item.sub==a->item.name?"Toca la portada para ver las canciones":a->item.sub,640,590,960,FADE,24,true);
 }
 btn("<",30,538,98,68);btn(">",1152,538,98,68);
 txt(total>0?String(pos+1)+" / "+String(total):String(total==0?0:pos+1),640,633,610,FADE,18,true);
 box(76,671,1128,6,EDGE,3);
 int p=total>1?int(int64_t(pos)*1128/(total-1)):0;
 if(p>3)box(76,671,p,6,HOT,3);
 c.fillSmoothCircle(76+p,674,11,HOT);
}
void tap(int x,int y){
 if(y<90){if(x<233)back();else if(x>1041)visual::enter();return;}
 if(failed||!online){failed=false;poll();return;}
 if(y>=650){if(total>1)go(int(int64_t(constrain(x-76,0,1128))*(total-1)/1128));return;}
 if(x<452||x>828){go(pos+(x<452?-1:1));return;}
 if(auto a=at(pos)){net=true;from=true;showGroup(a->item,1);}
}
}
