#include "TouchMap.h"
#include <math.h>
#include <stdlib.h>

bool TouchMap::learn(const int r[3][2], const int s[3][2]) {
  int ux = r[1][0] - r[0][0], uy = r[1][1] - r[0][1], vx = r[2][0] - r[1][0], vy = r[2][1] - r[1][1];
  // One raw axis must follow the long side and the other the short side, each by a good part of its range.
  int along = abs(ux) > abs(uy) ? abs(ux) : abs(uy), across = abs(ux) > abs(uy) ? abs(vy) : abs(vx);
  int stray1 = abs(ux) > abs(uy) ? abs(uy) : abs(ux), stray2 = abs(ux) > abs(uy) ? abs(vx) : abs(vy);
  if (along < 1200 || across < 1000 || stray1 * 5 > along || stray2 * 5 > across) return false;
  float det = (float)ux * vy - (float)uy * vx;
  int px = s[1][0] - s[0][0], py = s[1][1] - s[0][1], qx = s[2][0] - s[1][0], qy = s[2][1] - s[1][1];
  a = (px * (float)vy - qx * (float)uy) / det;
  b = (qx * (float)ux - px * (float)vx) / det;
  d = (py * (float)vy - qy * (float)uy) / det;
  e = (qy * (float)ux - py * (float)vx) / det;
  c = s[0][0] - a * r[0][0] - b * r[0][1];
  f = s[0][1] - d * r[0][0] - e * r[0][1];
  return true;
}

void TouchMap::find(int rx, int ry, int& x, int& y) const {
  x = lroundf(a * rx + b * ry + c);
  y = lroundf(d * rx + e * ry + f);
  x = x < 0 ? 0 : x > 319 ? 319 : x;
  y = y < 0 ? 0 : y > 239 ? 239 : y;
}
