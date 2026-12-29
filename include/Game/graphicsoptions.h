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
constexpr i32 optionCount = 4;
constexpr i32 firstWidth = 1010;
constexpr i32 firstFilter = 1000;
constexpr i32 widthChoices[optionCount] = {0,800,960,1060};
constexpr bool shouldCommitWidth(bool accepted, i32 before, i32 selected)
{
    return accepted && before != selected;
}
constexpr Rect mainButton = {26,310,193,25};
constexpr Rect title = {24,17,400,27};
// Source rectangles of the stock beveled bands in the native SysOpBck.pcx.
constexpr Rect titleCrop = {25,17,434,30};
constexpr Rect sectionCrop = {25,54,195,22};
constexpr Rect widthHeader = {24,48,400,24};
constexpr Rect widthHint = {24,106,400,16};
constexpr Rect filterHeader = {24,123,400,24};
constexpr Rect filterHint = {24,181,400,16};
constexpr Rect ok = {151,210,64,30};
constexpr Rect cancel = {233,210,64,30};

constexpr Rect optionRect(bool widthRow, i32 index)
{
    return {contentX + (optionWidth + optionGap) * index, widthRow ? 74 : 149,
            optionWidth, 28};
}

constexpr i32 optionId(bool widthRow, i32 index)
{
    return (widthRow ? firstWidth : firstFilter) + index;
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
