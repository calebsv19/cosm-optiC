#pragma once
#include "app/scene_atmosphere_attachment.h"
#include "ui/menu_scene_project_summary.h"
#include <stdbool.h>

bool menu_scene_metadata_poll(bool refresh);
void menu_scene_metadata_end(void);
bool menu_scene_metadata_waiting(void);
bool menu_scene_metadata_attachment(SceneAtmosphereAttachment *out);
bool menu_scene_metadata_project(RayTracingMenuSceneProjectSummary *out);
bool menu_scene_metadata_pair(const char *path, int *kind, char *source, size_t size);

#include "menu_review.h"
bool menu_review_current(MenuReview *out);
