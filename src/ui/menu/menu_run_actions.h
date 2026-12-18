#pragma once
#include "ui/sdl_menu_state.h"

enum {
    RUN_STUDY = 9,
    RUN_MATCH = 10,
    RUN_STILL = 11,
    RUN_DRAFT = 13,
    RUN_BALANCED = 14,
    RUN_FINAL = 15,
    RUN_ANGLE_DOWN = 16,
    RUN_ANGLE_UP = 17,
    RUN_EV_DOWN = 51,
    RUN_EV_UP = 52,
    RUN_COMPONENTS = 53,
    RUN_MODE = 30,
    RUN_NORMAL = 40,
};
void menu_run_action(int action, MenuRuntimeState *state);
