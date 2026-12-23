#pragma once

//////////////////////////////////////////

#include <math.h>
#include <stdint.h>

//////////////////////////////////////////
// Calculate the position (2D) from the distances to at least 3 fixed points

struct RangePoint
{
  float x;
  float y;
  float distance; // horizontal
};

// error: mean deviation (rms) of the measured distances
// return false: not enough points or all points (nearly) in one line
inline bool Trilaterate(const RangePoint *p, uint8_t count, float &x, float &y, float &error)
{
  if (count < 3)
  {
    return false;
  }

  // start value: difference to the first circle => linear equations, least squares
  float a11 = 0, a12 = 0, a22 = 0, b1 = 0, b2 = 0;
  for (uint8_t i = 1; i < count; i++)
  {
    float ax = 2 * (p[i].x - p[0].x);
    float ay = 2 * (p[i].y - p[0].y);
    float b = p[0].distance * p[0].distance - p[i].distance * p[i].distance //
              + p[i].x * p[i].x - p[0].x * p[0].x + p[i].y * p[i].y - p[0].y * p[0].y;
    a11 += ax * ax;
    a12 += ax * ay;
    a22 += ay * ay;
    b1 += ax * b;
    b2 += ay * b;
  }

  float det = a11 * a22 - a12 * a12;
  if (det <= 0.01f * (a11 + a22) * (a11 + a22))
  {
    return false;
  }

  float px = (b1 * a22 - b2 * a12) / det;
  float py = (b2 * a11 - b1 * a12) / det;

  // Gauss-Newton: minimize the deviation of the distances
  for (uint8_t iteration = 0; iteration < 8; iteration++)
  {
    a11 = a12 = a22 = b1 = b2 = 0;
    for (uint8_t i = 0; i < count; i++)
    {
      float dx = px - p[i].x;
      float dy = py - p[i].y;
      float d = sqrtf(dx * dx + dy * dy);
      if (d < 0.001f)
      {
        continue;
      }
      dx /= d;
      dy /= d;
      float r = p[i].distance - d;
      a11 += dx * dx;
      a12 += dx * dy;
      a22 += dy * dy;
      b1 += dx * r;
      b2 += dy * r;
    }

    det = a11 * a22 - a12 * a12;
    if (det < 0.001f)
    {
      break; // keep the last value
    }

    float stepX = (b1 * a22 - b2 * a12) / det;
    float stepY = (b2 * a11 - b1 * a12) / det;
    px += stepX;
    py += stepY;

    if (fabsf(stepX) + fabsf(stepY) < 0.001f)
    {
      break;
    }
  }

  float sum = 0;
  for (uint8_t i = 0; i < count; i++)
  {
    float dx = px - p[i].x;
    float dy = py - p[i].y;
    float r = p[i].distance - sqrtf(dx * dx + dy * dy);
    sum += r * r;
  }

  x = px;
  y = py;
  error = sqrtf(sum / count);
  return isfinite(x) && isfinite(y) && isfinite(error);
}
