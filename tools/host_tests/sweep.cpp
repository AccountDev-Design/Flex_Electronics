#include "Arduino.h"
#include "config.h"
#include "navigation.h"
#include "ultrasonic.h"
#include "servos.h"
#include "world.h"
#include <cstdio>
static float runCorner(int seed,uint32_t ms,int&col){
  srand(seed);
  g_world=World(); g_world.W=400; g_world.H=400;
  g_world.x=20; g_world.y=20; g_world.th=225; g_world.sx=20; g_world.sy=20;
  g_simMillis=0;
  navInit(); navSetMode(MODE_AUTONOMOUS); navSetSpeed(60);
  for(uint32_t t=0;t<ms;t+=10){
    g_simMillis+=10; ultraService(); navService(); servosService(); worldStep(0.01f);
  }
  col=g_world.collisions;
  return g_world.maxDist;
}
int main(){
  int escaped=0,totalCol=0,n=60; float worst=1e9;
  for(int s=1;s<=n;s++){
    int c; float d=runCorner(s,120000,c);
    totalCol+=c; if(d>40) escaped++; if(d<worst) worst=d;
    if(d<=40) printf("  seed %2d: max %.0f cm (colisiones=%d)\n",s,d,c);
  }
  printf("Rincon: se despego en %d/%d intentos (max>40cm). Peor caso %.0f cm. Colisiones=%d\n",
         escaped,n,worst,totalCol);

  /* caja cerrada: comprobar que nunca choca y que siempre sigue activo */
  int boxCol=0; int stuckStates=0;
  for(int s=1;s<=30;s++){
    srand(s); g_world=World(); g_world.W=70; g_world.H=70;
    g_world.x=35; g_world.y=35; g_world.th=0; g_simMillis=0;
    navInit(); navSetMode(MODE_AUTONOMOUS); navSetSpeed(60);
    NavState last=ST_BOOT; int same=0,maxSame=0;
    for(uint32_t t=0;t<90000;t+=10){
      g_simMillis+=10; ultraService(); navService(); servosService(); worldStep(0.01f);
      NavState st=navGetState();
      if(st==last){ if(++same>maxSame) maxSame=same; } else { same=0; last=st; }
    }
    boxCol+=g_world.collisions;
    if(maxSame>1500) stuckStates++;   /* >15 s en el mismo estado = colgado */
  }
  printf("Caja cerrada: colisiones=%d, veces atascado en un estado >15s: %d/30\n",
         boxCol,stuckStates);
  return 0;
}
