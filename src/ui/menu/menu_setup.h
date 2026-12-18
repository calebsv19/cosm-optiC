#pragma once
#include "ui/sdl_menu_input.h"
void menu_setup_begin(void);
void menu_apply_mesh_normal_default(void);
bool menu_setup_visible(void);
void menu_setup_draw(SDL_Renderer *, TTF_Font *, MenuRuntimeState *, int, int);
bool menu_setup_event(SDL_Event *, TTF_Font **, MenuRuntimeState *, bool *,
                      bool *);
void menu_setup_launch(MenuRuntimeState *, bool *, bool *, bool);
