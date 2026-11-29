#pragma once

namespace dial {
constexpr int center=180;
constexpr int rimInner=132, rimOuter=180, labelRadius=158;
constexpr int returnRadius=136,returnHalfWidth=22,returnAngle=23;
// Rounded end caps at +/-23 degrees from six o'clock.
inline bool inReturn(int x,int y) {
    int dx=x-center,dy=y-center;
    int ax=dx<0?-dx:dx;
    if (dy<=0) return false;
    if (ax*125<=dy*53) {
        int r=dx*dx+dy*dy;
        return r>=(returnRadius-returnHalfWidth)*(returnRadius-returnHalfWidth) &&
               r<=(returnRadius+returnHalfWidth)*(returnRadius+returnHalfWidth);
    }
    return (ax-53)*(ax-53)+(dy-125)*(dy-125)<=returnHalfWidth*returnHalfWidth;
}
// Displacements are relative to where the finger landed. Screen y increases downward.
struct Gesture {
    bool tap;
    bool back;
    int pageStep; // Left advances, right returns to the preceding sibling.
    bool returns(int x,int y) const { return back || (tap && inReturn(x,y)); }
};
inline Gesture classifyGesture(int dx,int dy) {
    const int ax=dx<0?-dx:dx, ay=dy<0?-dy:dy;
    if (ax<=18 && ay<=18) return {true,false,0};
    if (ax>=42 && ax>ay) return {false,false,dx<0?1:-1};
    return {false,dy<=-42 && ay>ax,0};
}
enum class Rim { Top, Bottom };

inline bool inRim(int x,int y,Rim edge) {
    int dx=x-center, dy=y-center;
    int toward=edge==Rim::Top?-dy:dy;
    int squared=dx*dx+dy*dy;
    return toward>=0 && dx>=-toward && dx<=toward &&
           squared>=rimInner*rimInner && squared<=rimOuter*rimOuter;
}
inline bool inHub(int x,int y) {
    int dx=x-center, dy=y-center;
    return dx*dx+dy*dy<=116*116;
}
}
