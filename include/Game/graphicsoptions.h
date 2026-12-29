#ifndef HOMM3_GRAPHICSOPTIONS_H
#define HOMM3_GRAPHICSOPTIONS_H

#include "fixed_ints.h"
#include <algorithm>

namespace graphicsoptions {

// Native game coordinates; the enclosing window adds its position and the
// platform adds physical screen margins. Right/bottom edges are exclusive.
struct Rect {
    i32 x, y, width, height;
    constexpr bool contains(i32 px, i32 py) const
    {
        return px >= x && py >= y && px < x + width && py < y + height;
    }
};

constexpr i32 dialogWidth = 448;
constexpr i32 dialogHeight = 256;
constexpr i32 contentX = 24;
constexpr i32 contentWidth = 400;
constexpr i32 optionWidth = 97;
constexpr i32 optionGap = 4;
constexpr i32 captionInset = 5;
constexpr i32 optionCount = 4;
constexpr i32 firstWidth = 1010;
constexpr i32 firstFilter = 1000;
constexpr i32 widthChoices[optionCount] = {0,800,960,1060};
constexpr bool shouldCommitWidth(bool accepted, i32 before, i32 selected)
{
    return accepted && before != selected;
}
constexpr Rect mainButton = {26,312,193,21};
constexpr Rect title = {24,17,400,27};
constexpr Rect widthHeader = {24,50,400,19};
constexpr Rect widthHint = {24,104,400,16};
constexpr Rect filterHeader = {24,125,400,19};
constexpr Rect filterHint = {24,179,400,16};
constexpr Rect ok = {151,210,64,30};
constexpr Rect cancel = {233,210,64,30};

constexpr Rect optionRect(bool widthRow, i32 index)
{
    return {contentX + (optionWidth + optionGap) * index, widthRow ? 72 : 147,
            optionWidth, 28};
}

constexpr i32 optionId(bool widthRow, i32 index)
{
    return (widthRow ? firstWidth : firstFilter) + index;
}

// Text and frame drawing share the actual button rectangle. Pressed labels
// shift by one pixel inside the bevel, without extending beyond the hitbox.
constexpr Rect captionRect(Rect button, bool pressed)
{
    return {button.x + captionInset + (pressed ? 1 : 0),
            button.y + 2 + (pressed ? 1 : 0),
            button.width - 2 * captionInset, button.height - 4};
}

// Tile the game's leather texture without stretching it or touching pixels
// outside the destination. The callback gets a clipped native source rect
// and its corresponding destination. Invalid texture size leaves the
// caller free to fill a plain fallback color.
template<class DrawTile>
bool forEachLeatherTile(Rect dst, i32 sx, i32 sy, i32 tileW, i32 tileH,
                        DrawTile drawTile)
{
    if (tileW <= 0 || tileH <= 0 || dst.width <= 0 || dst.height <= 0)
        return false;
    auto wrap = [](i32 value, i32 period) {
        const i32 rest = value % period;
        return rest < 0 ? rest + period : rest;
    };
    for (i32 row = 0; row < dst.height;) {
        const i32 fromY = wrap(sy + row, tileH);
        const i32 rows = std::min(dst.height - row, tileH - fromY);
        for (i32 column = 0; column < dst.width;) {
            const i32 fromX = wrap(sx + column, tileW);
            const i32 columns = std::min(dst.width - column, tileW - fromX);
            drawTile(Rect{fromX,fromY,columns,rows},
                     Rect{dst.x+column,dst.y+row,columns,rows});
            column += columns;
        }
        row += rows;
    }
    return true;
}

// Keyboard focus is independent from the staged selected value. The caller
// only activates a filter after its preview succeeds. Ok/Cancel belongs to
// the modal/platform transaction, not to this transient state.
struct Selection {
    i32 widthIndex = 0;
    i32 filterIndex = 0;
    bool focusWidth = true;
    i32 focusIndex = 0;

    bool activate(bool widthRow, i32 index)
    {
        if (index < 0 || index >= optionCount)
            return false;
        (widthRow ? widthIndex : filterIndex) = index;
        focusWidth = widthRow;
        focusIndex = index;
        return true;
    }

    void moveFocus(i32 dx, i32 dy, bool widthsEnabled)
    {
        if (!widthsEnabled)
            focusWidth = false;
        else if (dy)
            focusWidth = dy < 0;
        focusIndex = std::clamp(focusIndex + dx, 0, optionCount - 1);
    }

    constexpr bool selected(bool widthRow, i32 index) const
    {
        return index == (widthRow ? widthIndex : filterIndex);
    }
    constexpr bool focused(bool widthRow, i32 index) const
    {
        return widthRow == focusWidth && index == focusIndex;
    }
};

} // namespace graphicsoptions
#endif
