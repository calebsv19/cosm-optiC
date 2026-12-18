#include "ui/menu_shared_controls.h"
#include "ui/menu/sdl_menu_render_internal.h"

#include <stdio.h>
#include <string.h>

#include "app/animation.h"
#include "config/config_manager.h"
#include "ui/scene_source_ui_labels.h"
#include "ui/scene_catalog_labels.h"
#include "ui/shared_hud_text.h"
#include "render/text_draw.h"
#include "ui/shared_theme_font_adapter.h"

static const char* menu_render_selected_scene_source_path(void) {
    const int source = animation_config_scene_source_clamp(animSettings.sceneSource);
    if (source == SCENE_SOURCE_RUNTIME_SCENE) {
        return animSettings.runtimeScenePath;
    }
    if (source == SCENE_SOURCE_FLUID_MANIFEST) {
        return animSettings.fluidManifest;
    }
    return "";
}

static bool manifest_option_is_selected(const ManifestOption *option) {
    int selected_source = animation_config_scene_source_clamp(animSettings.sceneSource);
    const char *selected_path = menu_render_selected_scene_source_path();
    int option_source = animation_config_scene_source_clamp(option ? option->source : SCENE_SOURCE_CONFIG_2D);
    if (!option) return false;
    if (selected_source != option_source) return false;
    if (option_source == SCENE_SOURCE_CONFIG_2D) return true;
    return selected_path[0] && strcmp(selected_path, option->path) == 0;
}

void menu_render_format_manifest_button_label(MenuRuntimeState* state,
                                              char *out,
                                              size_t out_size) {
    (void)state;
    scene_source_ui_format_active_button_label(out, out_size);
}

void menu_render_draw_manifest_dropdown(SDL_Renderer *renderer,
                                        TTF_Font *font,
                                        MenuRuntimeState* state,
                                        const MenuButtonLayout* buttons,
                                        const MenuScreenLayout* screen_layout) {
    RayTracingThemePalette palette = {0};
    const bool has_shared_palette = ray_tracing_shared_theme_resolve_palette(&palette);
    SDL_Rect panel_rect = {0, 0, 0, 0};
    if (!state || !buttons) return;
    int line_height=18;
    (void)ray_tracing_text_line_height(renderer,font,&line_height);
    if (line_height<18) line_height=18;
    bool library=animSettings.spaceMode==SPACE_MODE_3D;
    int item_height=library?line_height+10:line_height*2+10;
    state->sceneFilterRect=state->sceneClearRect=(SDL_Rect){0};
    state->manifestItemHeight=item_height;

    if (screen_layout && screen_layout->manifestReserveRect.w > 0 &&
        screen_layout->manifestReserveRect.h > 0) {
        panel_rect = screen_layout->manifestReserveRect;
    } else {
        int available = 0;
        panel_rect.x = buttons->inputRootValueRect.x;
        panel_rect.y = buttons->loadSceneRect.y + buttons->loadSceneRect.h + 6;
        panel_rect.w = (buttons->inputRootApplyRect.x + buttons->inputRootApplyRect.w) - panel_rect.x;
        available = (screen_layout ? (screen_layout->leftPanelRect.y + screen_layout->leftPanelRect.h - 18)
                                   : SDL_MENU_RENDER_MANIFEST_FALLBACK_BOTTOM_Y) - panel_rect.y;
        panel_rect.h = SDL_MENU_RENDER_MANIFEST_PANEL_MIN_HEIGHT;
        if (available > SDL_MENU_RENDER_MANIFEST_PANEL_MIN_HEIGHT) panel_rect.h = available;
        if (panel_rect.h > SDL_MENU_RENDER_MANIFEST_PANEL_MAX_HEIGHT) {
            panel_rect.h = SDL_MENU_RENDER_MANIFEST_PANEL_MAX_HEIGHT;
        }
    }

    {
        const int min_h = item_height +
                          SDL_MENU_RENDER_MANIFEST_ITEM_PADDING * 2 + 4;
        if (!library && panel_rect.h < min_h) panel_rect.h = min_h;
    }
    if (panel_rect.w <= 0 || panel_rect.h <= 0) {
        state->manifestPanelRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestListRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestScrollbarRect = (SDL_Rect){0, 0, 0, 0};
        state->manifestScrollbarVisible = false;
        state->manifestThumbHeight = 0.0f;
        state->manifestTrackHeight = 0.0f;
        return;
    }

    state->manifestPanelRect = panel_rect;
    if (has_shared_palette) {
        SDL_SetRenderDrawColor(renderer,
                               palette.panel_fill.r, palette.panel_fill.g,
                               palette.panel_fill.b, palette.panel_fill.a);
    } else {
        SDL_SetRenderDrawColor(renderer, 28, 28, 30, 230);
    }
    SDL_RenderFillRect(renderer, &state->manifestPanelRect);
    if (has_shared_palette) {
        SDL_SetRenderDrawColor(renderer,
                               palette.panel_border.r, palette.panel_border.g,
                               palette.panel_border.b, palette.panel_border.a);
    } else {
        SDL_SetRenderDrawColor(renderer, 80, 80, 90, 255);
    }
    SDL_RenderDrawRect(renderer, &state->manifestPanelRect);

    int list_x = panel_rect.x + SDL_MENU_RENDER_MANIFEST_ITEM_PADDING;
    int list_y = panel_rect.y + SDL_MENU_RENDER_MANIFEST_ITEM_PADDING;
    int list_w = panel_rect.w - SDL_MENU_RENDER_MANIFEST_ITEM_PADDING * 2 -
                 SDL_MENU_RENDER_MANIFEST_SCROLLBAR_WIDTH - 4;
    if (list_w < 40) list_w = 40;
    int list_h = panel_rect.h - SDL_MENU_RENDER_MANIFEST_ITEM_PADDING * 2;


    int visible_indices[SDL_MENU_MAX_MANIFEST_OPTIONS];
    int visible_count = 0;
    for (int i = 0; i < (int)state->manifestOptionCount; ++i) {
        if (menu_state_manifest_option_visible(state, &state->manifestOptions[i])) {
            visible_indices[visible_count++] = i;
        }
    }

    int filter_h=line_height+12;
    if (library && list_h>=filter_h+item_height+4) {
        int full=panel_rect.w-2*SDL_MENU_RENDER_MANIFEST_ITEM_PADDING;
        int clear=0;
        ray_tracing_text_measure_utf8(renderer,font,"Clear",&clear,NULL);
        clear+=22;
        state->sceneFilterRect=(SDL_Rect){list_x,list_y,full-clear-6,filter_h};
        state->sceneClearRect=(SDL_Rect){list_x+full-clear,list_y,clear,filter_h};
        char prompt[144];
        if (state->sceneFilter[0] || state->filteringScenes)
            snprintf(prompt,sizeof(prompt),"Find   %s%s",state->sceneFilter,state->filteringScenes?"|":"");
        else snprintf(prompt,sizeof(prompt),"Search scenes   (%d)",visible_count);
        menu_shared_controls_button(state,MENU_CONTROL_sceneFilter,renderer,font,&state->sceneFilterRect,
                                    prompt,state->filteringScenes || state->sceneFilter[0]);
        menu_shared_controls_button(state,MENU_CONTROL_sceneClear,renderer,font,&state->sceneClearRect,
                                    "Clear",false);
        list_y+=filter_h+4;
        list_h-=filter_h+4;
    }
    if (library && list_h>=item_height) {
        int spare=list_h%item_height;
        list_y+=spare/2;
        list_h-=spare;
    }
    state->manifestListRect=(SDL_Rect){list_x,list_y,list_w,list_h};
    if (library && state->revealScene) {
        for(int row=0;row<visible_count;row++)
            if(manifest_option_is_selected(&state->manifestOptions[visible_indices[row]])) {
                int start=(row+1)*item_height-list_h;
                state->manifestScroll=start>0?(float)start:0;
                break;
            }
        state->revealScene=false;
    }
    const char *catalog_paths[SDL_MENU_MAX_MANIFEST_OPTIONS];
    for (size_t i=0;i<state->manifestOptionCount;++i) catalog_paths[i]=state->manifestOptions[i].path;

    int content_h = visible_count * item_height;
    state->manifestMaxScroll = (content_h > list_h) ? (float)(content_h - list_h) : 0.0f;
    state->manifestScrollbarVisible = state->manifestMaxScroll > 0.5f;
    menu_state_manifest_clamp_scroll(state);
    state->manifestTrackHeight = (float)list_h;
    state->manifestThumbHeight = 0.0f;
    state->manifestScrollbarRect = (SDL_Rect){0, 0, 0, 0};

    {
        SDL_Rect viewport = {list_x, list_y, list_w + SDL_MENU_RENDER_MANIFEST_SCROLLBAR_WIDTH + 4, list_h};
        MenuScroll *scroll = &state->scrolls[MENU_SCROLL_SCENE];
        menu_scroll_setup(scroll, viewport, content_h, &state->manifestScroll);
        menu_scroll_draw(renderer, scroll);
        state->manifestScrollbarRect = scroll->layout.thumb;
        state->manifestThumbHeight = scroll->layout.thumb.h;
        state->manifestTrackHeight = scroll->layout.track.h;
    }

    int first_index = (int)(state->manifestScroll / item_height);
    int y_offset = -(int)state->manifestScroll % item_height;
    SDL_Rect prev_clip = {0, 0, 0, 0};
    SDL_bool clip_was_enabled = SDL_RenderIsClipEnabled(renderer);
    if (clip_was_enabled) {
        SDL_RenderGetClipRect(renderer, &prev_clip);
    }
    SDL_RenderSetClipRect(renderer, &state->manifestListRect);
    for (int row = first_index; row < visible_count; ++row) {
        int i = visible_indices[row];
        int item_y = list_y + y_offset + (row - first_index) * item_height;
        if (item_y >= list_y + list_h) break;
        SDL_Rect item_rect = {list_x, item_y, list_w, item_height};
        bool is_selected = manifest_option_is_selected(&state->manifestOptions[i]);
        if (has_shared_palette) {
            SDL_Color fill = is_selected ? palette.accent_primary : palette.button_fill;
            if (is_selected) {
                fill = menu_render_ensure_highlight_fill_contrast(fill,
                                                                  palette.text_primary,
                                                                  palette.panel_fill);
            }
            SDL_SetRenderDrawColor(renderer, fill.r, fill.g, fill.b, 255);
        } else {
            SDL_SetRenderDrawColor(renderer,
                                   is_selected ? 70 : 50,
                                   is_selected ? 120 : 70,
                                   is_selected ? 90 : 70,
                                   255);
        }
        SDL_RenderFillRect(renderer, &item_rect);
        if (has_shared_palette) {
            SDL_SetRenderDrawColor(renderer,
                                   palette.panel_border.r, palette.panel_border.g,
                                   palette.panel_border.b, palette.panel_border.a);
        } else {
            SDL_SetRenderDrawColor(renderer, 20, 20, 20, 255);
        }
        SDL_RenderDrawRect(renderer, &item_rect);
        SDL_Color text_color;
        if (has_shared_palette) {
            SDL_Color item_fill = is_selected
                                      ? menu_render_ensure_highlight_fill_contrast(palette.accent_primary,
                                                                                   palette.text_primary,
                                                                                   palette.panel_fill)
                                      : palette.button_fill;
            text_color = menu_render_choose_readable_text(item_fill, palette.text_primary);
        } else {
            text_color = is_selected ? (SDL_Color){220, 240, 220, 255}
                                     : (SDL_Color){230, 230, 230, 255};
        }
        char label_fit[256];
        if (library) {
            // Keep source badges. Only duplicate leaf names need a parent qualifier.
            const char *name=state->manifestOptions[i].name;
            if (!strncmp(name,"runtime: ",9)) name+=9;
            char directory[PATH_MAX], line[PATH_MAX];
            scene_catalog_directory_label(catalog_paths[i],catalog_paths,state->manifestOptionCount,
                                          directory,sizeof(directory));
            char *leaf=strrchr(directory,'/');
            if (leaf) {
                *leaf=0;
                snprintf(line,sizeof(line),"%s   /   %s",name,directory);
            } else snprintf(line,sizeof(line),"%s",name);
            menu_render_fit_text_to_width(font,line,item_rect.w-16,label_fit,sizeof(label_fit));
            ray_tracing_shared_hud_text(renderer,font,
                (SDL_Rect){item_rect.x+8,item_rect.y+5,item_rect.w-16,line_height},label_fit,text_color);
            continue;
        }
        menu_render_fit_text_to_width(font,
                                      state->manifestOptions[i].name,
                                      item_rect.w - 12,
                                      label_fit,
                                      sizeof(label_fit));
        ray_tracing_shared_hud_text(renderer,font,
            (SDL_Rect){item_rect.x+6,item_rect.y+3,item_rect.w-12,line_height},label_fit,text_color);
        char provenance[PATH_MAX], provenance_fit[256];
        scene_catalog_directory_label(state->manifestOptions[i].path,catalog_paths,
            state->manifestOptionCount,provenance,sizeof(provenance));
        menu_render_fit_text_to_width(font,provenance,item_rect.w-12,provenance_fit,sizeof(provenance_fit));
        ray_tracing_shared_hud_text(renderer,font,
            (SDL_Rect){item_rect.x+6,item_rect.y+line_height+6,item_rect.w-12,line_height},provenance_fit,text_color);

    }

    if (visible_count == 0) {
        SDL_Color color = has_shared_palette ? palette.text_muted
                                             : (SDL_Color){210, 210, 210, 255};
        menu_render_draw_text_color(renderer,
                                    font,
                                    list_x,
                                    list_y + 4,
                                    color,
                                    library && state->sceneFilter[0]?"No matches. Clear the search.":"No scene sources found");
    }
    if (clip_was_enabled) {
        SDL_RenderSetClipRect(renderer, &prev_clip);
    } else {
        SDL_RenderSetClipRect(renderer, NULL);
    }
}
