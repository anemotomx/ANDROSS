#pragma once
// Shared RGB565 screen. Animation frames redraw only the moving region.
namespace visual {
constexpr float TAU=6.283185307f;
constexpr int X=640, Y=314;
bool open=false;
uint8_t mode=0;
uint32_t lastFrame=0,clockMs=0;
uint32_t frames=0;
bool running=false;
uint32_t testUntil=0;
bool testing(){return testUntil && (int32_t)(testUntil-millis())>0;}
uint16_t pixel(int r,int g,int b){
 uint16_t n=((r&248)<<8)|((g&252)<<3)|(b>>3);
 return uint16_t((n<<8)|(n>>8));
}
uint16_t* line(int y){return (uint16_t*)target->getBuffer()+1280*y;}
void dot(int x,int y,int radius,uint32_t color){target->fillSmoothCircle(x,y,radius,color);}
void ray(int x,int y,float a,int r0,int r1,uint32_t col){
 float ca=cosf(a),sa=sinf(a);
 target->drawLine(x+lroundf(r0*ca),y+lroundf(r0*sa),x+lroundf(r1*ca),y+lroundf(r1*sa),col);
}
void screw(int x,int y,float angle){
 dot(x,y,10,0x101114u);dot(x,y,7,0x8A8A82u);dot(x,y,5,0x515357u);
 ray(x,y,angle,-5,5,0x171617u);ray(x,y,angle+1.57f,-5,5,0x171617u);
}
void shell(){
 // Recessed graphite body, ivory label and four printed bands.
 box(283,99,714,444,0x08090Bu,29);
 box(288,91,704,444,0x585B60u,24);
 box(290,94,700,439,0x25282Du,22);
 for(int i=0;i<97;i++)target->drawFastHLine(302,111+i*4,676,0x303337u);
 box(312,115,656,324,0x111315u,19);
 box(317,120,646,314,0xF2E1B9u,15);
 box(336,137,58,54,0x232324u,7);
 txt("A",365,164,51,0xF8EBD1u,40,true);
 txt(songTitle.length()?songTitle:"ANDROSS",411,162,437,0x26242Au,30);
 target->drawFastHLine(412,187,434,0x686455u);
 txt("90",903,163,82,0x201E1Bu,40,true);
 target->fillRect(317,204,646,175,0x1D1D1Cu);
 const uint32_t ink[]={0xF7C544u,0xFF8D34u,0xEA5125u,0xBA2920u};
 for(int i=0;i<4;i++)target->fillRect(317,221+i*34,646,32,ink[i]);
 box(365,210,550,159,0x3A3833u,74);
 box(369,214,542,151,0x0F1114u,72);
 box(544,262,192,54,0x383A3Bu,9);
 box(549,266,182,46,0x161A20u,6);
 for(int j=-8;j<=8;j++)target->drawFastVLine(640+j*10,327, j%4==0?12:6,0xACA9A0u);
 txt("ANDROSS",340,405,160,0x262528u,24);
 txt("HIGH FIDELITY",644,406,250,0x423C34u,18,true);
 txt("TYPE  I",899,406,116,0x24252Bu,18,true);
 for(int j=0;j<4;j++)screw((j&1)?969:311,(j&2)?510:113,j*.7f+.1f);
 target->fillTriangle(424,453,389,532,424,532,0x424449u);
 target->fillTriangle(856,453,891,532,856,532,0x424449u);
 target->fillRect(424,453,432,80,0x424449u);
 target->fillRect(425,457,430,74,0x303338u);
 target->fillTriangle(425,457,394,531,425,531,0x303338u);
 target->fillTriangle(855,457,886,531,855,531,0x303338u);
 for(int s:{-1,1}){
  dot(X+s*188,503,14,0x777A7Au);dot(X+s*188,503,12,0x07090Cu);
  box(X+s*111-16,483,32,24,0x797971u,10);box(X+s*111-14,485,28,20,0x080A0Du,8);
 }
 screw(640,482,.75f);
}
void reel(int x,float angle){
 int y=289;
 dot(x,y,67,0x08090Cu);dot(x,y,59,0x464343u);dot(x,y,56,0x111216u);
 dot(x,y,50,0xE2DCCBu);dot(x,y,46,0xB7B3A7u);dot(x,y,35,0xECE5D6u);dot(x,y,30,0x1A1C20u);
 for(int j=0;j<6;j++){
  float a=j*TAU/6+angle;
  int p=roundf(39*cosf(a+.524f)),q=roundf(39*sinf(a+.524f));
  dot(x+p,y+q,6,0x24252Au);
  p=roundf(29*cosf(a));q=roundf(29*sinf(a));
  dot(x+p,y+q,6,0xECE5D6u);
 }
}
float angleL=0,angleR=0;
void tape(float dt,float progress){
 // The area wound on the take-up spool grows with track position.
 float r=sqrtf(76*76+progress*108*108),l=sqrtf(76*76+(1-progress)*108*108);
 angleL=fmodf(angleL-dt*165/l,TAU);angleR=fmodf(angleR-dt*165/r,TAU);
 target->setClipRect(550,267,180,44);
 target->fillRect(550,267,180,44,0x98998Eu);
 for(int j=0;j<2;j++){
  int x=j?822:458,n=37+int(j?r:l);
  target->fillCircle(x,289,n,0x231D1Cu);
  for(int k=0;k<10;k++)target->drawCircle(x,289,n-1-k*4,0x413531u);
 }
 target->clearClipRect();
 reel(458,angleL);reel(822,angleR);
}
// Indexed diffraction colors around the disc. Geometry is computed once.
struct Ring {uint8_t phase,light;};
Ring *surface=nullptr;
constexpr int R=222;
uint16_t foil[256][16];
void prepareDisc(){
 if(surface)return;
 surface=(Ring*)ps_malloc((R*2+1)*(R*2+1)*sizeof(Ring));
 if(!surface)return;
 for(int a=0;a<256;a++){
  for(int v=0;v<16;v++){
   float h=TAU*a/256.f;
   auto channel=[&](float offset){return constrain(int(27+v*(11.8f+6.1f*cosf(h+offset))),0,255);};
   foil[a][v]=pixel(channel(.12f),channel(-2.09f),channel(2.09f));
  }
 }
 for(int y=-R;y<=R;y++)for(int x=-R;x<=R;x++){
  int r2=x*x+y*y;if(r2>R*R||r2<103*103)continue;
  float d=sqrtf(r2),a=atan2f(y,x);
  float shine=cosf(2*a-.88f),p=cosf(6*a+1.25f);
  int level=9+int(3.5f*shine+2*p+(d-floorf(d)-.5f)*2);
  surface[(y+R)*(R*2+1)+x+R]={uint8_t(int(a*252.f/TAU*3+d*.64f)),uint8_t(constrain(level,0,15))};
 }
}
__attribute__((optimize("O3"))) void cd(float t,bool full){
 prepareDisc();
 if(!surface){txt("Sin memoria para CD",640,315,600,FADE,24,true);return;}
 const int shift=0;
 const int co=int(76000*cosf(t*.94f)),si=int(76000*sinf(t*.94f));
 auto cover=(uint16_t*)art.getBuffer();
 int radius=full?R:102;
 for(int y=-radius;y<=radius;++y){
  int n=int(sqrtf(radius*radius-y*y));
  auto out=line(Y+y)+X;
  auto map=surface+(y+R)*(2*R+1)+R;
  int u=(128<<16)+si*y-co*n,v=(128<<16)+co*y+si*n;
  for(int x=-n;x<=n;x++,u+=co,v-=si){
   int d=x*x+y*y;
   if(d<103*103){
    out[x]=artOk?cover[(v>>16)*256+(u>>16)]:pixel(231,85,43);
   }else{
    auto h=map[x];out[x]=foil[uint8_t(h.phase+shift)][h.light];
   }
  }
 }
 if(full){
 target->drawCircle(X,Y,R,0xCBD1D7u);target->drawCircle(X,Y,219,0x313941u);
 target->drawCircle(X,Y,213,0x9FADB8u);target->drawCircle(X,Y,207,0xE1EFEDu);
 target->drawCircle(X,Y,111,0xE6E7DCu);target->drawCircle(X,Y,107,0x27292Du);
 target->drawCircle(X,Y,103,0x0B0E12u);
 for(int k=0;k<86;k++)ray(X,Y,1.55f+k*.008f,214,217,0xEAEFE8u);
 }
 for(int k=0;k<34;k++)ray(X,Y,t*.94f+3.14f+k*.021f,105,109,0xC7D5D7u);
 dot(X,Y,42,0xCECFCDu);dot(X,Y,40,0x757D84u);
 dot(X,Y,36,0x272C33u);dot(X,Y,30,0xA6ABB0u);dot(X,Y,27,BG);
}

// Procedural light trails. No microphone and no analysis of the audio stream.
__attribute__((optimize("O3"))) void prism(float t){
 constexpr int W=320,H=228;
 static uint8_t *light=nullptr;
 if(!light)light=(uint8_t*)ps_malloc(W*H);
 if(!light)return;
 memset(light,0,W*H);
 static uint16_t colors[128][64];
 // Keep the palette off the small task stack.

 static bool prepared=false;
 if(!prepared)for(int j=0;j<128;j++){
  float a=j*TAU/128;
  float rgb[]={.56f+.44f*sinf(a),.53f+.46f*sinf(a-1.97f),.61f+.39f*sinf(a+2.11f)};
  for(int l=0;l<64;l++){
   auto channel=[&](int i){return std::min(255, int(4+i*3+rgb[i]*l*5.4f+l*l*.024f));};
   colors[j][l]=pixel(channel(0),channel(1),channel(2));
  }
 }
 prepared=true;
 for(int j=0;j<42;j++){
  float z=j/41.f,alpha=t*.8f+z*3.8f;
  float a=cosf(alpha*1.33f)*31, b=35+sinf(t*.83f+z*3)*26;
  float u=alpha*1.5f, v=z*2-t*.61f;
  float su=sinf(u),cu=cosf(u),sv=sinf(v),cv=cosf(v);
  for(int x=0;x<W;x++){
   float fall=x*(W-1-x)*(4.f/(W*W));
   int y=114+int(fall*(a+b*su+19*sv));
   if(y>4&&y<H-5){
    auto p=light+y*W+x;
    int g=int(22*fall);
    *p=std::min(63,*p+g);
    p[W]=std::min(63,p[W]+(g>>2));p[-W]=std::min(63,p[-W]+(g>>2));
    p[W*2]=std::min(63,p[W*2]+(g>>3));p[-2*W]=std::min(63,p[-2*W]+(g>>3));
   }
   float f=su;su=su*.999408f+cu*.034393f;cu=cu*.999408f-f*.034393f;
   f=sv;sv=sv*.997294f+cv*.073535f;cv=cv*.997294f-f*.073535f;
  }
 }
 // Deterministic stars, gently drifting in depth.
 uint32_t seed=7399;
 for(int i=0;i<410;i++){
  seed=1664525*seed+1013904223;
  int x=((seed&1023)+int(t*(3+(seed>>26)*.19f)))%W;
  int y=6+((seed>>12)%216);
  light[y*W+x]=std::max(light[y*W+x],uint8_t(3+((seed>>22)&31)));
 }
 int offset=int(t*9.16f);
 for(int y=0;y<H;y++){
  uint32_t *p=(uint32_t*)line(86+y*2);
  for(int x=0;x<W;x++){
   int j=(offset+((x+y)*111/(W+H)))&127;
   uint32_t col=colors[j][light[y*W+x]];
   p[x*2]=p[x*2+1]=col|(col<<16);
  }
  memcpy(p+640,p,2560);
 }
}
bool maximized=false;
void enter(){maximized=false;open=true;lastFrame=millis();running=false;dirty=true;}
void leave(){maximized=false;open=false;testUntil=0;lastTouch=millis();dirty=true;}
void select(int i,bool save=true){
 if(i!=mode&&save)prefs.putUChar("vis",i);
 mode=i;dirty=true;
}
void moving(uint32_t now,bool full=false){
 bool run=(playing&&online)||testing();
 uint32_t delta=run&&running?std::min(uint32_t(now-lastFrame),uint32_t(160)):0;
 running=run;lastFrame=now;clockMs+=delta;
 float t=clockMs*.001f;
 float progress=duration>0?constrain(float(elapsed)/duration,0.f,1.f):.5f;
 if(!mode)tape(delta*.001f,progress);
 else if(mode==1)cd(t,full);
 else prism(t);
 frames++;
}
M5Canvas scene;
void expand(){
 if(!scene.getBuffer()){
  void *p=heap_caps_aligned_alloc(128,1280*720*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!p){say("Memoria insuficiente");return;}
  scene.setBuffer(p,1280,720,16);
 }
 maximized=true;dirty=true;
}
int zx=0,zy=0,zw=1280,zh=620;
// The accelerator interpolates native RGB565, whereas M5Canvas stores the
// two bytes in bus order. Convert back only inside the scaled damage area.
__attribute__((optimize("O3"))) void swapZoom(){
 for(int j=zy;j<zy+zh;j++){
  auto p=(uint16_t*)c.getBuffer()+1280*j+zx;
  for(int i=0;i<zw;i++)p[i]=__builtin_bswap16(p[i]);
 }
}
void enlarged(bool first){
 // Draw on a separate canvas, keeping the title and close button stationary.
 target=&scene;
 if(first){scene.fillScreen(BG);if(mode==0)shell();}
 moving(millis(),first);target=&c;
 int srcWidth=mode==2?1280:mode==1?464:736;
 int destWidth=mode==2?1280:srcWidth*21/16;
 int left=(1280-destWidth)/2;
 ppa_srm_oper_config_t cfg={};
 cfg.in.buffer=scene.getBuffer();cfg.in.pic_w=1280;cfg.in.pic_h=720;
 cfg.in.block_offset_x=(1280-srcWidth)/2;cfg.in.block_offset_y=82;
 cfg.in.block_w=srcWidth;cfg.in.block_h=464;cfg.in.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
 cfg.out.buffer=c.getBuffer();cfg.out.buffer_size=1280*720*2;cfg.out.pic_w=1280;cfg.out.pic_h=720;
 cfg.out.block_offset_x=left;cfg.out.block_offset_y=8;cfg.out.srm_cm=PPA_SRM_COLOR_MODE_RGB565;
 cfg.byte_swap=true;
 if(!first&&mode<2){
  cfg.in.block_offset_x+=96;
  cfg.in.block_offset_y+=mode?96:128;
  cfg.in.block_w=mode?272:544;cfg.in.block_h=mode?272:160;
  cfg.out.block_offset_x+=126;cfg.out.block_offset_y+=mode?126:168;
 }
 zx=cfg.out.block_offset_x;zy=cfg.out.block_offset_y;
 zw=mode==2?1280:cfg.in.block_w*21/16;zh=cfg.in.block_h*21/16;
 cfg.scale_x=mode==2?1.f:1.3125f;cfg.scale_y=1.3125f;cfg.mode=PPA_TRANS_MODE_BLOCKING;
 if(!panelFast::handle||ppa_do_scale_rotate_mirror(panelFast::handle,&cfg)!=ESP_OK){
  zx=0;zy=0;zw=1280;zh=720;
  scene.setPivot(640,314);
  scene.pushRotateZoom(&c,640,312,0,mode==2?1.f:1.3125f,1.3125f);
 }else swapZoom();
 box(1188,16,72,68,KEY,25);
 for(int i=-2;i<=2;i++){c.drawLine(1211+i,37,1237+i,63,IVORY);c.drawLine(1211+i,63,1237+i,37,IVORY);}
 if(first||!panelFast::handle){
  txt(songTitle.length()?songTitle:"Sin reproducción",640,648,1170,IVORY,40,true);
  txt(songArtist,640,694,1150,FADE,24,true);
 }
}
void progress(){
 txt(fmt(elapsed),66,575,110,IVORY,18,true);
 txt(duration?fmt(duration):"--:--",1214,575,110,FADE,18,true);
 int pos=duration>0?constrain(elapsed*1040/duration,0,1040):0;
 box(120,572,1040,6,EDGE,3);if(pos>2)box(120,572,pos,6,HOT,3);dot(120+pos,575,9,HOT);
}
void draw(){
 if(maximized){enlarged(true);return;}
 btn("Ampliar",920,14,158,56,false,18);
 btn("<  Biblioteca",25,14,201,56);
 if(sonido::supported())btn("EQ",1096,14,159,56);
 else txt(online?"Conectado":"Sin conexión",1158,42,203,FADE,18,true);
 const char* labels[]={"Casete","CD","Prisma"};
 for(int i=0;i<3;i++)btn(labels[i],382+174*i,14,166,56,i==mode);
 if(!mode)shell();
 moving(millis(),true);
 progress();
 txt(songTitle.length()?songTitle:"Elige una canción",32,633,430,IVORY,30);
 txt(songArtist,32,675,430,FADE);
 dot(X,652,43,HOT);
 if(playing){box(627,636,9,32,DARK,2);box(644,636,9,32,DARK,2);}
 else c.fillTriangle(630,632,630,672,659,652,DARK);
 for(int s:{-1,1}){
  int x=X+s*109;
  c.fillTriangle(x-s*11,636,x-s*11,668,x+s*14,652,IVORY);
  box(x+s*15-2,636,5,33,IVORY,2);
 }
 if(sonido::waitingForMove())txt("Move · Sin conexión",936,652,215,FADE,18,true);
 else txt(playerName.length()?playerName:statusMsg,936,652,215,online?IVORY:FADE,18,true);
 btn("-",1057,623,60,58);btn("+",1194,623,60,58);
 txt(vol<0?"--":String(vol),1156,652,74,IVORY,24,true);
}
void animate(){
 if(!open||(!(online&&playing)&&!testing())||millis()-lastFrame<(dim?65:33))return;
 if(maximized){enlarged(false);int x=zx&~1;present(x,zy,((zx+zw+1)&~1)-x,zh);return;}
 moving(millis());
 if(mode==0)present(384,218,512,144);
 else if(mode==1)present(532,206,216,216);
 else present(0,86,1280,456);
}
void tap(int x,int y){
 if(maximized){if(y<106&&x>1150)maximized=false;return;}
 if(y<84){
  if(x>=910&&x<=1080){expand();return;}
  if(x<245)leave();
  else if(x>=382&&x<904)select((x-382)/174);
 }else if(y<546){expand();}
 else if(y<605){
  if(duration>0&&x>=120&&x<=1160)control("seek",(x-120)*duration/1040);
 }else if(x>472&&x<800)control(x<588?"previous":x<693?"play_pause":"next");
 else if(vol>=0&&x>=1050&&(x<1125||x>=1188))control("volume_set",constrain(vol+(x<1125?-3:3),0,100));
}
}
namespace sonido {
void draw(){
 btn("<  Volver",26,14,194,57);
 txt("Ecualizador",640,43,552,IVORY,40,true);
 txt("Sonos Move",1129,43,244,FADE,24,true);
 if(!valid||!supported()){
  txt(busy?"Consultando la Sonos...":waitingForMove()?"Sonos Move sin conexión · Reintentando":supported()?"Vuelve a consultar los ajustes":"Selecciona la Sonos Move en Biblioteca",640,305,1050,IVORY,30,true);
  if(!busy&&supported())btn("Reintentar",490,378,300,69);
  return;
 }
 for(int i=0;i<7;i++)btn(names[i],68+(i%4)*288,134+98*(i/4),272,81,preset==i);
 for(int j=0;j<2;j++){
  int y=405+104*j,n=j?high:bass;
  txt(j?"Agudos":"Graves",69,y,158,IVORY,30);
  txt(signedN(n),219,y,68,HOT,24,true);
  btn("-",266,y-32,74,64);btn("+",1124,y-32,74,64);
  box(392,y-3,680,6,EDGE,3);
  for(int k=-10;k<=10;k++)c.drawFastVLine(732+k*34,y-14,28,k?EDGE:FADE);
  if(n)box(732+std::min(n*34,0),y-4,abs(n)*34,8,HOT,4);
  c.fillSmoothCircle(732+n*34,y,15,IVORY);
 }
 txt("En la bocina    /    Graves "+signedN(oldB)+"    Agudos "+signedN(oldH),70,616,833,MINT,24);
 txt("El cambio se conserva en la Sonos para todas sus fuentes.",70,661,864,FADE,18);
 btn(busy?"Aplicando...":"Aplicar",955,597,241,84,!busy);
}
}
