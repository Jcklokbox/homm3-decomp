// Asset-free regression for the actual graphics-options layout and transient
// keyboard/selection state. Proprietary sprite and font appearance is not
// mocked or claimed verified here.
#include "Game/graphicsoptions.h"
#include "Game/combatoptionslayout.h"
#include "Game/nativeskin.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <string>
#include <vector>

using namespace graphicsoptions;

namespace {

void check(bool yes, const char* what)
{
    if (!yes) {
        std::fprintf(stderr, "graphics options: %s\n", what);
        std::exit(1);
    }
}

constexpr bool overlap(Rect a, Rect b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width
        && a.y < b.y + b.height && b.y < a.y + a.height;
}

constexpr bool inside(Rect a, Rect b)
{
    return a.width > 0 && a.height > 0 && a.x >= b.x && a.y >= b.y
        && a.x + a.width <= b.x + b.width && a.y + a.height <= b.y + b.height;
}

constexpr Rect shift(Rect r, int x, int y)
{
    return {r.x+x,r.y+y,r.width,r.height};
}

void combatLayout()
{
    namespace c = combatoptionslayout;
    const Rect modal{0,0,c::width,c::height};
    const Rect nativeInterior{20,16,c::sourceWidth-40,410-16};
    static_assert(c::width==512 && c::height==512 && c::width%256==0 && c::height%256==0,
                  "native 256px tiles and 64px edge frames fit without rounding");
    static_assert(c::frameFirstId>=2000,"native shell ID range cannot collide with combat controls");
    check(c::sourceWidth==481 && c::sourceHeight==431,"stock combat options source dimensions");
    for (size_t i=0;i<std::size(c::panels);++i) {
        const auto& p=c::panels[i];
        check(inside(p.source,nativeInterior) && inside(p.target,modal),
              "native panel copies only leather interior, never the red original outer/footer border");
        check(p.source.height==p.target.height && p.edgeX>=0 && p.source.width<=p.target.width,
              "inset components retain height and use only horizontal native tiling");
        for(size_t j=i+1;j<std::size(c::panels);++j)
            check(!overlap(p.target,c::panels[j].target),"native inset backgrounds do not overlap each other");
    }
    std::vector<Rect> controls{c::title,c::autoHeader,c::creatureHeader,c::animationHeading,
        c::musicHeading,c::effectsHeading,c::graphics,c::reset};
    for(int i=0;i<5;++i) {
        controls.push_back(c::leftCheck(i));controls.push_back(c::leftLabel(i));
        controls.push_back(c::autoCheck(i));controls.push_back(c::autoLabel(i));
    }
    for(int i=0;i<2;++i) { controls.push_back(c::infoCheck(i));controls.push_back(c::infoLabel(i)); }
    for(int i=0;i<3;++i) {
        const Rect r=c::animationSpeed(i); controls.push_back(r);
        check(inside(r,c::animationPanel.target),"every original 3 speed selector inside own native panel");
    }
    for(bool music:{false,true}) for(int i=0;i<10;++i) {
        const Rect r=c::volume(music,i); controls.push_back(r);
        check(inside(r,music?c::musicPanel.target:c::effectsPanel.target),"all 10 slider steps inside matching native panel");
        check(r.contains(r.x,r.y) && r.contains(r.x+r.width-1,r.y+r.height-1) &&
              !r.contains(r.x+r.width,r.y) && !r.contains(r.x,r.y+r.height),"native slider exact half-open hitboxes");
    }
    for(int i=0;i<c::actionCount;++i) controls.push_back(c::action(i));
    check(c::actionCount==4,"Load Restart Main Menu and Return to Game share one aligned native row");
    check(c::queueCheck.y==c::leftCheck(3).y && c::leftCheck(4).y>c::queueCheck.y,
          "Queue fourth, original spell-book animation retained fifth");
    for (size_t i=0;i<controls.size();++i) {
        check(inside(controls[i],modal),"all native combat options controls inside 512 dialog");
        for(size_t j=i+1;j<controls.size();++j)
            check(!overlap(controls[i],controls[j]),"all interactive controls and text rectangles nonoverlapping");
    }
    std::array<Rect,5> actionBounds{c::reset,c::action(0),c::action(1),c::action(2),c::action(3)};
    for(size_t i=0;i<actionBounds.size();++i) {
        const auto slot=actionBounds[i], envelope=c::actionEnvelope(slot);
        check(inside(envelope,modal),"localized sprite envelope inside native dialog");
        for (int w:{94,100,103,106}) for (int h:{43,48,51,54}) {
            check(c::fitsSprite(envelope,w,h) && inside(c::centeredSprite(slot,w,h),envelope),
                  "localized native sprite variation stays inside fixed safe action envelope");
        }
        check(!c::fitsSprite(envelope,107,48) && !c::fitsSprite(envelope,100,55),
              "oversize translated art must take safe fallback rather than spill into adjacent controls");
        for(size_t j=i+1;j<actionBounds.size();++j)
            check(!overlap(envelope,c::actionEnvelope(actionBounds[j])),"localized action envelopes never collide");
        for (const Rect other:controls) {
            if (other.x==slot.x && other.y==slot.y && other.width==slot.width && other.height==slot.height) continue;
            check(!overlap(envelope,other),"localized action envelope clear of every other control");
        }
    }
    // Footer is bottom-anchored, never a literal y coordinate. Its native
    // row is reusable without moving the individual buttons.
    check(c::action(0).x==39 && c::action(0).y==441 && c::reset.x==372 && c::reset.y==384,
          "V13 approved footer coordinates preserved");
    for (auto frame:{Rect{0,0,512,512},Rect{31,47,576,640}}) {
        const auto footer=c::footer(frame);
        const auto content=uilayout::inset(frame,c::frameContentInsets);
        for(int i=0;i<c::actionCount;++i) {
            const auto r=footer.actions[i];
            check(inside(r,content) && r.width==100 && r.height==48 &&
                  content.y+content.height==r.y+r.height,"native button and footer bottom inset retained");
            if(i) check(r.x-footer.actions[i-1].x-footer.actions[i-1].width==11,"same consistent gap in another frame");
        }
        check(footer.reset.x==footer.actions[3].x && footer.reset.y+footer.reset.height+9==footer.actions[3].y,
              "reset anchored above rightmost action");
    }
    for(int canvas:{800,960,1060}) for(int height:{600,641}) {
        const int margin=(canvas-800)/2;
        const Rect physical{c::x+margin,c::y,c::width,c::height};
        check(inside(physical,{0,0,canvas,height}),"native options fits both canvas heights and all widths");
        check(physical.x*2+c::width==canvas,"options keeps physical horizontal center");
        for(const Rect r:controls)
            check(inside(shift(r,physical.x,physical.y),{0,0,canvas,height}),"every physical hitbox remains in canvas");
    }
}
void layout()
{
    const Rect modal = {0,0,dialogWidth,dialogHeight};
    static_assert(dialogWidth % 64 == 0 && dialogHeight % 64 == 0,
                  "TDialogBox rounds to 64px; approved dimensions must remain exact");
    static_assert(dialogWidth == 448 && dialogHeight == 256);
    static_assert(contentX == 24 && contentWidth == 400);
    static_assert(titleCrop.x==25 && titleCrop.y==17 && titleCrop.width==434 && titleCrop.height==30);
    static_assert(sectionCrop.x==25 && sectionCrop.y==54 && sectionCrop.width==195 && sectionCrop.height==22);
    static_assert(title.height==27 && widthHeader.y-title.y-title.height==4,
                  "bigfont gets a 27px title slot and 4px separation");
    static_assert(widthHeader.height>=24 && filterHeader.height>=24,
                  "section headings must accommodate a 21–24px medium font");
    static_assert(widthHeader.y==48 && filterHeader.y==123 &&
                  widthHint.y==106 && filterHint.y==181);
    static_assert(optionRect(true,0).y==74 && optionRect(false,0).y==149);
    static_assert(4*optionWidth+3*optionGap == contentWidth);
    static_assert(mainButton.x == 26 && mainButton.y == 310 &&
                  mainButton.width == 193 && mainButton.height == 25);
    const std::array<Rect,15> controls = {{
        title,widthHeader,optionRect(true,0),optionRect(true,1),
        optionRect(true,2),optionRect(true,3),widthHint,filterHeader,
        optionRect(false,0),optionRect(false,1),optionRect(false,2),optionRect(false,3),
        filterHint,ok,cancel
    }};
    for (size_t i = 0; i < controls.size(); ++i) {
        check(inside(controls[i],modal),"each rectangle is inside modal");
        for (size_t j = i+1; j < controls.size(); ++j)
            check(!overlap(controls[i],controls[j]),"modal controls do not overlap");
    }
    for (const bool row : {true,false}) {
        const Rect first = optionRect(row,0), last = optionRect(row,3);
        check(first.x == contentX && last.x+last.width == contentX+contentWidth,
              "four options fill exact inner width");
        for (int i=0;i<optionCount;++i) {
            const Rect r = optionRect(row,i);
            check(r.width == optionWidth && r.height == 28,"equal choice rectangles");
            check(r.contains(r.x,r.y) && r.contains(r.x+r.width-1,r.y+r.height-1),
                  "inclusive near/far interior pixels");
            check(!r.contains(r.x-1,r.y) && !r.contains(r.x+r.width,r.y) &&
                  !r.contains(r.x,r.y-1) && !r.contains(r.x,r.y+r.height),
                  "exclusive edges match stock mouse hitbox");
            if (i>0) {
                const Rect previous=optionRect(row,i-1);
                check(r.x-previous.x-previous.width == optionGap,"equal choice gaps");
                for (int x=previous.x+previous.width;x<r.x;++x)
                    check(!previous.contains(x,r.y+10) && !r.contains(x,r.y+10),
                          "gap cannot select either option");
            }
            for (const bool otherRow : {true,false})
                for (int j=0;j<optionCount;++j)
                    if (row != otherRow || i != j)
                        check(optionId(row,i) != optionId(otherRow,j),"widget IDs distinct");
        }
    }
    // Main dialog position is native system options x159,y56,481×487.
    const Rect system = {0,0,481,487};
    const Rect movieHigh={28,276,94,32}, movieLow={124,276,94,32},
               musicHeader={26,339,193,20}, lowerLanguage={301,245,108,16};
    check(inside(mainButton,system),"main Graphics button inside system options");
    check(!overlap(mainButton,movieHigh) && !overlap(mainButton,movieLow)
          && !overlap(mainButton,musicHeader) && !overlap(mainButton,lowerLanguage),
          "main Graphics button lies in the Movie/Music gap, not another hitbox");
    check(mainButton.y-(movieHigh.y+movieHigh.height)==2 &&
          musicHeader.y-(mainButton.y+mainButton.height)==4,"approved native spacing");
    // Physical wide display positions add the canvas margin; native widget
    // hitboxes remain unchanged in the logical 800×600 game coordinates.
    for (int canvas : {800,960,1060}) {
        const int margin=(canvas-800)/2;
        const int x=(800-dialogWidth)/2+margin, y=(600-dialogHeight)/2;
        const Rect screen={0,0,canvas,600};
        check(inside({x,y,dialogWidth,dialogHeight},screen),"centered modal fits each canvas");
        check(x*2+dialogWidth==canvas && y*2+dialogHeight==600,
              "all widths center modal independently");
        check(inside(shift(mainButton,159+margin,56),screen),"main Graphics control on each canvas");
        for (const auto r : controls) {
            const Rect physical=shift(r,x,y);
            check(inside(physical,screen),"all modal hitboxes fit each canvas");
            check(physical.contains(x+r.x,y+r.y),"physical hitbox origin");
        }
    }
}

// Exercise the actual native nine-slice planner against an independent
// source-coordinate oracle. Unique source coordinates act as synthetic
// colors; no interpolated color may be invented nor any guard overwritten.
constexpr nativeskin::Rect native(Rect r) { return {r.x,r.y,r.width,r.height}; }
constexpr Rect geom(nativeskin::Rect r) { return {r.x,r.y,r.width,r.height}; }

int expectedAxis(int pixel, int sourceSize, int destinationSize, int edge)
{
    edge=std::min(edge,(sourceSize-1)/2);
    const int left=std::min(edge,(destinationSize+1)/2);
    const int right=std::min(edge,destinationSize-left);
    if (pixel<left) return pixel;
    if (pixel>=destinationSize-right) return sourceSize-destinationSize+pixel;
    return edge+(pixel-left)%(sourceSize-2*edge);
}

void skinAndCaption()
{
    constexpr std::array<nativeskin::Rect,6> sources = {{
        {0,0,108,16}, native(titleCrop), native(sectionCrop),
        {7,3,431,27}, {0,0,1,1}, {9,5,2,4}
    }};
    const std::array<Rect,9> destinations = {{
        title,widthHeader,filterHeader,mainButton,optionRect(true,0),
        optionRect(true,3),optionRect(false,1),{11,13,1,1},{11,13,2,3}
    }};
    constexpr int stride=500,height=500;
    for (const auto src:sources) {
        for (const auto box:destinations) {
            for (int edge:{0,2,5,50}) {
                std::vector<int> surface(stride*height,-1);
                int operations=0;
                const auto dst=native(box);
                const bool success=nativeskin::forEachSlice(src,dst,edge,edge,
                    [&](nativeskin::Rect source,nativeskin::Rect target) {
                        ++operations;
                        check(inside(geom(source),geom(src)),"native slice source bounds");
                        check(inside(geom(target),box),"native slice destination bounds");
                        check(source.width==target.width && source.height==target.height,
                              "native pixels are never stretched");
                        for (int y=0;y<source.height;++y)
                            for (int x=0;x<source.width;++x) {
                                int& pixel=surface[(target.y+y)*stride+target.x+x];
                                check(pixel==-1,"no duplicate destination pixel");
                                pixel=(source.y+y)*stride+source.x+x;
                            }
                    });
                check(success && operations>0,"valid slice plan");
                for (int y=0;y<height;++y)
                    for (int x=0;x<stride;++x) {
                        int expected=-1;
                        if (box.contains(x,y)) {
                            const int sx=expectedAxis(x-box.x,src.width,box.width,edge);
                            const int sy=expectedAxis(y-box.y,src.height,box.height,edge);
                            expected=(src.y+sy)*stride+src.x+sx;
                        }
                        check(surface[y*stride+x]==expected,"native border/center phase and outer guards");
                    }
            }
        }
        // At identical sizes there must be precisely one original draw,
        // regardless of arbitrary edge parameters.
        int calls=0;
        check(nativeskin::forEachSlice(src,{1,2,src.width,src.height},5,4,
            [&](nativeskin::Rect a,nativeskin::Rect b){
                ++calls;
                check(a.x==src.x && a.y==src.y && a.width==src.width &&
                      a.height==src.height && b.x==1 && b.y==2 &&
                      b.width==src.width && b.height==src.height,"identical-size native copy");
            }) && calls==1,"exact native sprite is one operation");
    }
    bool called=false;
    const auto draw=[&](nativeskin::Rect,nativeskin::Rect){called=true;};
    check(!nativeskin::forEachSlice({-1,0,5,5},{0,0,5,5},2,2,draw) &&
          !nativeskin::forEachSlice({0,0,0,5},{0,0,5,5},2,2,draw) &&
          !nativeskin::forEachSlice({0,0,5,5},{0,0,5,5},-1,2,draw) &&
          !nativeskin::forEachSlice({2147483647,0,1,5},{0,0,5,5},2,2,draw) &&
          !called,"invalid native dimensions fail before drawing");

    for (const auto box:{mainButton,optionRect(true,0),optionRect(false,3)}) {
        for (bool pressed:{false,true}) {
            const auto caption=nativeskin::captionRect(native(box),pressed,5,2);
            check(inside(geom(caption),box),"normal/pressed caption lies inside hitbox");
            check(caption.x>=box.x+1 && caption.y>=box.y+1 &&
                  caption.x+caption.width<=box.x+box.width-1 &&
                  caption.y+caption.height<=box.y+box.height-1,
                  "caption never touches outer bevel");
            check(nativeskin::fitsCaption(caption.width,caption.height,caption),
                  "font exact width/height fits");
            check(!nativeskin::fitsCaption(caption.width+1,caption.height,caption) &&
                  !nativeskin::fitsCaption(caption.width,caption.height+1,caption),
                  "oversized measured font triggers fallback");
        }
    }
    // Stock two-frame asset has no disabled or highlighted frames.
    // Fit must fall safely back to normal, never invent a sprite index.
    check(nativeskin::frameOrDefault(1,0,2)==1 &&
          nativeskin::frameOrDefault(3,0,2)==0 &&
          nativeskin::frameOrDefault(2,1,2)==1 &&
          nativeskin::frameOrDefault(-1,1,2)==1 &&
          nativeskin::frameOrDefault(5,5,2)==0 &&
          nativeskin::frameOrDefault(0,0,0)==-1,
          "native frame selection and missing-frame fallback");
}

void selection()
{
    Selection state;
    state.widthIndex=2;
    state.filterIndex=1;
    state.focusWidth=true;
    state.focusIndex=2;
    check(state.selected(true,2) && state.selected(false,1),"loaded selected settings");
    state.moveFocus(-1,0,true);
    check(state.focused(true,1) && state.selected(true,2),"left only moves focus");
    state.moveFocus(0,1,true);
    check(state.focused(false,1) && state.selected(false,1),"down keeps column");
    state.moveFocus(1,0,true);
    check(state.focused(false,2) && state.selected(false,1),"right doesn't preview automatically");
    check(state.activate(state.focusWidth,state.focusIndex),"Space/click activates focused choice");
    check(state.selected(false,2) && state.selected(true,2),"filter changes one selection");
    state.moveFocus(100,0,true);
    check(state.focused(false,3),"focus clamps right edge");
    state.moveFocus(-100,0,true);
    check(state.focused(false,0),"focus clamps left edge");
    state.moveFocus(0,-1,true);
    check(state.focused(true,0),"up selects width row focus");
    check(state.activate(true,0),"valid width staged");
    check(state.selected(true,0) && state.selected(false,2),"width staging independent from filter");
    check(!state.activate(true,-1) && !state.activate(false,4),"invalid option ignored");
    check(state.selected(true,0) && state.selected(false,2),"invalid input preserves settings");
    state.moveFocus(0,-1,false);
    check(state.focused(false,0),"no keyboard focus on unavailable width row");
    // Choosing a different source resolution is local until the outer modal
    // explicitly accepts; Cancel, Escape and network timeout are false.
    for (const int original : widthChoices) {
        for (const int staged : widthChoices) {
            check(!shouldCommitWidth(false,original,staged),"cancel never schedules deferred width");
            check(shouldCommitWidth(true,original,staged)==(original!=staged),
                  "accept schedules only a changed width");
        }
    }
    static_assert(widthChoices[0]==0 && widthChoices[1]==800 &&
                  widthChoices[2]==960 && widthChoices[3]==1060);
    for (int row=0;row<2;++row) {
        int selectedCount=0;
        for (int i=0;i<optionCount;++i)
            selectedCount += state.selected(row==0,i) ? 1 : 0;
        check(selectedCount==1,"each row has exactly one selected option");
    }
}

// Read the actual built-in catalog (the engine falls back here if a
// language pack lacks a translation), not a duplicate of option labels.
struct CatalogEntry { std::string_view code; const char* text; };
constexpr CatalogEntry catalog[] = {
#define HOMM3_MESSAGE(code,text) {code,text},
#include "../../locales/messages.def"
#undef HOMM3_MESSAGE
};
const char* english(std::string_view code)
{
    for (const auto& item : catalog)
        if (item.code == code)
            return item.text;
    check(false,"missing English fallback message");
    return "";
}

// These are honest design budgets, NOT measured retail .fnt glyph advances.
// Actual fonts are game assets. The production button uses a 5px horizontal inset each side,
// leaving 87px, or 9.67px mean advance for Pixel Art.
void textBudget()
{
    std::array<std::string,8> labels = {
        english("graphics.width.auto"),"","","",
        english("graphics.filter.fsr"),english("graphics.filter.pixel_art"),
        english("graphics.filter.linear"),english("graphics.filter.nearest")
    };
    const char* dimensions=english("graphics.width.dimensions");
    // The built-in English format is a two-integer (width,height) conversion.
    check(std::string_view(dimensions)=="%dx%d","expected English dimensions format");
    for (int i=0;i<3;++i) {
        char text[40];
        std::snprintf(text,sizeof(text),dimensions,widthChoices[i+1],600);
        labels[i+1]=text;
    }
    constexpr int usable=nativeskin::captionRect(native(optionRect(true,0)),false).width;
    static_assert(usable==87);
    for (const auto& label : labels) {
        check(!label.empty() && label.find('\n')==std::string::npos,"single-line fallback label");
        check(static_cast<int>(label.size())*8 <= usable,"labels fit synthetic 8px/character budget");
        std::printf("label %-10s: %dpx budget, %.2fpx/glyph mean; retail font unmeasured\n",
            label.c_str(),usable,static_cast<double>(usable)/label.size());
    }
    const std::string main=english("graphics.menu_button");
    constexpr int mainBudget=nativeskin::captionRect(native(mainButton),false,5,2).width;
    check(!main.empty() && static_cast<int>(main.size())*8<=mainBudget,
          "main caption fits synthetic 8px/character budget");
    std::printf("main caption %s: %dpx budget, %.2fpx/glyph mean; retail font unmeasured\n",
        main.c_str(),mainBudget,static_cast<double>(mainBudget)/main.size());
}

} // namespace

int main()
{
    layout();
    combatLayout();
    skinAndCaption();
    selection();
    textBudget();
    std::puts("Graphics options layout/state passed");
}
