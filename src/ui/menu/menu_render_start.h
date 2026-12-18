#ifndef OPTIC_MENU_RENDER_START_H
#define OPTIC_MENU_RENDER_START_H
#include <stdbool.h>
#include <stddef.h>
bool MenuValidateRenderStart(char *message, size_t size);
void MenuReportRenderFailure(const char *reason, int frame, bool spectral);
#endif
