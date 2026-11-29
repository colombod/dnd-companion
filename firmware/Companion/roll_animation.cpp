#include "roll_animation.h"
#include "dice_gestures.h"
#include "pool_layout.h"
#include <Arduino.h>
#include <lvgl.h>

namespace rollanim {
namespace {
play::SpinMotion motion;
lv_obj_t *rollingDie=nullptr;
const uint8_t spinPixels[][5472]={
#include "spin_frames.inc"
};
constexpr int spinFrames=sizeof(spinPixels)/sizeof(spinPixels[0]);
lv_img_dsc_t spinSprites[spinFrames]{};
constexpr int poolSide=64, poolFrames=16;
const uint8_t poolPixels[7][poolFrames][64+poolSide*poolSide/2]={
#include "pool_frames.inc"
};
lv_img_dsc_t poolSprites[7][poolFrames]{};
struct PoolDie {lv_obj_t *image; uint8_t type;};
PoolDie visible[PoolLayout::capacity]{};
int visibleCount=0, lastPoolFrame=-1;
constexpr int largeSide=poolSide*2;
uint8_t *largePixels=nullptr;
lv_img_dsc_t largeSprite{};
bool showLarge=false;
const lv_img_dsc_t *poolFrame(int type,int frame){
    auto &sprite=poolSprites[type][frame];
    if(!sprite.data){
        sprite.header.cf=LV_IMG_CF_INDEXED_4BIT;sprite.header.w=sprite.header.h=poolSide;
        sprite.data=poolPixels[type][frame];sprite.data_size=sizeof(poolPixels[type][frame]);
    }
    return &sprite;
}
// A single die fills the center. Double its packed pixels into one reusable PSRAM buffer.
const lv_img_dsc_t *largeFrame(int type,int frame){
    const uint8_t *src=poolPixels[type][frame];
    lv_img_cache_invalidate_src(&largeSprite);
    memcpy(largePixels,src,64);
    const uint8_t *pixels=src+64;
    uint8_t *dest=largePixels+64;
    for(int y=0;y<poolSide;++y){
        for(int x=0;x<poolSide/2;++x){
            const uint8_t pair=*pixels++;
            dest[2*x]=(pair>>4)*17;
            dest[2*x+1]=(pair&15)*17;
        }
        memcpy(dest+poolSide,dest,poolSide);
        dest+=2*poolSide;
    }
    largeSprite.header.cf=LV_IMG_CF_INDEXED_4BIT;largeSprite.header.w=largeSprite.header.h=largeSide;
    largeSprite.data_size=64+largeSide*largeSide/2;largeSprite.data=largePixels;
    return &largeSprite;
}
void drawPool(const uint8_t *pool){
    const PoolLayout layout(pool);
    visibleCount=layout.count;
    if(layout.count==1 && !largePixels)largePixels=static_cast<uint8_t *>(ps_malloc(64+largeSide*largeSide/2));
    showLarge=layout.count==1 && largePixels;
    const int extent=showLarge?largeSide:poolSide;
    for(int i=0;i<layout.count;++i){
        const auto &tile=layout.tiles[i];
        auto *image=lv_img_create(lv_scr_act());
        lv_obj_set_pos(image,tile.x-extent/2,tile.y-extent/2);
        visible[i]={image,tile.type};
        if(tile.quantity>1){
            auto *badge=lv_label_create(lv_scr_act());
            lv_label_set_text_fmt(badge,"x%u",unsigned(tile.quantity));
            lv_obj_set_style_text_font(badge,&lv_font_montserrat_14,0);
            lv_obj_set_style_text_color(badge,lv_color_hex(0xf4d49a),0);
            lv_obj_set_style_bg_color(badge,lv_color_hex(0x17232d),0);
            lv_obj_set_style_bg_opa(badge,LV_OPA_COVER,0);
            lv_obj_set_style_pad_hor(badge,3,0);lv_obj_set_style_radius(badge,5,0);
            lv_obj_align(badge,LV_ALIGN_TOP_MID,tile.x-180,tile.y+extent/2-15);
        }
    }
}
uint32_t frameAt=0;
int spinAngle=0;
void animateSpin(uint32_t now){
    if((!rollingDie && !visibleCount) || now-frameAt<36)return;
    unsigned elapsed=now-motion.start;
    int remaining=std::max(0,100-int(elapsed*100/motion.duration()));
    auto dt=std::min(uint32_t(75),now-frameAt);
    frameAt=now;
    int rate=220+(370+190*motion.strength)*remaining/100;
    spinAngle=(spinAngle+motion.direction*int(dt)*rate/1000+360)%360;
    if(visibleCount){
        const int base=spinAngle*poolFrames/360;
        if(base==lastPoolFrame)return;
        lastPoolFrame=base;
        for(int j=0;j<visibleCount;++j){
            auto &die=visible[j];
            const int frame=(base+5*j)%poolFrames;
            lv_img_set_src(die.image,showLarge?largeFrame(die.type,frame):poolFrame(die.type,frame));
        }
        return;
    }
    auto i=spinAngle*spinFrames/360;
    auto &sprite=spinSprites[i];
    if(!sprite.data){
        sprite.header.cf=LV_IMG_CF_INDEXED_4BIT;sprite.header.w=sprite.header.h=104;
        sprite.data=spinPixels[i];sprite.data_size=sizeof(spinPixels[i]);
    }
    lv_img_set_src(rollingDie,&sprite);
}
}
void begin(int steps,uint32_t now){motion.begin(steps,now);spinAngle=270;rollingDie=nullptr;visibleCount=0;}
void sample(int steps,uint32_t now){motion.sample(steps,now);}
void draw(const uint8_t *pool){
    visibleCount=0;lastPoolFrame=-1;rollingDie=nullptr;
    if(pool)drawPool(pool);
    else {rollingDie=lv_img_create(lv_scr_act());lv_obj_set_pos(rollingDie,128,120);}
    frameAt=millis()-36;animateSpin(millis());
}
bool finished(uint32_t now){
    if(now-motion.start>=motion.duration())return true;
    animateSpin(now);return false;
}
unsigned duration(){return motion.duration();}
int strength(){return motion.strength;}
int direction(){return motion.direction;}
}
