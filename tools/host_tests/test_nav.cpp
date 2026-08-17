#include "Arduino.h"
#include "config.h"
#include "navigation.h"
#include "ultrasonic.h"
#include "servos.h"
#include "world.h"
#include <cstdio>
#include <map>

static std::map<int,int> g_stateHits;
static int g_pass=0, g_fail=0;
static void check(const char* name, bool ok, const char* detail=""){
  printf("  [%s] %s %s\n", ok?" OK ":"FAIL", name, detail);
  if(ok) g_pass++; else g_fail++;
}

/* Corre la simulacion N milisegundos con paso de 10 ms. */
static void run(uint32_t ms){
  for(uint32_t t=0;t<ms;t+=10){
    g_simMillis += 10;
    ultraService();
    navService();
    servosService();
    worldStep(0.01f);
    g_stateHits[(int)navGetState()]++;
  }
}

static void reset(float x,float y,float th){
  g_world.x=x; g_world.y=y; g_world.th=th; g_world.sx=x; g_world.sy=y; g_world.maxDist=0; g_world.mL=g_world.mR=0;
  g_world.minFrontSeen=1e9f; g_world.collisions=0;
  g_stateHits.clear(); g_saidMsgs.clear(); g_scanDirs.clear();
  navInit(); navSetMode(MODE_AUTONOMOUS); navSetSpeed(60);
}

int main(){
  srand(12345);
  printf("\n=== 1. Sala abierta: 60 s explorando ===\n");
  g_world = World(); g_world.W=400; g_world.H=400;
  reset(200,200,0);
  run(60000);
  check("nunca choca", g_world.collisions==0,
        ("colisiones="+std::to_string(g_world.collisions)).c_str());
  check("llego a EXPLORE", g_stateHits[ST_EXPLORE]>100);
  check("detecto obstaculos", g_stateHits[ST_OBSTACLE_DETECTED]>0);

  printf("\n=== 2. Caja cerrada de 70x70: imposible salir ===\n");
  g_world = World(); g_world.W=70; g_world.H=70;
  reset(35,35,0);
  run(120000);
  check("no choca dentro de la caja", g_world.collisions==0,
        ("colisiones="+std::to_string(g_world.collisions)).c_str());
  check("activo el anti-atasco (RECOVER)", g_stateHits[ST_RECOVER]>0,
        ("ticks RECOVER="+std::to_string(g_stateHits[ST_RECOVER])).c_str());
  check("siguio intentandolo, no se colgo",
        g_stateHits[ST_SCAN_LEFT]>0 && g_stateHits[ST_ESCAPE_TURN]>0);
  check("ningun estado acaparo todo el tiempo",
        g_stateHits[ST_EXPLORE] < 11000 && g_stateHits[ST_ESCAPE_TURN] < 11000);

  int L=0,R=0,E=0;
  for(int d : g_scanDirs){ if(d<0)L++; else if(d>0)R++; else E++; }
  printf("     decisiones de giro: izq=%d der=%d iguales=%d (total %d)\n",
         L,R,E,(int)g_scanDirs.size());
  check("tomo muchas decisiones de escape distintas", g_scanDirs.size()>=5);
  bool strictAlternate = g_scanDirs.size()>=6;
  for(size_t i=1;i<g_scanDirs.size() && strictAlternate;i++)
    if(g_scanDirs[i]==g_scanDirs[i-1]) strictAlternate=false;
  check("no alterna izq/der de forma rigida", !strictAlternate);
  printf("     estados visitados: ");
  for(auto&kv:g_stateHits) printf("%s=%d ", navStateName((NavState)kv.first), kv.second);
  printf("\n");

  printf("\n=== 3. Rincon: verifica que acaba saliendo ===\n");
  g_world = World(); g_world.W=400; g_world.H=400;
  reset(20,20,225);            /* de morros contra la esquina */
  run(60000);
  check("no choca en el rincon", g_world.collisions==0,
        ("colisiones="+std::to_string(g_world.collisions)).c_str());
  printf("     se alejo hasta %.0f cm de la esquina\n", g_world.maxDist);
  check("consiguio despegarse de la esquina", g_world.maxDist > 40.0f);
  check("sin choques acumulados", g_world.collisions==0);

  printf("\n=== 4. STOP y failsafe manual ===\n");
  g_world = World(); reset(200,200,0);
  run(3000);
  navEmergencyStop();
  run(500);
  check("STOP para los motores", g_world.mL==0 && g_world.mR==0);
  check("estado = STOPPED", navGetState()==ST_STOPPED);
  navResume(); navSetMode(MODE_MANUAL);
  run(200);
  navManualCommand(DRIVE_FORWARD);
  run(300);
  check("manual avanza", g_world.mL>0);
  run(1500);                    /* sin renovar el comando */
  check("failsafe para tras el timeout", g_world.mL==0 && g_world.mR==0);

  printf("\n=== RESULTADO: %d OK, %d FALLOS ===\n\n", g_pass, g_fail);
  return g_fail?1:0;
}
