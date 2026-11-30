#include "idle_scene.h"
#include <lvgl.h>
#include <algorithm>

namespace idle_scene {
namespace {
constexpr int strands=3, samples=23, sparkCount=13;
constexpr int period=24000;
constexpr uint32_t frameMs=125;
lv_obj_t *cover=nullptr;
uint32_t started, lastFrame;
lv_point_t ribbon[strands][samples], sparks[sparkCount];
lv_opa_t sparkLight[sparkCount];
lv_area_t bounds;
int shimmer;

// All geometry repeats smoothly every 24 seconds. Sampling the flight path
// backwards keeps the gold tip in front of the wake through every turn.
int wave(int degrees, int amplitude) {
    return lv_trigo_sin((degrees%360+360)%360)*amplitude/32767;
}
lv_point_t flight(int time) {
    const int a=time*360/period;
    return {lv_coord_t(180+wave(a,105)+wave(3*a+35,24)),
            lv_coord_t(180+wave(2*a+26,79)+wave(3*a-15,21))};
}
void include(lv_point_t p,int extent) {
    bounds.x1=std::min<int>(bounds.x1,p.x-extent);
    bounds.x2=std::max<int>(bounds.x2,p.x+extent);
    bounds.y1=std::min<int>(bounds.y1,p.y-extent);
    bounds.y2=std::max<int>(bounds.y2,p.y+extent);
}
void pose(int time) {
    bounds={359,359,0,0};
    const int ripple=time*360/3000;
    shimmer=wave(ripple,3);
    for(int i=0;i<samples;++i) {
        const lv_point_t p=flight(time+period-i*120);
        const int spread=wave(i*130/(samples-1),17);
        for(int j=0;j<strands;++j) {
            const int bend=ripple-i*18+j*120;
            auto &q=ribbon[j][i];
            q={lv_coord_t(p.x+wave(bend,spread)),lv_coord_t(p.y+wave(bend+70,spread))};
            include(q,i==0?24:10);
        }
    }
    for(int i=0;i<sparkCount;++i) {
        const int age=(time+263*i)%3000;
        const auto p=flight(time+period-age);
        const int angle=137*i+ripple/2;
        const int spread=3+age/90;
        sparks[i]={lv_coord_t(p.x+wave(angle,spread)),lv_coord_t(p.y+wave(angle+90,spread))};
        const int fade=std::min({age,3000-age,450});
        sparkLight[i]=(150+wave(i*103+ripple,65))*fade/450;
        include(sparks[i],3);
    }
}
void stroke(lv_draw_ctx_t *ctx,lv_point_t a,lv_point_t b,int width,uint32_t color,int opacity) {
    lv_draw_line_dsc_t pen;
    lv_draw_line_dsc_init(&pen);
    pen.width=width;pen.color=lv_color_hex(color);pen.opa=opacity;
    pen.round_start=pen.round_end=true;
    lv_draw_line(ctx,&pen,&a,&b);
}
void glow(lv_draw_ctx_t *ctx,lv_point_t p,int radius,uint32_t color,int opacity) {
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.radius=LV_RADIUS_CIRCLE;paint.bg_color=lv_color_hex(color);paint.bg_opa=opacity;
    const lv_area_t area={lv_coord_t(p.x-radius),lv_coord_t(p.y-radius),
                          lv_coord_t(p.x+radius),lv_coord_t(p.y+radius)};
    lv_draw_rect(ctx,&paint,&area);
}
void draw(lv_event_t *event) {
    auto *ctx=lv_event_get_draw_ctx(event);
    if (!_lv_area_is_on(ctx->clip_area,&bounds)) return;
    const uint32_t haze[]={0x267588,0x6335a1,0xb95740};
    const uint32_t silk[]={0x57eced,0xc798ff,0xffcc86};
    for(int pass=0;pass<2;++pass) {
        for(int i=samples-1;i>0;--i) {
            const int light=samples-i;
            for(int j=0;j<strands;++j) {
                stroke(ctx,ribbon[j][i],ribbon[j][i-1],pass?1+light/9:6+light/3,
                       pass?silk[j]:haze[j],pass?18+light*8:14+light*3);
            }
        }
    }
    for(int i=0;i<sparkCount;++i) {
        glow(ctx,sparks[i],i%4==0?2:1,i%2?0xffc781:0x8ee8f2,sparkLight[i]);
    }
    const auto tip=ribbon[0][0];
    // Successive translucent haloes soften the transition into the night sky.
    for(int r=22;r>=4;r-=2) glow(ctx,tip,r,0xffae68,6+(22-r)*2);
    const int ray=20+shimmer;
    stroke(ctx,{lv_coord_t(tip.x-ray),lv_coord_t(tip.y+4)},
               {lv_coord_t(tip.x+ray),lv_coord_t(tip.y-4)},1,0xffe5b5,210);
    stroke(ctx,{lv_coord_t(tip.x-2),lv_coord_t(tip.y-ray/2)},
               {lv_coord_t(tip.x+2),lv_coord_t(tip.y+ray/2)},1,0xffe5b5,195);
    glow(ctx,tip,4,0xffc880,235);
    glow(ctx,tip,2,0xfff4d8,255);
}
} // namespace

void show(uint32_t now) {
    if (cover) return;
    started=lastFrame=now;
    pose(0);
    // The top layer survives normal sheet redraws and covers every static label.
    cover=lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(cover);
    lv_obj_set_size(cover,360,360);
    lv_obj_set_style_bg_color(cover,lv_color_hex(0x101828),0);
    lv_obj_set_style_bg_opa(cover,LV_OPA_COVER,0);
    lv_obj_clear_flag(cover,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cover,draw,LV_EVENT_DRAW_MAIN,nullptr);
}
void tick(uint32_t now) {
    if (!cover || now-lastFrame<frameMs) return;
    lastFrame=now;
    const auto previous=bounds;
    pose((now-started)%period);
    lv_obj_invalidate_area(cover,&previous);
    lv_obj_invalidate_area(cover,&bounds);
}
void dismiss() {
    if (cover) lv_obj_del(cover);
    cover=nullptr;
}
}
