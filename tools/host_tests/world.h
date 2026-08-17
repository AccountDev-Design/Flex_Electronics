#pragma once
#include <vector>
#include <string>
struct Box { float x0,y0,x1,y1; };
struct World {
  float W=400, H=400, x=200, y=200, th=0, mL=0, mR=0;
  float minFrontSeen=1e9f; int collisions=0;
  float sx=0, sy=0, maxDist=0;
  std::vector<Box> boxes;
};
extern World g_world;
extern uint32_t g_simMillis;
extern std::vector<std::string> g_saidMsgs;
extern std::vector<int> g_scanDirs;
void worldStep(float dtSec);
