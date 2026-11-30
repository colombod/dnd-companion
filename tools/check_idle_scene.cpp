// Run against the host build of the same LVGL used by the dial. An optional
// output path receives 360 x 360 RGB24 frames for inspection at 8 fps.
#include "../firmware/Companion/idle_scene.h"
#include "../firmware/Companion/backlight.h"
#include <lvgl.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <fstream>

namespace {
constexpr int side=360;
std::array<unsigned char,side*side*3> frame;
unsigned flushed;
void flush(lv_disp_drv_t *driver,const lv_area_t *area,lv_color_t *pixel) {
    flushed+=lv_area_get_size(area);
    for(int y=area->y1;y<=area->y2;++y) {
        for(int x=area->x1;x<=area->x2;++x,++pixel) {
            lv_color32_t rgb;
            rgb.full=lv_color_to32(*pixel);
            auto *out=&frame[(side*y+x)*3];
            out[0]=rgb.ch.red;out[1]=rgb.ch.green;out[2]=rgb.ch.blue;
        }
    }
    lv_disp_flush_ready(driver);
}
}
int main(int argc,char **argv) {
    lv_init();
    static lv_color_t strip[side*24];
    static lv_disp_draw_buf_t buffer;
    lv_disp_draw_buf_init(&buffer,strip,nullptr,side*24);
    static lv_disp_drv_t driver;
    lv_disp_drv_init(&driver);
    driver.hor_res=driver.ver_res=side;
    driver.draw_buf=&buffer;
    driver.flush_cb=flush;
    lv_disp_drv_register(&driver);
    auto *page=lv_scr_act();
    lv_obj_set_style_bg_color(page,lv_color_hex(0xee0088),0);
    lv_refr_now(nullptr);
    const auto original=frame;
    backlight::State light;
    light.level=1;
    const uint32_t start=UINT32_MAX-500;
    light.input(start);
    uint32_t now=start+backlight::idleMs;
    assert(!light.idle(now-1) && light.idle(now) && light.percent()==8);
    idle_scene::show(now);
    std::ofstream frames;
    if(argc==2) frames.open(argv[1],std::ios::binary);
    std::array<unsigned char,side*side*3> previous{};
    unsigned maxTransfer=0;
    for(int i=0;i<192;++i) {
        flushed=0;
        idle_scene::tick(now+125*i);
        lv_refr_now(nullptr);
        if(i) maxTransfer=std::max(maxTransfer,flushed);
        assert(frame!=previous);
        previous=frame;
        // No part of the sheet shows. A bright flare stays inside the glass.
        unsigned stars=0;
        for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
            const auto *rgb=&frame[(y*side+x)*3];
            assert(!(rgb[0]==original[0] && rgb[1]==original[1] && rgb[2]==original[2]));
            if((x-180)*(x-180)+(y-180)*(y-180)<178*178 && rgb[0]>200 && rgb[1]>160) ++stars;
        }
        assert(stars>12);
        if(frames.is_open()) frames.write(reinterpret_cast<const char *>(frame.data()),frame.size());
        // Compare the partial redraw with a complete repaint to catch old trails.
        lv_obj_invalidate(lv_layer_top());
        lv_refr_now(nullptr);
        assert(frame==previous);
    }
    assert(maxTransfer<side*side);
    lv_obj_set_style_bg_color(page,lv_color_hex(0x318474),0);
    lv_refr_now(nullptr);
    assert(frame==previous);
    assert(light.input(now+24000) && light.percent()==20);
    idle_scene::dismiss();
    lv_refr_now(nullptr);
    assert(lv_scr_act()==page && frame!=previous && frame!=original);
    assert(frame[0]==frame[(side*180+180)*3]);
    std::printf("192 distinct frames, no exposed sheet or stale trails. Maximum animated transfer %u / %d pixels. Woke to the updated page at 20%%.\n",maxTransfer,side*side);
}
