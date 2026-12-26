#pragma once
#include <LovyanGFX.hpp>
#include "dash.h"

// Draws the whole 800x480 cluster from the driver's current values and d.
// Draw into an LGFX_Sprite and push that, so the screen does not flicker.
void drawScreen(lgfx::LGFXBase &g, const Dash &d);
