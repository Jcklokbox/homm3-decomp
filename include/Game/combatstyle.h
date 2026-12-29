#ifndef HOMM3_COMBATSTYLE_H
#define HOMM3_COMBATSTYLE_H
#include "fixed_ints.h"
#include <algorithm>

// Native RGB565 palette colors. A single theme is shared by the extended
// battle panel, cards, round dividers, log, health meters and controls.
// Geometry and input remain owned by the native widgets and uilayout.
namespace combatstyle {
constexpr u16 rgb(i32 r,i32 g,i32 b) {
    return static_cast<u16>(((r>>3)<<11)|((g>>2)<<5)|(b>>3));
}
// Queue hover uses the same sprite outline as native selection. Spell-area
// and normal field highlighting retain their original palette priorities.
constexpr u16 queueHoverColor=rgb(32,255,219);
constexpr u16 creatureOutline(bool field,bool selected,bool area,bool queue,u16 none,u16 yellow,u16 nativeHover) {
    if(area) return nativeHover;
    if(selected) return yellow;
    if(queue) return queueHoverColor;
    return field?nativeHover:none;
}
constexpr i32 red(u16 value) { return ((value>>11)&31)*255/31; }
constexpr i32 green(u16 value) { return ((value>>5)&63)*255/63; }
constexpr i32 blue(u16 value) { return (value&31)*255/31; }
constexpr i32 light(u16 value) {
    return (red(value)*54+green(value)*183+blue(value)*19)/256;
}
constexpr u16 shade(u16 value,i32 factor) {
    return rgb(std::clamp(red(value)*factor/256,0,255),
               std::clamp(green(value)*factor/256,0,255),
               std::clamp(blue(value)*factor/256,0,255));
}
struct Theme {
    u16 gold, selected, shadow, outline, neutral, health, depleted;
};
// Native selection palette entry supplies the gold hue. The normal outline
// is subdued relative to current selection; all widgets share this rule.
constexpr Theme fromSelection(u16 nativeGold) {
    return {shade(nativeGold,215),nativeGold,shade(nativeGold,116),0,
            rgb(87,85,82),rgb(14,149,38),rgb(51,25,19)};
}
// Recolor actual leather/sprite pixels into the player palette hue while
// retaining their luminance variation. No procedural noise or flat overlay.
constexpr u16 playerLeather(u16 material,u16 player) {
    const i32 modulation=std::clamp(256+(light(material)-58)*2,167,339);
    return shade(player,modulation);
}
constexpr i32 healthWidth(i32 hp,i32 maxHp,i32 width) {
    if (hp<=0 || maxHp<=0 || width<=0) return 0;
    return static_cast<i32>(std::clamp<i64>((static_cast<i64>(hp)*width+maxHp-1)/maxHp,0,width));
}
}
#endif
