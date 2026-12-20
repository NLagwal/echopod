#include "ui/choice_screen.h"

#include <stddef.h>

#include "ui/header.h"
#include "ui/list_navigation.h"
#include "ui/navigation.h"

static const char CHECK_MARK[] = "\xE2\x9C\x93";

static int option_count(const void *context)
{
    const ChoiceScreen *choice = context;
    return choice->config.option_count;
}

static const char *option_label(const void *context, int index)
{
    const ChoiceScreen *choice = context;
    if (choice->config.option_ids != NULL) {
        return i18n_text(choice->config.option_ids[index]);
    }
    return choice->config.options[index];
}

static const char *option_mark(const void *context, int index)
{
    const ChoiceScreen *choice = context;
    return choice->config.current(choice->config.context) == index ? CHECK_MARK : NULL;
}

static const char *option_detail(const void *context, int index)
{
    const ChoiceScreen *choice = context;
    return choice->config.detail != NULL ? choice->config.detail(choice->config.context, index)
                                         : option_mark(context, index);
}

static ScreenAction choose_option(void *context, int index)
{
    ChoiceScreen *choice = context;
    choice->config.choose(choice->config.context, index);
    return screen_action_pop();
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    ChoiceScreen *choice = context;
    ListSelection selection = {.select = choose_option, .hold = NULL, .context = choice};
    int previous = choice->list.selected;
    ScreenAction action = list_navigation_handle(&choice->list, event, now_ms, selection);
    NavigationIntent intent = navigation_from_key(event).intent;
    if (intent == NAVIGATION_SELECT) {
        return action;
    }
    if (action.type == SCREEN_ACTION_POP || action.type == SCREEN_ACTION_POP_TO_ROOT) {
        if (choice->config.cancel != NULL) {
            choice->config.cancel(choice->config.context);
        }
    } else if (choice->list.selected != previous && choice->config.preview != NULL) {
        choice->config.preview(choice->config.context, choice->list.selected);
    }
    return action;
}

static void enter(void *context, uint32_t now_ms)
{
    ChoiceScreen *choice = context;
    choice->now_ms = now_ms;
    list_view_select(&choice->list, choice->config.current(choice->config.context), now_ms);
}

static void update(void *context, uint32_t now_ms)
{
    ChoiceScreen *choice = context;
    choice->now_ms = now_ms;
}

static void draw(void *context, Canvas *canvas)
{
    ChoiceScreen *choice = context;
    const Theme *theme = choice->config.theme;
    header_draw(canvas, theme, choice->config.title);
    list_view_draw(&choice->list, canvas, theme_content_area(theme), choice->now_ms);
}

static bool take_damage(void *context, Rect *area)
{
    ChoiceScreen *choice = context;
    return list_view_take_damage(&choice->list, area);
}

static void layer_preview(void *context, int index)
{
    ChoiceScreen *choice = context;
    if (choice->config.preview != NULL) {
        choice->config.preview(choice->config.context, index);
    }
}

static const ScreenLayers CHOICE_LAYERS = {
    .preview = layer_preview,
};

Screen *choice_screen_init(ChoiceScreen *choice, ChoiceConfig config)
{
    choice->config = config;
    choice->now_ms = 0;
    choice->model = (ListModel){
        .context = choice, .count = option_count, .label = option_label, .detail = option_detail};
    list_view_init(&choice->list, &choice->model, config.theme, 0);
    choice->screen = (Screen){
        .title = config.title,
        .context = choice,
        .select_on_press = true,
        .modal = true,
        .blocks_menu = true,
        .enter = enter,
        .handle_key = handle_key,
        .update = update,
        .draw = draw,
        .damage = take_damage,
        .layers = &CHOICE_LAYERS,
        .layer_list = &choice->list,
    };
    return &choice->screen;
}
