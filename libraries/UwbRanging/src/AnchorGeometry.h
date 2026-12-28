#pragma once

//////////////////////////////////////////

#include "Trilateration.h"

//////////////////////////////////////////
// An anchor calculates its own position (2D, all anchors at the same height) from the
// distances to the anchors with a lower id:
//
// - anchor 1: origin (0,0)
// - anchor 2: defines the direction of the x axis (x,0)
// - anchor 3: defines the side of the y axis: always y > 0
// - anchor 4: anywhere
//
// p: position of and distance to the anchors 1..id-1
// return false: not possible, e.g. the anchors are (nearly) in one line

inline bool CalcAnchorPosition(uint8_t id, const RangePoint *p, float &x, float &y)
{
  const float MinDistance = 0.3f; // m
  const float MaxError = 0.5f;    // m, deviation of the measured distances

  if (id == 1)
  {
    x = 0;
    y = 0;
    return true;
  }

  for (uint8_t i = 0; i < id - 1; i++)
  {
    if (!(p[i].distance >= MinDistance))
    {
      return false;
    }
  }

  if (id == 2)
  {
    x = p[0].distance;
    y = 0;
    return true;
  }

  if (id == 3)
  {
    float base = p[1].x; // distance anchor 1 - anchor 2
    if (!(base >= MinDistance))
    {
      return false;
    }

    float d1 = p[0].distance;
    float d2 = p[1].distance;
    float px = (d1 * d1 - d2 * d2 + base * base) / (2 * base);
    float py2 = d1 * d1 - px * px;
    if (!(py2 > 0))
    {
      return false;
    }

    float py = sqrtf(py2);
    if (py < MinDistance || py < 0.1f * base)
    {
      return false; // in one line, not accurate
    }

    x = px;
    y = py;
    return true;
  }

  float px, py, error;
  if (id != 4 || !Trilaterate(p, 3, px, py, error) || error > MaxError)
  {
    return false;
  }

  x = px;
  y = py;
  return true;
}
