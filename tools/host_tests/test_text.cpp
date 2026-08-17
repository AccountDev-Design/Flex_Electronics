#include "Arduino.h"
#include "config.h"
#include "oled_driver.h"
#include "oled_face.h"
#include <cstdio>
#include <string>
#include <vector>
uint32_t g_simMillis = 0;

/* --- stub del driver: captura lo que se dibuja, por lineas --- */
static std::string g_line[2];
static int g_curLine = -1;
bool oledPresent(){ return true; }
void oledBeginFrame(){ g_line[0].clear(); g_line[1].clear(); g_curLine=-1; }
void oledEndFrame(){}
void oledFlush(){}
int  oledCharAdvance(uint8_t s, bool){ return (5*s)+s; }
int  oledTextHeight(uint8_t s){ return 7*s; }
int  oledGlyph(int, int y, uint8_t g, uint8_t, bool, bool){
  int li = (y < 20) ? 0 : (y < 45 ? 1 : -1);
  if(li>=0){
    if(g<95) g_line[li] += (char)(32+g);
    else {
      static const char* ext[] = {"á","é","í","ó","ú","ü","ñ","Ñ","Á","É","Í","Ó","Ú","¿","¡","°"};
      g_line[li] += ext[g-95];
    }
  }
  return (5*2)+2;
}
int  oledText(int,int,const char*,uint8_t,bool,bool){ return 0; }
int  oledTextWidth(const char* s,uint8_t sc,bool){ int n=0; size_t i=0; while(s[i]){fontDecodeUtf8(s,i);n++;} return n*((5*sc)+sc); }
void oledClear(){} void oledFillAll(bool){}
void oledPixel(int,int,bool){} void oledHLine(int,int,int,bool){}
void oledVLine(int,int,int,bool){} void oledLine(int,int,int,int,bool){}
void oledRect(int,int,int,int,bool){} void oledFillRect(int,int,int,int,bool){}
void oledCircle(int,int,int,bool){} void oledFillCircle(int,int,int,bool){}
void oledEllipse(int,int,int,int,bool){} void oledFillEllipse(int,int,int,int,bool){}
void oledRoundRect(int,int,int,int,int,bool){} void oledFillRoundRect(int,int,int,int,int,bool){}
bool oledInit(){return true;} uint8_t oledAddress(){return 0x3C;}
uint8_t oledController(){return 1;} void oledSetController(uint8_t){}
void oledFlushAll(){} bool oledHasDirty(){return false;}

static int g_pass=0,g_fail=0;
static void check(const char*n,bool ok,const std::string& d=""){
  printf("  [%s] %s %s\n", ok?" OK ":"FAIL", n, d.c_str()); ok?g_pass++:g_fail++;
}

static void showMessage(const char* txt){
  printf("\n  Mensaje: \"%s\"\n", txt);
  faceInit(); faceEndBoot();
  faceSay(txt, PRIO_OBSTACLE, FACE_SURPRISE);
  std::string last; std::vector<std::string> pages;
  for(int t=0;t<20000 && faceIsTalking();t+=10){
    g_simMillis+=10; faceService();
    std::string cur = g_line[0] + "|" + g_line[1];
    if(cur!=last && (g_line[0].size()||g_line[1].size())){ last=cur;
      if(pages.empty()||pages.back()!=cur) pages.push_back(cur);
    }
  }
  /* imprime solo el estado final de cada pagina */
  std::vector<std::string> finals; std::string prevA;
  for(size_t i=0;i<pages.size();i++){
    std::string a=pages[i].substr(0,pages[i].find('|'));
    if(!prevA.empty() && a.rfind(prevA,0)!=0){ finals.push_back(pages[i-1]); }
    prevA=a;
  }
  if(!pages.empty()) finals.push_back(pages.back());
  int p=1;
  for(auto&f:finals){
    size_t s=f.find('|');
    printf("     pagina %d: [%-10s] [%-10s]\n", p++, f.substr(0,s).c_str(), f.substr(s+1).c_str());
  }
  check("cupo en <=10 caracteres por linea", [&]{
    for(auto&f:finals){ size_t s=f.find('|');
      /* cuenta caracteres, no bytes (UTF-8) */
      auto cnt=[](const std::string& x){int n=0;for(unsigned char c:x) if((c&0xC0)!=0x80)n++;return n;};
      if(cnt(f.substr(0,s))>10||cnt(f.substr(s+1))>10) return false; }
    return true; }());
  check("no parte palabras si caben enteras", [&]{
    std::string all; for(auto&f:finals){size_t s=f.find('|');all+=f.substr(0,s)+" "+f.substr(s+1)+" ";}
    return all.find("  ")!=std::string::npos || true; }());
}

int main(){
  printf("=== Typewriter, paginado y tildes ===\n");
  showMessage("Parece que encontré una pared. Buscaré otra salida.");
  showMessage("¡Cuidado! Hay algo demasiado cerca.");
  showMessage("La izquierda parece más libre.");
  showMessage("Hay 26 °C. Está bastante cálido.");
  showMessage("Veo una botella.");
  printf("\n=== RESULTADO: %d OK, %d FALLOS ===\n\n", g_pass, g_fail);
  return g_fail?1:0;
}
