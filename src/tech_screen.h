#pragma once

#include <stdbool.h>
#include <lvgl.h>
#include "tech.h"

void tech_screen_build(lv_obj_t *screen);
void tech_screen_show(bool show);
void tech_screen_refresh(void);
