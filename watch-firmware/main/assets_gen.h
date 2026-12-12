// Picks the generated asset table for the edition chosen in menuconfig (WATCH_EDITION).
// The tables themselves come from scripts/render_assets.py --edition girl|boy.
#pragma once
#include "sdkconfig.h"

#if CONFIG_WATCH_EDITION_BOY
#include "assets_gen_boy.h"
#else
#include "assets_gen_girl.h"
#endif
