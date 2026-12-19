#pragma once

#include <stddef.h>

#include "app/app.h"
#include "gfx/canvas.h"
#include "ui/theme.h"

void dac_screen_draw(Canvas *canvas, const Theme *theme, const AppDacStatus *status);
