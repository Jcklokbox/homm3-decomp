#ifndef HOMM3_COMBATOPTIONSLAYOUT_H
#define HOMM3_COMBATOPTIONSLAYOUT_H
#include "Game/graphicsoptions.h"

namespace combatoptionslayout {
using graphicsoptions::Rect;

// The original native dialog shell tiles 256-pixel leather backgrounds
// and uses 64-pixel edge/corner sprites. Keep these exact multiples.
constexpr i32 width = 512;
constexpr i32 height = 512;
constexpr i32 x = (800 - width) / 2;
constexpr i32 y = (600 - height) / 2;
constexpr i32 frameFirstId = 2000;

// The original combat options PCX is 481x431. Only its inner inset
// components are copied; the red outer border is never extended.
struct Component { Rect source, target; i32 edgeX = 0; };
constexpr i32 sourceWidth = 481, sourceHeight = 431;
constexpr Component titlePanel{{24,16,436,32},{24,16,464,32},2};
constexpr Component autoPanel{{244,53,215,24},{263,53,221,24},2};
constexpr Component creaturePanel{{244,252,215,24},{263,252,221,24},2};
constexpr Component animationPanel{{24,201,197,59},{26,218,197,59}};
constexpr Component musicPanel{{24,281,197,61},{26,286,197,61}};
constexpr Component effectsPanel{{24,347,197,61},{26,356,197,61}};
constexpr Component panels[] = {titlePanel,autoPanel,creaturePanel,animationPanel,musicPanel,effectsPanel};

constexpr Rect title = {26,19,460,28};
constexpr Rect autoHeader = {267,56,215,20};
constexpr Rect creatureHeader = {267,255,215,20};
constexpr Rect shifted(Rect original, Component component)
{
    return {original.x + component.target.x - component.source.x,
            original.y + component.target.y - component.source.y,
            original.width, original.height};
}
constexpr Rect animationHeading = shifted({26,204,193,20}, animationPanel);
constexpr Rect musicHeading = shifted({26,283,193,20}, musicPanel);
constexpr Rect effectsHeading = shifted({26,349,193,20}, effectsPanel);
constexpr Rect animationSpeed(i32 i) { return shifted({28+64*i,225,62,32},animationPanel); }
constexpr Rect volume(bool music,i32 i)
{
    return shifted({29+19*i,music?303:369,18,36},music?musicPanel:effectsPanel);
}
constexpr Rect leftCheck(i32 i) { return {28,55+32*i,32,24}; }
constexpr Rect leftLabel(i32 i) { return {65,55+32*i,182,24}; }
constexpr Rect autoCheck(i32 i) { return {263,84+30*i,32,24}; }
constexpr Rect autoLabel(i32 i) { return {300,84+30*i,182,24}; }
constexpr Rect infoCheck(i32 i) { return {263,283+30*i,32,24}; }
constexpr Rect infoLabel(i32 i) { return {300,283+30*i,182,24}; }
constexpr Rect queueCheck = leftCheck(3);
constexpr Rect queueLabel = leftLabel(3);
constexpr Rect graphics = {263,351,221,28};
constexpr i32 actionCount = 4;
constexpr uilayout::Insets frameContentInsets{39,16,40,23};
struct Footer {
    std::array<Rect,actionCount> actions;
    Rect reset;
};
constexpr Footer footer(Rect frame) {
    using namespace uilayout;
    constexpr i32 buttonWidth=100,buttonHeight=48, horizontalGap=11,verticalGap=9;
    const auto content=inset(frame,frameContentInsets);
    const auto block=anchor(content,actionCount*buttonWidth+(actionCount-1)*horizontalGap,
                            2*buttonHeight+verticalGap,Align::Center,Align::End);
    const auto rows=arrange(block,Axis::Column,std::array{fixed(buttonHeight),fixed(buttonHeight)},verticalGap);
    return {arrange(rows[1],Axis::Row,
                    std::array{fixed(buttonWidth),fixed(buttonWidth),fixed(buttonWidth),fixed(buttonWidth)},horizontalGap),
            anchor(rows[0],buttonWidth,buttonHeight,Align::End,Align::Start)};
}
constexpr auto defaultFooter=footer({0,0,width,height});
constexpr Rect action(i32 index) { return defaultFooter.actions[index]; }
constexpr Rect reset=defaultFooter.reset;

// Stock translated DEFs retain their native pixels. Allow a few pixels
// of locale-specific difference while keeping all neighboring slots clear.
constexpr Rect actionEnvelope(Rect rect)
{
    return {rect.x-3,rect.y-3,rect.width+6,rect.height+6};
}
constexpr Rect centeredSprite(Rect slot,i32 w,i32 h)
{
    return {slot.x+(slot.width-w)/2,slot.y+(slot.height-h)/2,w,h};
}
constexpr bool fitsSprite(Rect envelope,i32 w,i32 h)
{
    return w>0 && h>0 && w<=envelope.width && h<=envelope.height;
}
}
#endif
