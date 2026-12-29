#include "text.h"
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <type_traits>

#include "combatcontrolsubwindow.h"

#include "border.h"
#include "battlequeue.h"
#include "queuecard.h"
#include "combatstyle.h"
#include "nativecombatframe.h"
#include "Platform/BattleLayer.h"
#include "Game/battlebuttonskin.h"
#include "Game/battlepanelpaint.h"
#include "nativebitmap.h"
#include "language.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "palette.h"
#include "resourcemanager.h"
#include "wingraph.h"
#include "button.h"
#include "cmbtmgr.h"
#include "combatoptionswindow.h"
#include "combatwindow.h"
#include "game.h"
#include "iconwdgt.h"
#include "inputmgr.h"
#include "kb.h"
#include "slider.h"
#include "terrain.h"
#include "textresource.h"
#include "textwdgt.h"
#include "widget.h"
#include "window.h"
#include "winmgr.h"

namespace {

// Adapter for the common battle skin. The stock selection palette entry
// is gold; the older recruit palette entries 31/36 are red, not gold.
combatstyle::Theme combatTheme()
{
    return combatstyle::fromSelection(gGamePalette->Palette[coloredBorderFrame::SELECTION_COLOR]);
}
void battleFrame(Bitmap16Bit* screen,uilayout::Rect box,bool selected=false,i32 depth=1,bool top=true)
{
    combatstyle::drawFrame(screen,box,combatTheme(),selected,depth,top);
}
uilayout::Rect widgetRect(const widget& item)
{
    return {item.parentWindow->x+item.x,item.parentWindow->y+item.y,item.width,item.height};
}

// Original buttons render their complete native normal/pressed/disabled
// frame. Do not paint a flat gold outline over the native bevel.
class TCombatSkinLog : public bitmapBackedTextWidget {
public:
    using bitmapBackedTextWidget::bitmapBackedTextWidget;
    void Draw() const override {
        if (!(status&WIDGET_DRAWN)) return;
        bitmapBackedTextWidget::Draw();
        auto& layer=battlelayer::panel();
        if(layer.active) {
            auto* leather=ResourceManager::GetBitmap816("diboxbck.pcx");
            battlepaint::log(layer,leather,Font,Text.c_str());
            layer.copyTo(gpWindowManager->screenBitmap,layer.geometry.logBox());
            ResourceManager::Dispose(leather);
        } else battleFrame(gpWindowManager->screenBitmap,widgetRect(*this),false,2);
    }
};

// Card body fields use independent arranged boxes from the approved HTML.
// Tint actual leather pixels and keep HP separate from the count and face.
void paintCount(Bitmap16Bit* screen,uilayout::Rect box,uilayout::Rect meter,u16 team,i32 hp,i32 maxHp,bool hd)
{
    for(i32 y=box.y;y<box.y+box.height;++y)
        for(i32 x=box.x;x<box.x+box.width;++x) {
            u16* pixel=screen->GetMap(x,y);
            *pixel=combatstyle::playerLeather(*pixel,team);
        }
    const auto theme=combatTheme();
    const auto inside=uilayout::inset(meter,{1,1,1,1});
    screen->FillRect(inside.x,inside.y,inside.width,inside.height,theme.depleted);
    const auto filled=combatstyle::healthWidth(hp,maxHp,inside.width);
    if (filled) {
        screen->FillRect(inside.x,inside.y,filled,inside.height,theme.health);
        if (inside.height>1)
            screen->FillRect(inside.x,inside.y+inside.height-1,filled,1,
                             combatstyle::shade(theme.health,210));
    }
    if (hd) return; // the layer owns the meter edges
    battleFrame(screen,meter);
    // A darker upper edge and bright gold bottom are the measured reference
    // meter bevel. Do not borrow the screenshot pixels.
    if (meter.width>2)
        screen->FillRect(meter.x+1,meter.y,meter.width-2,1,combatstyle::shade(theme.health,176));
}

// A neutral leather background only; all chrome belongs to individual
// groups. The original battlefield perimeter is not painted twice.
class TExtendedCombatBar : public bitmapBorder {
    Bitmap816* leather;
public:
    TExtendedCombatBar(queuecard::Rect r)
        : bitmapBorder(r.x,0,r.width,r.height,TCombatWindow::COMBAT_CONTROL_BACKGROUND_ID,
                       "cbar.pcx",widget::BITMAP_BORDER),
          leather(ResourceManager::GetBitmap816("diboxbck.pcx")) {}
    ~TExtendedCombatBar() override { battlelayer::panel().clear(); ResourceManager::Dispose(leather); }
    void Draw() const override {
        Bitmap16Bit* screen=gpWindowManager->screenBitmap;
        const nativeskin::Rect dst{parentWindow->x+x,parentWindow->y+y,width,height};
        drawFittedNativeBitmap(leather,screen,dst,0,0);
        const auto bar=queuecard::extendedLayout({dst.x,dst.y,dst.width,dst.height});
        const auto empty=bar.unusedControl;
        battlebutton::draw(nullptr,0,leather,screen,empty);
        auto& layer=battlelayer::panel();
        if (dst.y==battlelayer::board && dst.width==screen->CanvasWidth() &&
            dst.height==battlelayer::nativeH+battlelayer::topClear && !std::getenv("HOMM3_NATIVE_BELT")) {
            battlepaint::begin(layer,*screen,leather,{dst.width,dst.x});
            battlepaint::buttonTile(layer,4,nullptr,0,leather);
            layer.copyTo(screen,layer.geometry.gridCell(4));
        } else {
            layer.clear();
            battleFrame(screen,bar.leftGroup,false,2);
            battleFrame(screen,bar.rightGroup,false,2);
        }
    }
};

// Keep real localized sprite dimensions when they fit the native slot.
// Unusually large translated skins are bounded by the existing fitted
// button path; neither the visual nor the hitbox can invade another slot.
void placeNativeControl(button* item,queuecard::Rect r,bool exact)
{
    const auto actual=exact?r:uilayout::anchor(r,item->GetRealWidth(),item->GetRealHeight(),
        uilayout::Align::Center,uilayout::Align::Center);
    item->width=actual.width;
    item->height=actual.height;
    // A DEF button frame contains the raised/shadowed bevel and unique
    // artwork. Scaling the full frame preserves the native press state;
    // nine-slice would duplicate a prefix or crop the icon body.
    item->SetWholeSkin();
    item->x=actual.x;
    item->y=actual.y-COMBAT_AREA_HEIGHT;
}

button* combatButton(queuecard::Rect r,i32 id,const char* def,bool extended,
                     i32 normal=button::eButtonNormal,i32 pressed=button::eButtonSelected,i32 hotkey=0)
{
    auto* item=new button(r.x,r.y-COMBAT_AREA_HEIGHT,r.width,r.height,id,def,normal,pressed,false,hotkey);
    if (extended) placeNativeControl(item,r,id!=TCombatWindow::COMBAT_PLACEMENT_NEXT_ID
        && id!=TCombatWindow::COMBAT_END_PLACEMENT_ID);
    if (extended) {
        const auto bar=queuecard::screenLayout(true);
        const std::array cells{bar.surrender,bar.retreat,bar.options,bar.autoCombat,
                               bar.unusedControl,bar.cast,bar.wait,bar.defend};
        for(int i=0;i<8;++i)
            if (battlelayer::same(r,cells[i])) item->SetBattleCell(i);
    }
    return item;
}

} // namespace

// Rows 0..3 and 6..8 of gCombatWindowHelp serve both control bars.
// The combat log uses rows 4 and 5, and the placement buttons use 9 and 10.
// Two human players disable Auto Combat through the parent window.
type_combat_sub_window::type_combat_sub_window(
    heroWindow* parent, const char* background_sprite_name)
    : TSubWindow(0, COMBAT_AREA_HEIGHT, SCREEN_WIDTH,
                 parent->height - COMBAT_AREA_HEIGHT, parent)
{
    m_rolloverWidget = NULL;
    Widgets.reserve(10);

    const auto bar=queuecard::screenLayout(parent->height>SCREEN_HEIGHT,parent->width,parent->height);
    bitmapBorder* background = bar.extended ? static_cast<bitmapBorder*>(new TExtendedCombatBar(bar.bar))
        : new bitmapBorder(0,0,SCREEN_WIDTH,bar.bar.height,TCombatWindow::COMBAT_CONTROL_BACKGROUND_ID,
                           background_sprite_name,widget::BITMAP_BORDER);
    if (gpCombatManager->iPlayer[gpCombatManager->currControl] >= 0)
        background->SetPlayerPaletteColors(
            gpCombatManager->iPlayer[gpCombatManager->currControl]);
    else
        background->SetPlayerPaletteColors(gpGame->GetLocalPlayerGamePos());
    Widgets.push_back(background);

    button* b = combatButton(bar.surrender,TCombatWindow::COMBAT_SURRENDER_ID,"icm001.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_SURRENDER].Rollover,
        gCombatWindowHelp[COMBAT_HELP_SURRENDER].RightClick, true);
    b->set_hotkey(KEYCODE_S);
    Widgets.push_back(b);

    b = combatButton(bar.retreat,TCombatWindow::COMBAT_RETREAT_ID,"icm002.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_RETREAT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_RETREAT].RightClick, true);
    b->set_hotkey(KEYCODE_R);
    Widgets.push_back(b);

    b = combatButton(bar.options,TCombatWindow::COMBAT_OPTIONS_ID,"icm003.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_OPTIONS].Rollover,
        gCombatWindowHelp[COMBAT_HELP_OPTIONS].RightClick, true);
    b->set_hotkey(KEYCODE_O);
    Widgets.push_back(b);

    b = combatButton(bar.autoCombat,TCombatWindow::COMBAT_AUTO_COMBAT_ID,"icm004.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_AUTO_COMBAT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_AUTO_COMBAT].RightClick, true);
    b->set_hotkey(KEYCODE_A);
    Widgets.push_back(b);

    b = combatButton(bar.cast,TCombatWindow::COMBAT_CAST_SPELL_ID,"icm005.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_CAST_SPELL].Rollover,
        gCombatWindowHelp[COMBAT_HELP_CAST_SPELL].RightClick, true);
    b->set_hotkey(KEYCODE_C);
    Widgets.push_back(b);

    b = combatButton(bar.wait,TCombatWindow::COMBAT_WAIT_ID,"icm006.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_WAIT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_WAIT].RightClick, true);
    b->set_hotkey(KEYCODE_W);
    Widgets.push_back(b);

    b = combatButton(bar.defend,TCombatWindow::COMBAT_DEFEND_ID,"icm007.def",bar.extended);
    b->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_DEFEND].Rollover,
        gCombatWindowHelp[COMBAT_HELP_DEFEND].RightClick, true);
    b->set_hotkey(KEYCODE_D);
    b->set_hotkey(KEYCODE_SPACE);
    Widgets.push_back(b);

    for (std::vector<widget*>::iterator it = Widgets.begin(); it != Widgets.end(); ++it) {
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
    }

    if (gpCombatManager->IsHuman[COMBAT_ATTACKER]
        && gpCombatManager->IsHuman[COMBAT_DEFENDER])
        parent->WidgetSetStatus(TCombatWindow::COMBAT_AUTO_COMBAT_ID,
                                widget::WIDGET_DIMMED_NODRAW);
}

type_combat_sub_window::~type_combat_sub_window()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* item = *it;
        if (item) {
            ParentWindow->RemoveWidget(item);
            delete item;
        }
    }
}

void type_combat_sub_window::set_rollover(const char*)
{
}

void type_combat_sub_window::set_rollover_buttons(i32, i32)
{
}

void type_combat_sub_window::DisableAllButtons()
{
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_SURRENDER_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_RETREAT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_OPTIONS_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_AUTO_COMBAT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_CAST_SPELL_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_WAIT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_DEFEND_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->DrawWindow(false);
    gpWindowManager->UpdateScreen(-screenMargin(), Y, canvasWidth(), Height);
}

// A queue entry is a native army portrait and a separate amount field.
// Extended mode uses the original large portrait artwork scaled to fit;
// compact mode uses small creature sprites with the amount beside them.
class TCombatQueueWidget : public bitmapBorder {
    struct Entry {
        const army* stack;
        i32 type, count, player, round, hp, maxHp;
        bool current;
        bool operator==(const Entry& b) const {
            return stack==b.stack && type==b.type && count==b.count && player==b.player
                && round==b.round && hp==b.hp && maxHp==b.maxHp && current==b.current;
        }
    };
    struct Raster {
        CSprite* sprite;
        i32 frame,width,height;
        std::vector<queuecard::Pixel> pixels;
    };
    const bool extended;
    CSprite* portraits;
    CSprite* flags;
    CSprite* cardSkin;
    font* countFont;
    font* roundFont;
    std::vector<Entry> entries;
    mutable std::vector<Raster> rasters; // native sprite raster cached for the life of this bar
    i32 page = 0;
    bool showCards=false;
    i32 hoverSlot=-1;
    u16 hoverColor=0;
    i32 hoverX=0,hoverY=0;
    bool hoverEnabled=false;

    queuecard::Rect Region() const { return {x,y,width,height}; }
    battlelayer::Geometry Geometry() const {
        return {parentWindow?parentWindow->width:SCREEN_WIDTH,0};
    }
    i32 Capacity() const { return extended?Geometry().capacity():queuecard::maxSlots(false,Region()); }
    queuecard::Cards Cards() const {
        if(!extended)return queuecard::cards(false,Region(),static_cast<i32>(entries.size()),page);
        return queuecard::cards(Geometry(),static_cast<i32>(entries.size()),page);
    }
    i32 LimitPage(i32 requested) const {return std::clamp(requested,0,std::max(0,static_cast<i32>(entries.size())-Capacity()));}
    queuecard::Rect absolute(queuecard::Rect rect) const {
        rect.x+=parentWindow->x; rect.y+=parentWindow->y;
        return rect;
    }
    // Render through the genuine DrawInterface decoder/palette. Two different
    // initial pixels let us recover transparency exactly even if an opaque
    // sprite pixel happens to equal one sentinel. Reconstruction is needed
    // only when the actual native frame does not fit the allocated pane.
    const Raster& Rasterize(CSprite* sprite,i32 frame,i32 w,i32 h) const {
        for (const auto& raster:rasters)
            if (raster.sprite==sprite && raster.frame==frame && raster.width==w && raster.height==h)
                return raster;
        const auto size=static_cast<size_t>(w)*h;
        std::vector<u16> a(size,0),b(size,0xffff);
        sprite->DrawInterface(frame,0,0,w,h,a.data(),0,0,w,h,w*2,false);
        sprite->DrawInterface(frame,0,0,w,h,b.data(),0,0,w,h,w*2,false);
        Raster raster{sprite,frame,w,h,{}};
        raster.pixels.reserve(size);
        for (size_t i=0;i<size;++i) raster.pixels.push_back({a[i],a[i]==b[i]});
        rasters.push_back(std::move(raster));
        return rasters.back();
    }
    void DrawIcon(CSprite* sprite,i32 frame,queuecard::Rect box,Bitmap16Bit* screen,
                  i32 sharedW=0,i32 sharedH=0) const {
        if (!sprite || frame<0 || frame>=sprite->GetNumFrames()) return;
        const CSpriteFrame* real=sprite->GetFrame(0,frame);
        const i32 w=sharedW>0?sharedW:real->GetWidth(),h=sharedH>0?sharedH:real->GetHeight();
        const auto dest=queuecard::fit({0,0,w,h},box);
        if (dest.width<=0 || dest.height<=0) return;
        if (dest.width==w && dest.height==h) {
            sprite->DrawInterface(frame,0,0,w,h,screen,dest.x,dest.y,false);
        } else {
            const auto& raster=Rasterize(sprite,frame,w,h);
            queuecard::scaleCoverage(w,h,dest,[&](i32 x,i32 y){return raster.pixels[y*w+x];},
                [&](i32 x,i32 y){return *screen->GetMap(x,y);},
                [&](i32 x,i32 y,u16 c){*screen->GetMap(x,y)=c;});
        }
    }
    void DrawCard(queuecard::Rect box,Bitmap16Bit* screen,bool current) const {
        const i32 frame=nativeskin::frameOrDefault(current?button::eButtonHighlighted:button::eButtonNormal,
            button::eButtonNormal,cardSkin->GetNumFrames());
        if (frame<0) return;
        nativeskin::forEachSlice({0,0,cardSkin->GetWidth(),cardSkin->GetHeight()},
            {box.x,box.y,box.width,box.height},3,3,[&](nativeskin::Rect src,nativeskin::Rect dst){
                cardSkin->DrawInterface(frame,src.x,src.y,src.width,src.height,screen,dst.x,dst.y,false);
            });
    }
    bool Text(font* face,const char* text,queuecard::Rect box,Bitmap16Bit* screen,font::TColor color) const {
        if (box.width<=0 || box.height<face->fs.height || face->LongestLineWidth(text)>box.width) return false;
        const u32 justify=font::CENTER_JUSTIFIED | (face->fs.height<=box.height?font::VERT_CENTER_JUSTIFIED:0);
        face->DrawBoundedString(text,screen,box.x,box.y,box.width,box.height,color,justify);
        return true;
    }
public:
    explicit TCombatQueueWidget(bool tall,queuecard::Rect slot)
        : bitmapBorder(slot.x,slot.y-COMBAT_AREA_HEIGHT,slot.width,slot.height,
                       TCombatWindow::COMBAT_QUEUE_ID,tall?"diboxbck.pcx":"cRollovr.pcx",widget::BITMAP_BORDER),
          extended(tall),portraits(ResourceManager::GetSprite(tall?"twcrport.def":"cprsmall.def")),
          flags(ResourceManager::GetSprite("itgflags.def")),cardSkin(ResourceManager::GetSprite("OvButn3.def")),
          countFont(ResourceManager::GetFont("tiny.fnt")),roundFont(ResourceManager::GetFont("medfont.fnt"))
    { status &= ~(WIDGET_ACTIVE | WIDGET_DRAWN); }
    ~TCombatQueueWidget() override {
        ResourceManager::Dispose(portraits); ResourceManager::Dispose(flags);
        ResourceManager::Dispose(cardSkin); ResourceManager::Dispose(countFont); ResourceManager::Dispose(roundFont);
    }
    bool Refresh() {
        std::vector<Entry> next;
        auto append=[&](const army* stack,i32 offset) {
            const i32 count=stack->numTroopsToShowOverride!=army::NO_TROOP_COUNT_OVERRIDE
                ? stack->numTroopsToShowOverride : stack->numTroops;
            const i32 side=offset && battlequeue::expiredBy(stack->get_spell_time(eSpellHypnotize),offset)
                ? stack->group : stack->get_controlling_side();
            next.push_back({stack,stack->armyType,count,gpCombatManager->iPlayer[side],0,
                std::max(0,stack->sMonInfo.hitPoints-stack->residualDamage),stack->sMonInfo.hitPoints,
                !offset && gpCombatManager->IsTurnQueueCurrent(stack)});
        };
        const auto current=gpCombatManager->BuildTurnQueue();
        for (const army* stack:current) append(stack,0);
        const auto rounds=gpCombatManager->BuildFollowingRounds(current,Capacity());
        i32 offset=0;
        for (const auto& round:rounds) {
            next.push_back({nullptr,0,0,-1,gpCombatManager->BattleQueueNextRoundNumber()+offset,0,0,false});
            ++offset;
            for (const army* stack:round) append(stack,offset);
        }
        if (next==entries) return false;
        if (next.empty() || entries.empty() || next.front().stack!=entries.front().stack) page=0;
        entries=std::move(next);
        page=LimitPage(page);
        SetHover(hoverX,hoverY,hoverEnabled);
        return true;
    }
    bool Empty() const { return entries.empty(); }
    void SetVisibleCards(bool show) {
        showCards=show;
        if(!show) SetHover(0,0,false);
    }
    bool Previous() const { return page>0; }
    bool Next() const { return page+Capacity()<static_cast<i32>(entries.size()); }
    bool Scroll(i32 delta) {
        const i32 next=LimitPage(page+delta*Capacity());
        if (next==page) return false;
        page=next; SetHover(hoverX,hoverY,hoverEnabled); return true;
    }
    i32 SlotAt(i32 sx,i32 sy) const {
        if(!parentWindow || !showCards || !(status&WIDGET_DRAWN)) return -1;
        return queuecard::slotAt(Cards(),sx-parentWindow->x,sy-parentWindow->y);
    }
    const army* ArmyAt(i32 sx,i32 sy) const {
        const i32 slot=SlotAt(sx,sy);
        if (slot<0 || page+slot>=static_cast<i32>(entries.size())) return nullptr;
        const Entry& e=entries[page+slot];
        return e.stack && e.stack->armyType==e.type && e.stack->numTroops>0
            && !e.stack->Is(creatureDead) && combatManager::ValidHex(e.stack->gridIndex)
            ? e.stack : nullptr;
    }
    bool SetHover(i32 sx,i32 sy,bool enabled) {
        hoverX=sx;hoverY=sy;hoverEnabled=enabled;
        const army* stack=enabled?ArmyAt(sx,sy):nullptr;
        const i32 slot=stack?SlotAt(sx,sy):-1;
        // A projected entry for the acting creature is still the same live
        // creature. Color is independent of that entry's forecast offset.
        const u16 color=stack?(gpCombatManager->m_selectorArmy==stack ||
            gpCombatManager->IsTurnQueueCurrent(stack)
            ?gGamePalette->Palette[0x60]:combatstyle::queueHoverColor):0;
        const bool changed=slot!=hoverSlot || color!=hoverColor;
        hoverSlot=slot;hoverColor=color;
        return changed;
    }
    i32 Main(message& msg) override {
        // The queue is not a left-click widget. Only a real stack under a
        // right-button press emits the normal native quick-view command.
        if (msg.id==MESSAGE_RIGHT_BUTTON_DOWN && !is_asleep() && parentWindow
            && static_cast<TCombatWindow*>(parentWindow)->QueueArmyAt(msg.mouseX,msg.mouseY)) {
            msg.id=MESSAGE_WIDGET;
            msg.qualifier=MESSAGE_MODIFIER_RIGHT;
            msg.codeX=WIDGET_RIGHT_SELECT;
            msg.codeY=id;
            return MESSAGE_DISPATCH_FORWARD;
        }
        return bitmapBorder::Main(msg);
    }
    void Draw() const override {
        if (!(status&WIDGET_DRAWN)) return;
        Bitmap16Bit* screen=gpWindowManager->screenBitmap;
        drawFittedNativeBitmap(borderBitmap,screen,{parentWindow->x+x,parentWindow->y+y,width,height},extended?0:3,extended?0:3);
        auto& layer=battlelayer::panel();
        const bool hd=extended && layer.active;
        if (hd) layer.queue(showCards?Cards().count:0);
        if (!showCards) {
            if (hd) layer.remember(screen,widgetRect(*this));
            return;
        }
        const auto cards=Cards();
        for (i32 i=0;i<cards.count;++i) {
            const Entry& e=entries[cards.start+i];
            const auto card=absolute(cards.card(i));
            if(hd){
                const auto theme=combatTheme();
                const u16 team=e.player>=0 && e.player<kNumPlayers
                    ?gPlayerPalette->Palette[e.player*32+15]:theme.neutral;
                battlepaint::card(layer,i,borderBitmap,portraits,countFont,roundFont,
                    {e.type+CREATURE_PORTRAIT_FIRST_FRAME,e.count,e.round,e.hp,e.maxHp,team,e.current,
                     language::Tr("combat.queue.round"),e.stack?e.stack->GetName():nullptr});
                if(i==hoverSlot && e.stack) layer.cardHover(i,hoverColor);
                layer.copyTo(screen,layer.geometry.card(i));
                continue;
            }
            if (!hd) DrawCard(card,screen,e.current);
            if (extended && !hd) battleFrame(screen,card,e.current,2);
            if (!e.stack) {
                char number[16]; std::snprintf(number,sizeof(number),"%d",e.round);
                if (extended) {
                    const queuecard::Rect roundBox{card.x+2,card.y+13,card.width-4,15};
                    if (!Text(roundFont,number,roundBox,screen,font::HEADING))
                        Text(countFont,number,roundBox,screen,font::HEADING);
                    Text(countFont,language::Tr("combat.queue.round"),{card.x+2,card.y+34,card.width-4,12},screen,font::HEADING);
                } else {
                    const queuecard::Rect forecastBox{card.x+2,card.y+2,card.width-4,12};
                    if (!Text(countFont,language::Tr("combat.queue.forecast"),forecastBox,screen,font::HEADING))
                        Text(countFont,"~",forecastBox,screen,font::HEADING);
                    Text(countFont,number,{card.x+2,card.y+16,card.width-4,13},screen,font::PRIMARY);
                }
                continue;
            }
            const i32 frame=e.type+CREATURE_PORTRAIT_FIRST_FRAME;
            const auto pane=absolute(cards.portrait(i));
            if (frame>=0 && frame<portraits->GetNumFrames()) {
                DrawIcon(portraits,frame,pane,screen);
                if (extended && e.current) {
                    const CSpriteFrame* real=portraits->GetFrame(0,frame);
                    DrawIcon(portraits,CREATURE_PORTRAIT_SELECTION_FRAME,pane,screen,real->GetWidth(),real->GetHeight());
                }
            } else {
                Text(countFont,e.stack->GetName(),pane,screen,font::PRIMARY);
            }
            char number[16];
            if (e.count<STACK_COUNT_ABBREVIATION_THRESHOLD) std::snprintf(number,sizeof(number),"%d",e.count);
            else std::snprintf(number,sizeof(number),"%dk",e.count/1000);
            bool flag=!extended && e.player>=0 && e.player<kNumPlayers && e.player<flags->GetNumFrames();
            const auto amountBox=absolute(cards.countBox(i));
            if (countFont->LongestLineWidth(number)>amountBox.width && e.count>=1000)
                std::snprintf(number,sizeof(number),"%dk",e.count/1000);
            if (countFont->LongestLineWidth(number)>amountBox.width && e.count>=1000000)
                std::snprintf(number,sizeof(number),"%dm",e.count/1000000);
            if (extended) {
                const auto theme=combatTheme();
                const u16 team=e.player>=0 && e.player<kNumPlayers
                    ? gPlayerPalette->Palette[e.player*32+15] : theme.neutral;
                paintCount(screen,amountBox,absolute(cards.healthBox(i)),team,e.hp,e.maxHp,hd);
                if(hd) layer.health(i,combatstyle::healthWidth(e.hp,e.maxHp,64));
            }
            if (flag) DrawIcon(flags,e.player,absolute(cards.flagBox(i)),screen);
            Text(countFont,number,amountBox,screen,font::WHITE);
            if (!extended && e.current && cardSkin->GetNumFrames()<=button::eButtonHighlighted)
                screen->FrameRect(card.x,card.y,card.width,card.height,gGamePalette->Palette[coloredBorderFrame::SELECTION_COLOR]);
            if(i==hoverSlot && card.width>2 && card.height>2)
                screen->FrameRect(card.x+1,card.y+1,card.width-2,card.height-2,hoverColor);
        }
        if(hd) layer.remember(screen,widgetRect(*this));
    }
};

// Keep even null entries in Widgets, but register only live widgets.
// The placement bar skips null entries in both lists.
TCombatControlSubWindow::TCombatControlSubWindow(heroWindow* parent)
    : type_combat_sub_window(parent, "cbar.pcx")
{
    std::vector<widget*> new_widgets;

    const auto bar=queuecard::screenLayout(parent->height>SCREEN_HEIGHT,parent->width,parent->height);
    m_extended=bar.extended;
    const auto makeLog=[&](auto* logType) {
        using Log=std::remove_pointer_t<decltype(logType)>;
        return new Log(bar.log.x,bar.log.y-COMBAT_AREA_HEIGHT,bar.log.width,bar.log.height,"",
            "smalfont.fnt",bar.extended?"diboxbck.pcx":"cRollovr.pcx",font::PRIMARY,TCombatWindow::COMBAT_ROLLOVER_ID,
            font::CENTER_JUSTIFIED | (bar.extended?font::VERT_CENTER_JUSTIFIED:0),widget::TEXT_WIDGET);
    };
    m_rolloverWidget=bar.extended
        ? static_cast<bitmapBackedTextWidget*>(makeLog(static_cast<TCombatSkinLog*>(nullptr)))
        : makeLog(static_cast<bitmapBackedTextWidget*>(nullptr));
    m_rolloverWidget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_ROLLOVER].Rollover,
        gCombatWindowHelp[COMBAT_HELP_ROLLOVER].RightClick, true);
    if (bar.extended) m_rolloverWidget->SetFittedBackground(0,0);
    new_widgets.push_back(m_rolloverWidget);
    m_queueWidget = new TCombatQueueWidget(bar.extended,bar.queue);
    new_widgets.push_back(m_queueWidget);

    if (!bar.extended) {
        m_logScrollUpButton = new type_func_button(bar.logUp.x,bar.logUp.y-COMBAT_AREA_HEIGHT,bar.logUp.width,bar.logUp.height,
            TCombatWindow::COMBAT_LOG_SCROLL_UP_ID,
            "ComSlide.def", TCombatWindow::scroll_up);
        m_logScrollUpButton->set_help_text(
            gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].Rollover,
            gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].RightClick, true);
        m_logScrollUpButton->set_disabled_frame(SLIDER_DECREASE_PRESSED);
        m_logScrollUpButton->set_hotkey(KEYCODE_UP);
        new_widgets.push_back(m_logScrollUpButton);

        m_logScrollDownButton = new type_func_button(bar.logDown.x,bar.logDown.y-COMBAT_AREA_HEIGHT,bar.logDown.width,bar.logDown.height,
            TCombatWindow::COMBAT_LOG_SCROLL_DOWN_ID,
            "ComSlide.def", TCombatWindow::scroll_down,
            SLIDER_INCREASE_FRAME, SLIDER_INCREASE_PRESSED);
        m_logScrollDownButton->set_help_text(
            gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].Rollover,
            gCombatWindowHelp[COMBAT_HELP_LOG_SCROLL].RightClick, true);
        m_logScrollDownButton->set_hotkey(KEYCODE_DOWN);
        m_logScrollDownButton->set_disabled_frame(SLIDER_INCREASE_PRESSED);
        new_widgets.push_back(m_logScrollDownButton);
    }

    for (std::vector<widget*>::iterator it = new_widgets.begin(); it != new_widgets.end(); ++it) {
        Widgets.push_back(*it);
        if (*it)
            AddWidget(*it, APPEND_PRIORITY);
    }

    if (m_logScrollUpButton) m_logScrollUpButton->send_message(widget::WIDGET_SET_STATUS,
        widget::WIDGET_DIMMED);
    if (m_logScrollDownButton) m_logScrollDownButton->send_message(widget::WIDGET_SET_STATUS,
        widget::WIDGET_DIMMED);
}

TCombatControlSubWindow::~TCombatControlSubWindow()
{
}

void TCombatControlSubWindow::UpdateScrollButtons()
{
    const bool up = !m_extended && m_queueVisible ? m_queueWidget->Previous() : m_logVisible && m_logStart>0;
    const bool down = !m_extended && m_queueVisible ? m_queueWidget->Next() : m_logVisible && m_logStart+2<m_logCount;
    auto mark = [&](type_func_button* arrow,bool enable) {
        if (!arrow) return;
        const bool was=(arrow->status & widget::WIDGET_DIMMED)==0;
        if (enable) arrow->status &= ~widget::WIDGET_DIMMED;
        else arrow->status |= widget::WIDGET_DIMMED;
        m_queueDirty |= was!=enable;
    };
    mark(m_logScrollUpButton,up);
    mark(m_logScrollDownButton,down);

}

void TCombatControlSubWindow::set_rollover_buttons(i32 start, i32 count)
{
    m_logStart=start;
    m_logCount=count;
    UpdateScrollButtons();
}

void TCombatControlSubWindow::set_rollover(const char* new_text)
{
    m_rolloverWidget->SetText(new_text);
    if (m_logVisible) {
        m_rolloverWidget->send_message(widget::WIDGET_DRAW, 0);
        m_rolloverWidget->force_update();
    }
}

void TCombatControlSubWindow::RefreshQueue(bool wantQueue,bool wantLog,bool update)
{
    if (wantQueue && m_queueWidget->Refresh()) m_queueDirty=true;
    const bool queueVisible=wantQueue && !m_queueWidget->Empty();
    // On the real taller canvas the status/log and queue are separate.
    // Compact mode explicitly falls back to alternating the same region.
    const bool logVisible=wantLog && (m_extended || !queueVisible);
    if (queueVisible!=m_queueVisible || logVisible!=m_logVisible) m_queueDirty=true;
    m_queueVisible=queueVisible;
    m_logVisible=logVisible;
    m_queueWidget->SetVisibleCards(queueVisible);
    if (m_extended || queueVisible) m_queueWidget->status |= widget::WIDGET_DRAWN;
    else m_queueWidget->status &= ~widget::WIDGET_DRAWN;
    if (logVisible) m_rolloverWidget->status |= widget::WIDGET_DRAWN|widget::WIDGET_ACTIVE;
    else {
        m_rolloverWidget->status &= ~(widget::WIDGET_DRAWN|widget::WIDGET_ACTIVE);
        // Chat owns the log rectangle while active. Do not leave the
        // high-resolution log text from the previous widget underneath.
        auto& layer=battlelayer::panel();
        if(m_extended&&layer.active)layer.fill(layer.geometry.logBox(),0);
    }
    UpdateScrollButtons();
    if (!m_queueDirty || !update) return;
    if (m_extended || m_queueVisible) m_queueWidget->Draw();
    // Do not paint the log over the independently owned chat field.
    if (m_logVisible) m_rolloverWidget->Draw();
    if (m_logScrollUpButton) m_logScrollUpButton->Draw();
    if (m_logScrollDownButton) m_logScrollDownButton->Draw();

    const auto bar=queuecard::screenLayout(m_extended,ParentWindow->width,ParentWindow->height);
    const i32 left=std::min(bar.queue.x,bar.log.x),right=m_extended?bar.queue.x+bar.queue.width:bar.logUp.x+bar.logUp.width;
    gpWindowManager->UpdateScreen(left+ParentWindow->x,bar.bar.y+ParentWindow->y,right-left,bar.bar.height);
    m_queueDirty=false;
}

bool TCombatControlSubWindow::ScrollQueue(i32 delta)
{
    if (m_extended || !m_queueVisible) return false;
    PageQueue(delta);
    return true;
}

void TCombatControlSubWindow::PageQueue(i32 delta)
{
    if (m_queueVisible && m_queueWidget->Scroll(delta)) {
        m_queueDirty=true;
        RefreshQueue(true,m_logVisible,true);
    }
}

bool TCombatControlSubWindow::SetQueueCardHover(i32 x,i32 y,bool enabled)
{
    const bool changed=m_queueWidget->SetHover(x,y,enabled && m_queueVisible);
    m_queueDirty |= changed;
    return changed;
}

const army* TCombatControlSubWindow::QueueArmyAt(i32 x,i32 y) const
{
    return m_queueVisible ? m_queueWidget->ArmyAt(x,y) : nullptr;
}

void TCombatControlSubWindow::DisableAllButtons()
{
    type_combat_sub_window::DisableAllButtons();
}

TCombatPlacementSubWindow::TCombatPlacementSubWindow(heroWindow* parent)
    : type_combat_sub_window(parent, "CoPlacbr.pcx")
{
    std::vector<widget*> new_widgets;

    // Ending placement uses the same number as DIALOG_RETURN_OK.
    const auto bar=queuecard::screenLayout(parent->height>SCREEN_HEIGHT,parent->width,parent->height);
    widget* new_widget = combatButton(bar.placementNext,TCombatWindow::COMBAT_PLACEMENT_NEXT_ID,"ICM011.def",bar.extended,
        button::eButtonNormal,button::eButtonSelected,KEYCODE_SPACE);
    new_widget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_PLACEMENT_NEXT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_PLACEMENT_NEXT].RightClick, true);
    new_widgets.push_back(new_widget);

    new_widget = combatButton(bar.placementEnd,TCombatWindow::COMBAT_END_PLACEMENT_ID,"ICM012.def",bar.extended,
        button::eButtonNormal,button::eButtonSelected,KEYCODE_ENTER);
    new_widget->set_help_text(
        gCombatWindowHelp[COMBAT_HELP_END_PLACEMENT].Rollover,
        gCombatWindowHelp[COMBAT_HELP_END_PLACEMENT].RightClick, true);
    new_widgets.push_back(new_widget);

    for (std::vector<widget*>::iterator it = new_widgets.begin(); it != new_widgets.end(); ++it) {
        widget* w = *it;
        if (w) {
            Widgets.push_back(w);
            AddWidget(w, APPEND_PRIORITY);
        }
    }
}

TCombatPlacementSubWindow::~TCombatPlacementSubWindow()
{
}

void TCombatPlacementSubWindow::DisableAllButtons()
{
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_PLACEMENT_NEXT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    ParentWindow->WidgetSetStatus(TCombatWindow::COMBAT_END_PLACEMENT_ID,
                                    widget::WIDGET_DIMMED_NODRAW);
    type_combat_sub_window::DisableAllButtons();
}

TCombatHeroSubWindow::TCombatHeroSubWindow(
    i32 x, i32 y, i32 w, i32 h, heroWindow* parent)
    : TSubWindow(x, y, w, h, parent)
{
    Widgets.reserve(12);

    m_backgroundWidget = new bitmapBorder(
        0, 0, 78, 202, 0x834, "CHrPop.pcx", widget::BITMAP_BORDER);
    Widgets.push_back(m_backgroundWidget);
    m_portrait = new bitmapBorder(
        10, 6, HERO_PORTRAIT_WIDTH, HERO_PORTRAIT_HEIGHT,
        0x835, NULL, widget::BITMAP_BORDER);
    Widgets.push_back(m_portrait);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_ATTACK_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 75, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x836, font::LEFT_JUSTIFIED));
    m_attackText = new textWidget(
        9, 75, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x837, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_attackText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DEFENSE_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 87, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x838, font::LEFT_JUSTIFIED));
    m_defenseText = new textWidget(
        9, 87, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x839, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_defenseText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_POWER_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 99, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x83a, font::LEFT_JUSTIFIED));
    m_powerText = new textWidget(
        9, 99, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x83b, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_powerText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_KNOWLEDGE_ABBREVIATION]);
    Widgets.push_back(new textWidget(
        9, 111, 60, 12, gText, "tiny.fnt", font::WHITE,
        0x83c, font::LEFT_JUSTIFIED));
    m_knowledgeText = new textWidget(
        9, 111, 60, 12, NULL, "tiny.fnt", font::WHITE,
        0x83d, font::RIGHT_JUSTIFIED);
    Widgets.push_back(m_knowledgeText);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_MORALE]);
    Widgets.push_back(new textWidget(
        9, 131, 60, 12, gText, "tiny.fnt", font::PRIMARY,
        0x83e, font::LEFT_JUSTIFIED));
    m_moraleIcon = new iconWidget(
        47, 131, 22, 12, 0x83f, "imrls.def");
    Widgets.push_back(m_moraleIcon);

    sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_LUCK]);
    Widgets.push_back(new textWidget(
        9, 143, 60, 12, gText, "tiny.fnt", font::PRIMARY,
        0x840, font::LEFT_JUSTIFIED));
    m_luckIcon = new iconWidget(
        47, 143, 22, 12, 0x841, "ilcks.def");
    Widgets.push_back(m_luckIcon);

    m_manaText = new textWidget(
        7, 165, 64, 30, NULL, "tiny.fnt", font::WHITE,
        0x842, font::CENTER_JUSTIFIED | font::VERT_CENTER_JUSTIFIED);
    Widgets.push_back(m_manaText);

    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
        AddWidget(w, APPEND_PRIORITY);
    }

    m_shown = false;
}

// The hero and creature panels delete their widgets without calling RemoveWidget.

TCombatHeroSubWindow::~TCombatHeroSubWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* w = *it;
        if (w)
            delete w;
    }
}

void TCombatHeroSubWindow::Update(const hero& info, const hero* otherHero,
                                  bool on_cursed_ground)
{
    char buffer[64];

    m_backgroundWidget->SetPlayerPaletteColors(info.playerOwner);
    m_portrait->SetImage(akHeroTraits[info.portrait].m_large_portrait_name);

    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillAttack));
    m_attackText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillDefense));
    m_defenseText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillPower));
    m_powerText->SetText(buffer);
    sprintf(buffer, "%d", info.GetPrimarySkill(ePriSkillKnowledge));
    m_knowledgeText->SetText(buffer);

    m_moraleIcon->SetIconFrame(
        info.GetMorale(otherHero, on_cursed_ground, true)
        + MORALE_LUCK_NEUTRAL_FRAME);
    m_luckIcon->SetIconFrame(
        info.GetLuck(otherHero, on_cursed_ground, true)
        + MORALE_LUCK_NEUTRAL_FRAME);

    sprintf(buffer, "%s\n%d/%d", (*GameText)[GENERAL_TEXT_SPELL_POINTS_LABEL], info.mana,
            info.GetMaxMana());
    m_manaText->SetText(buffer);
}

void TCombatHeroSubWindow::Show()
{
    if (m_shown)
        return;
    SaveBackground();
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status |= widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN;
    }
    Draw(false, heroWindow::MIN_WIDGET_ID, heroWindow::MAX_WIDGET_ID);
    gpWindowManager->UpdateScreen(
        X + ParentWindow->x, Y + ParentWindow->y, Width + 1, Height);
    m_shown = true;
}

void TCombatHeroSubWindow::UnShow()
{
    if (!m_shown)
        return;
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
    }
    m_shown = false;
    // Retail bug: the original puts back what it saved: stacks, shades and
    // chat as they were when the panel appeared.
    Bitmap16Bit scene(SCREEN_WIDTH, SCREEN_HEIGHT);
    gpCombatManager->ComposeScene(&scene);
    ReplaceBackground(scene);
    RestoreBackground();
}

// Each layout has its own spell icon origins and spacing. Both finish with
// a text overlay for the case where no spells are active.
TCombatCreatureSubWindow::TCombatCreatureSubWindow(
    i32 x, i32 y, i32 w, i32 h, heroWindow* parent, i32 view_level)
    : TSubWindow(x, y, w, h, parent), m_viewLevel(view_level)
{
    Widgets.reserve(11);

    if (view_level == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
        m_backgroundWidget = new bitmapBorder(
            0, 0, 78, 288, 0x898, "CCrPop.pcx", widget::BITMAP_BORDER);
        Widgets.push_back(m_backgroundWidget);
        m_creatureIcon = new iconWidget(
            10, 6, STACK_ICON_WIDTH, STACK_ICON_HEIGHT, 0x899, "TwCrPort.def");
        Widgets.push_back(m_creatureIcon);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_ATTACK_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 75, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89a, font::LEFT_JUSTIFIED));
        m_attackText = new textWidget(
            9, 75, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89b, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_attackText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DEFENSE_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 87, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89c, font::LEFT_JUSTIFIED));
        m_defenseText = new textWidget(
            9, 87, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89d, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_defenseText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_DAMAGE_ABBREVIATION]);
        Widgets.push_back(new textWidget(
            9, 99, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x89e, font::LEFT_JUSTIFIED));
        m_damageText = new textWidget(
            9, 99, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x89f, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_damageText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_HEALTH_LABEL]);
        Widgets.push_back(new textWidget(
            9, 111, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a0, font::LEFT_JUSTIFIED));
        m_healthText = new textWidget(
            9, 111, 60, 12, NULL, "tiny.fnt", font::WHITE,
            0x8a1, font::RIGHT_JUSTIFIED);
        Widgets.push_back(m_healthText);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_MORALE]);
        Widgets.push_back(new textWidget(
            9, 131, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a2, font::LEFT_JUSTIFIED));
        m_moraleIcon = new iconWidget(
            47, 131, 22, 12, 0x8a3, "imrls.def");
        Widgets.push_back(m_moraleIcon);

        sprintf(gText, "%s:", (*GameText)[GENERAL_TEXT_LUCK]);
        Widgets.push_back(new textWidget(
            9, 143, 60, 12, gText, "tiny.fnt", font::WHITE,
            0x8a4, font::LEFT_JUSTIFIED));
        m_luckIcon = new iconWidget(
            47, 143, 22, 12, 0x8a5, "ilcks.def");
        Widgets.push_back(m_luckIcon);

        m_countText = new textWidget(
            10, 8, STACK_ICON_WIDTH, STACK_ICON_HEIGHT, NULL, "Verd10B.fnt", font::WHITE,
            0x8a6, font::RIGHT_JUSTIFIED | font::BOTTOM_JUSTIFIED);
        Widgets.push_back(m_countText);

        i32 spellX = 15;
        i32 spellY = 169;
        i32 spellWidth = ACTIVE_SPELL_ICON_WIDTH;
        i32 spellHeight = ACTIVE_SPELL_ICON_HEIGHT;
        i32 spellSpacing = 38;
        for (i32 i = 0; i < SPELL_ICON_COUNT; ++i) {
            m_spellIcons[i] = new iconWidget(
                spellX, spellY, spellWidth, spellHeight, 0x8a7 + i,
                "spellint.def", ACTIVE_SPELL_EMPTY_FRAME);
            Widgets.push_back(m_spellIcons[i]);
            spellY += spellSpacing;
        }
        m_spellText = new textWidget(
            15, 169, spellWidth, spellHeight, "", "tiny.fnt", font::PRIMARY,
            0x8aa, font::CENTER_JUSTIFIED);
    } else {
        m_backgroundWidget = new bitmapBorder(
            0, 0, 78, 126, 0x898, "SpellInf.pcx", widget::BITMAP_BORDER);
        Widgets.push_back(m_backgroundWidget);

        i32 spellX = 15;
        i32 spellY = 7;
        i32 spellWidth = ACTIVE_SPELL_ICON_WIDTH;
        i32 spellHeight = ACTIVE_SPELL_ICON_HEIGHT;
        i32 spellSpacing = 38;
        for (i32 i = 0; i < SPELL_ICON_COUNT; ++i) {
            m_spellIcons[i] = new iconWidget(
                spellX, spellY, spellWidth, spellHeight, 0x8a7 + i,
                "spellint.def", ACTIVE_SPELL_EMPTY_FRAME);
            Widgets.push_back(m_spellIcons[i]);
            spellY += spellSpacing;
        }
        m_spellText = new textWidget(
            15, 7, spellWidth, spellHeight, "", "tiny.fnt", font::PRIMARY,
            0x8aa, font::CENTER_JUSTIFIED);
    }

    Widgets.push_back(m_spellText);
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
        AddWidget(w, APPEND_PRIORITY);
    }
    m_shown = false;
}

TCombatCreatureSubWindow::~TCombatCreatureSubWindow()
{
    for (std::vector<widget*>::iterator it = Widgets.begin();
         it != Widgets.end(); ++it) {
        widget* w = *it;
        if (w)
            delete w;
    }
}

void TCombatCreatureSubWindow::Update(const army& info, const hero* owner)
{
    i32 gamePos;
    char buffer[64];

    if (owner != NULL)
        gamePos = owner->playerOwner;
    else
        gamePos = gpGame->GetLocalPlayerGamePos();
    m_backgroundWidget->SetPlayerPaletteColors(gamePos);

    if (m_viewLevel == TCombatOptionsWindow::CREATURE_INFO_LEVEL_VERBOSE) {
        m_creatureIcon->SetIconFrame(info.armyType + CREATURE_PORTRAIT_FIRST_FRAME);
        const TCreatureTypeTraits& normal_traits =
            akCreatureTypeTraits[info.armyType];

        bool canShoot = info.can_shoot(NULL);
        i32 attack = info.get_adjusted_attack(NULL, canShoot);
        i32 defense = info.get_adjusted_defense(NULL, true);
        if (canShoot)
            attack = max(attack, info.get_adjusted_attack(NULL, false));

        sprintf(buffer, "%d(%d)", normal_traits.attackSkill, attack);
        m_attackText->SetText(buffer);
        sprintf(buffer, "%d(%d)", normal_traits.defenseSkill, defense);
        m_defenseText->SetText(buffer);

        // Retail bug: A Ballista's damage is shown without the hero's Attack
        // skill, which multiplies the real damage and the figure in the
        // creature window.
        if (info.sMonInfo.damageLowBound != info.sMonInfo.damageHighBound) {
            sprintf(buffer, "%d-%d", info.sMonInfo.damageLowBound,
                    info.sMonInfo.damageHighBound);
        } else {
            sprintf(buffer, "%d", info.sMonInfo.damageLowBound);
        }
        m_damageText->SetText(buffer);

        sprintf(buffer, "%d", info.sMonInfo.hitPoints);
        m_healthText->SetText(buffer);

        m_moraleIcon->SetIconFrame(info.GetMorale(true) + MORALE_LUCK_NEUTRAL_FRAME);
        m_luckIcon->SetIconFrame(info.GetLuck(true) + MORALE_LUCK_NEUTRAL_FRAME);

        sprintf(buffer, "%d",
                info.numTroopsToShowOverride != army::NO_TROOP_COUNT_OVERRIDE
                    ? info.numTroopsToShowOverride
                    : info.numTroops);
        m_countText->SetText(buffer);
    }

    u32 spell = max(
        0, static_cast<i32>(info.SpellInfluenceQueue.size()) - SPELL_ICON_COUNT);
    for (i32 icon = 0; icon < SPELL_ICON_COUNT; ++icon) {
        if (spell < info.SpellInfluenceQueue.size()) {
            m_spellIcons[icon]->SetIconFrame(
                info.SpellInfluenceQueue[spell] + ACTIVE_SPELL_FIRST_FRAME);
        } else {
            m_spellIcons[icon]->SetIconFrame(ACTIVE_SPELL_EMPTY_FRAME);
        }
        ++spell;
    }

    if (info.SpellInfluenceQueue.size() == 0)
        m_spellText->SetText((*GameText)[GENERAL_TEXT_NO_ACTIVE_SPELLS]);
    else
        m_spellText->SetText("");
}

void TCombatCreatureSubWindow::Show()
{
    if (m_shown)
        return;
    SaveBackground();
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status |= widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN;
    }
    Draw(false, heroWindow::MIN_WIDGET_ID, heroWindow::MAX_WIDGET_ID);
    gpWindowManager->UpdateScreen(
        X + ParentWindow->x, Y + ParentWindow->y, Width, Height);
    m_shown = true;
}

void TCombatCreatureSubWindow::UnShow()
{
    if (!m_shown)
        return;
    for (std::vector<widget*>::iterator current = Widgets.begin();
         current != Widgets.end(); ++current) {
        widget* w = *current;
        if (w)
            w->status &= ~(widget::WIDGET_ACTIVE | widget::WIDGET_DRAWN);
    }
    m_shown = false;
    // Retail bug: the original puts back what it saved: stacks, shades and
    // chat as they were when the panel appeared.
    Bitmap16Bit scene(SCREEN_WIDTH, SCREEN_HEIGHT);
    gpCombatManager->ComposeScene(&scene);
    ReplaceBackground(scene);
    RestoreBackground();
}
