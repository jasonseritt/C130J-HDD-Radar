#pragma once
// Runway overlay data (3.5" desktop build, RWY_FEATURES).
// The built-in table (runways_data.h) is searched once per home location; the
// nearest runways are kept as offsets in nautical miles for the radar to draw.
#include "app.h"
#if RWY_FEATURES

struct RwyNm { float n0, e0, n1, e1; };      // both ends, NM north / east of home

// Runways within RWY_RADIUS_NM of (lat, lon). Rebuilds only when the location changes.
const RwyNm* rwyNearby(float lat, float lon, int& count);
int rwyTotal();                               // runways in the built-in table

#endif
