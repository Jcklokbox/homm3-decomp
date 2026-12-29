// Asset-free regression for the actual graphics-options layout and transient
// keyboard/selection state. Proprietary sprite and font appearance is not
// mocked or claimed verified here.
#include "Game/graphicsoptions.h"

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

void layout()
{
    const Rect modal = {0,0,dialogWidth,dialogHeight};
    static_assert(dialogWidth % 64 == 0 && dialogHeight % 64 == 0,
                  "TDialogBox rounds to 64px; approved dimensions must remain exact");
    static_assert(dialogWidth == 448 && dialogHeight == 256);
    static_assert(contentX == 24 && contentWidth == 400);
    static_assert(title.height==27 && widthHeader.y-title.y-title.height==6,
                  "bigfont gets a 27px title slot and 6px separation");
    static_assert(4*optionWidth+3*optionGap == contentWidth);
    static_assert(mainButton.x == 26 && mainButton.y == 312 &&
                  mainButton.width == 193 && mainButton.height == 21);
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
    check(mainButton.y-(movieHigh.y+movieHigh.height)==4 &&
          musicHeader.y-(mainButton.y+mainButton.height)==6,"approved native spacing");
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

// Exercise the exact production tile planner on arbitrary original pixel
// pattern dimensions. Neighboring control pixels stay sentinel; all source
// and destination bounds are checked, and the texture phase is unchanged.
void skinAndCaption()
{
    const std::array<Rect,7> boxes = {{
        title,widthHeader,filterHeader,mainButton,optionRect(true,0),
        optionRect(true,3),optionRect(false,1)
    }};
    for (const auto box : boxes) {
        for (int pressed : {0,1}) {
            const Rect caption=captionRect(box,pressed!=0);
            check(inside(caption,box),"caption in native button for normal/pressed states");
            check(caption.x>=box.x+1 && caption.y>=box.y+1 &&
                  caption.x+caption.width<=box.x+box.width-1 &&
                  caption.y+caption.height<=box.y+box.height-1,
                  "text box never touches outer frame");
        }
        // Test the inner one-pixel bevel area used by TLeatherButton as
        // well as heading-sized surfaces, with a surrounding framebuffer.
        const Rect inner={box.x+1,box.y+1,box.width-2,box.height-2};
        constexpr int stride=500,height=500;
        for (int tileW : {1,7,31,256}) {
            for (int tileH : {1,13,256}) {
                for (int origin : {-17,0,251}) {
                    std::vector<int> surface(stride*height,-1);
                    const Rect sourceBounds={0,0,tileW,tileH};
                    const bool success=forEachLeatherTile(inner,origin,origin+3,tileW,tileH,
                        [&](Rect src,Rect dst) {
                            check(inside(src,sourceBounds),"leather tile source bounds");
                            check(inside(dst,inner),"leather tile destination bounds");
                            check(src.width==dst.width && src.height==dst.height,
                                  "leather texture is never stretched");
                            for (int y=0;y<src.height;++y)
                                for (int x=0;x<src.width;++x) {
                                    int& pixel=surface[(dst.y+y)*stride+dst.x+x];
                                    check(pixel==-1,"no duplicate destination drawing");
                                    pixel=(src.y+y)*tileW+src.x+x;
                                }
                        });
                    check(success,"valid tile dimensions");
                    auto wrap=[](int v,int period) {return (v%period+period)%period;};
                    for (int y=0;y<height;++y)
                        for (int x=0;x<stride;++x) {
                            const int expected=inner.contains(x,y)
                                ?wrap(origin+3+y-inner.y,tileH)*tileW+
                                 wrap(origin+x-inner.x,tileW):-1;
                            check(surface[y*stride+x]==expected,"skin phase, full coverage and outer guards");
                        }
                }
            }
        }
    }
    bool called=false;
    check(!forEachLeatherTile(mainButton,0,0,0,256,
        [&](Rect,Rect) {called=true;}) && !called,"invalid texture does not draw");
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
    constexpr int usable=optionWidth-2*captionInset;
    static_assert(usable==87);
    for (const auto& label : labels) {
        check(!label.empty() && label.find('\n')==std::string::npos,"single-line fallback label");
        check(static_cast<int>(label.size())*8 <= usable,"labels fit synthetic 8px/character budget");
        std::printf("label %-10s: %dpx budget, %.2fpx/glyph mean; retail font unmeasured\n",
            label.c_str(),usable,static_cast<double>(usable)/label.size());
    }
    const std::string main=english("graphics.menu_button");
    constexpr int mainBudget=mainButton.width-2*captionInset;
    check(!main.empty() && static_cast<int>(main.size())*8<=mainBudget,
          "main caption fits synthetic 8px/character budget");
    std::printf("main caption %s: %dpx budget, %.2fpx/glyph mean; retail font unmeasured\n",
        main.c_str(),mainBudget,static_cast<double>(mainBudget)/main.size());
}

} // namespace

int main()
{
    layout();
    skinAndCaption();
    selection();
    textBudget();
    std::puts("Graphics options layout/state passed");
}
