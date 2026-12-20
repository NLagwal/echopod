#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/key_tracker.h"
#include "gfx/canvas.h"

typedef struct Screen Screen;
struct ListView;

typedef struct ScreenLayerHooks {
    bool (*begin)(Screen *screen, uint32_t now_ms);
    void (*adjust)(Screen *screen, int direction, bool fast, uint32_t now_ms);
    void (*finish)(Screen *screen, bool commit, uint32_t now_ms);
} ScreenLayerHooks;

typedef struct ScreenLayerBinding {
    Key anchor;
    const ScreenLayerHooks *hooks;
} ScreenLayerBinding;

typedef struct ScreenLayers {
    const ScreenLayerBinding *bindings;
    uint8_t count;
    void (*preview)(void *context, int index);
} ScreenLayers;

typedef enum ScreenActionType {
    SCREEN_ACTION_NONE,
    SCREEN_ACTION_PUSH,
    SCREEN_ACTION_POP,
    SCREEN_ACTION_POP_TO_ROOT
} ScreenActionType;

typedef struct ScreenAction {
    ScreenActionType type;
    Screen *target;
} ScreenAction;

struct Screen {
    const char *title;
    void *context;
    bool full_screen;
    bool paints_every_pixel;
    bool hold_volume_keys;
    bool stays_on_wake;
    bool select_on_press;
    bool modal;
    bool blocks_menu;
    void (*enter)(void *context, uint32_t now_ms);
    ScreenAction (*handle_key)(void *context, KeyEvent event, uint32_t now_ms);
    void (*update)(void *context, uint32_t now_ms);
    void (*draw)(void *context, Canvas *canvas);
    bool (*damage)(void *context, Rect *area);
    const ScreenLayers *layers;
    struct ListView *layer_list;
};

ScreenAction screen_action_none(void);
ScreenAction screen_action_push(Screen *target);
ScreenAction screen_action_pop(void);
ScreenAction screen_action_pop_to_root(void);
