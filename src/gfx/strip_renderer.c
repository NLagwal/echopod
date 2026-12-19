#include "gfx/strip_renderer.h"

#include <stddef.h>

static int min_of(int first, int second)
{
    return first < second ? first : second;
}

static void render_strip(const StripRenderer *renderer, Rect strip, FrameDrawer drawer,
                         FrameSink sink)
{
    Canvas canvas = canvas_make(renderer->strip_pixels, strip);
    if (!renderer->drawer_paints_everything && renderer->backdrop.draw != NULL) {
        renderer->backdrop.draw(renderer->backdrop.context, &canvas);
        canvas.backdrop_painted = true;
    } else if (!renderer->drawer_paints_everything) {
        canvas_clear(&canvas, renderer->background);
    }
    drawer.draw(drawer.context, &canvas);
    sink.write(sink.context, strip, renderer->strip_pixels);
}

void strip_renderer_render_area(const StripRenderer *renderer, FrameDrawer drawer, FrameSink sink,
                                Rect area)
{
    int first = area.y < 0 ? 0 : area.y;
    int last = area.y + area.height;
    if (last > renderer->screen_height) {
        last = renderer->screen_height;
    }
    for (int top = first; top < last;) {
        int height = min_of(renderer->strip_height, last - top);
        Rect strip = {0, top, renderer->screen_width, height};
        render_strip(renderer, strip, drawer, sink);
        top += height;
    }
}

void strip_renderer_render(const StripRenderer *renderer, FrameDrawer drawer, FrameSink sink)
{
    strip_renderer_render_area(renderer, drawer, sink,
                               (Rect){0, 0, renderer->screen_width, renderer->screen_height});
}
