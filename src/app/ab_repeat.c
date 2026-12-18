#include "ab_repeat.h"
#include "core/i18n.h"
PlayerMark ab_repeat_step(Player *player, Toast *toast, uint32_t now_ms)
{
    PlayerMark mark = player_repeat_mark(player);
    StringId text = mark == PLAYER_MARK_REFUSED    ? STR_AB_AFTER_A
                    : mark == PLAYER_MARK_NO_TRACK ? STR_MENU_NOTHING_IS_PLAYING
                    : mark == PLAYER_MARK_A        ? STR_AB_A
                    : mark == PLAYER_MARK_B        ? STR_BUTTONS_ACTION_AB_REPEAT
                                                   : STR_AB_OFF;
    toast_show(toast, i18n_text(text), now_ms);
    return mark;
}
