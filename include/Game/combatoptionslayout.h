#ifndef HOMM3_COMBATOPTIONSLAYOUT_H
#define HOMM3_COMBATOPTIONSLAYOUT_H
#include "Game/graphicsoptions.h"

namespace combatoptionslayout {
using graphicsoptions::Rect;
// Keep all original controls and the first 410 native background rows.
// Fit only the unused bottom band to add an options row.
constexpr i32 width = 481;
constexpr i32 originalHeight = 431;
constexpr i32 originalContent = 410;
constexpr i32 extension = 100;
constexpr i32 height = originalHeight + extension;
constexpr i32 x = (800 - width) / 2;
constexpr i32 y = (600 - height) / 2;
constexpr Rect backgroundTop = {0,0,width,originalContent};
constexpr Rect backgroundBottomSource = {0,originalContent,width,originalHeight-originalContent};
constexpr Rect backgroundBottom = {0,originalContent,width,height-originalContent};
constexpr Rect queueCheck = {29,420,32,24};
constexpr Rect queueLabel = {66,420,163,24};
constexpr Rect graphics = {246,419,211,26};
constexpr Rect action(i32 index) { return {75 + 115 * index,452,100,48}; }
constexpr i32 actionCount = 3;
}
#endif
