// The text layer without game data: characters of a double-byte code
// page, line breaking, the messages' catalog and numbered arguments.
#include <stdio.h>
#include <string.h>

#include <cmath>
#include <string>
#include <vector>

#include "bitmap16.h"
#include "bitmap816.h"
#include "cspriteframe.h"
#include "Game/graphicsoptions.h"
#include "Game/nativeskin.h"
#include "Game/nativebitmap.h"
#include "Game/combatoptionslayout.h"
#include "Game/queuecard.h"
#include "charset.h"
#include "codepage.h"
#include "font.h"
#include "messages.h"

namespace {

i32 g_failures = 0;

void check(bool good, const char* what)
{
    if (!good) {
        printf("FAILED: %s\n", what);
        ++g_failures;
    }
}

std::string g_file;

void word(u32 value)
{
    g_file += static_cast<char>(value);
    g_file += static_cast<char>(value >> 8);
}

void dword(u32 value)
{
    word(value & 0xffff);
    word(value >> 16);
}

FILE* written()
{
    FILE* file = tmpfile();
    fwrite(g_file.data(), 1, g_file.size(), file);
    rewind(file);
    return file;
}

// Big5: the comma A1 41, the bracket A1 5D, 攻 A7 F0, 功 A5 5C, whose
// second byte is a backslash, and 許 B3 5C without a glyph.
void loadCharacters(CharacterSet& characters)
{
    const u16 list[][3] = {
        { 0xa141, 0xff0c, 0 }, { 0xa15d, 0xff08, 1 }, { 0xa55c, 0x529f, 2 },
        { 0xa7f0, 0x653b, 3 }, { 0xb35c, 0x8a31, 0xffff }
    };
    g_file = "H3CS";
    dword(1);
    dword(950);
    dword(5);
    dword(1);
    dword(4);
    for (const auto& entry : list)
        for (u16 value : entry)
            word(value);
    char name[16] = "test.fnt";
    g_file.append(name, sizeof(name));
    g_file += static_cast<char>(2);   // rows
    g_file += static_cast<char>(10);  // cell width
    g_file += static_cast<char>(1);
    g_file += static_cast<char>(0);
    g_file += static_cast<char>(0);
    g_file += static_cast<char>(1);
    word(0);
    dword(0);
    for (i32 i = 0; i < 8; ++i)
        dword(0x3ff);
    FILE* file = written();
    check(characters.load(file), "characters.bin loads");
    fclose(file);
}

void characters()
{
    // Selected until the end.
    static CharacterSet set;
    loadCharacters(set);
    check(CharacterSet::length("\xa7\xf0") == 1, "without a set each byte is a character");
    CharacterSet::select(&set);
    const char* text = "A\xa5\x5c\xa7\xf0";
    check(CharacterSet::length(text) == 1 && CharacterSet::length(text + 1) == 2
              && CharacterSet::length("") == 0, "the length of a character");
    check(CharacterSet::length("\xa7") == 1, "a lead byte at the end is alone");
    check(CharacterSet::lengthBefore(text, 5) == 2 && CharacterSet::lengthBefore(text, 3) == 2
              && CharacterSet::lengthBefore(text, 1) == 1
              && CharacterSet::lengthBefore(text, 0) == 0, "the length of the one before");
    check(CharacterSet::fit(text, 4) == 3 && CharacterSet::fit(text, 5) == 5, "a whole beginning");
    char field[5];
    memset(field, 'x', sizeof(field));
    CharacterSet::copy(field, text, 4);
    check(memcmp(field, "A\xa5\x5c\0x", 5) == 0, "a copy ends between two characters");
    std::string mixed = "AB\xa7\xf0" "C";
    CharacterSet::lower(mixed);
    check(mixed == "ab\xa7\xf0" "c", "lower case leaves a character's bytes alone");
    check(set.unicode(0xa7f0) == 0x653b && set.fromUnicode(0x529f) == 0xa55c, "Unicode both ways");
    check(set.sheet("TEST.FNT") && !set.sheet("other.fnt"), "a sheet for a font");
    check(set.glyph(*set.sheet("test.fnt"), 0xa7f0) && !set.glyph(*set.sheet("test.fnt"), 0xb35c),
          "a character may have no glyph");
    check(CharacterSet::mayBreakBetween(0xa7f0, 0xa55c)
              && !CharacterSet::mayBreakBetween('a', 'b')
              && !CharacterSet::mayBreakBetween(0xa7f0, 0xa141)
              && !CharacterSet::mayBreakBetween(0xa15d, 0xa7f0), "where a line may end");
}

// The page of a map that does not name it (a player's map in an English game).
void codePages()
{
    std::string why;
    std::vector<std::string> texts;
    texts.push_back("Welcome, hero!");
    check(codepage::detect(texts, why) == 0, "plain letters name no page");
    // "Dobro pozhalovat, geroi! Vash zamok osazhden.", in 1251.
    texts.push_back("\xc4\xee\xe1\xf0\xee \xef\xee\xe6\xe0\xeb\xee\xe2\xe0\xf2\xfc, "
                    "\xe3\xe5\xf0\xee\xe9! \xc2\xe0\xf8 \xe7\xe0\xec\xee\xea "
                    "\xee\xf1\xe0\xe6\xe4\xe5\xed.");
    check(codepage::detect(texts, why) == codepage::CYRILLIC && !why.empty(), "Russian");
    texts.assign(1, "H\xe9ros, le ch\xe2teau est assi\xe9g\xe9. \xc0 vous de jouer, \xeatre "
                    "fran\xe7" "ais!");
    check(codepage::detect(texts, why) == codepage::WESTERN, "French");
    texts.assign(1, "Bohaterze, zamek jest obl\xea\xbfony. Ruszaj do walki, wr\xf3g ju\xbf "
                    "nadci\xb9ga, a ja b\xea" "d\xea czeka\xe6.");
    check(codepage::detect(texts, why) == codepage::CENTRAL_EUROPE, "Polish");
    texts.assign(1, "\xc6");
    check(codepage::detect(texts, why) == 0, "one letter is not enough");
    // "yingxiong, nide chengbao bei weigong le", in 936.
    texts.assign(1, "\xd3\xa2\xd0\xdb\xa3\xac\xc4\xe3\xb5\xc4\xb3\xc7\xb1\xa4\xb1\xbb"
                    "\xce\xa7\xb9\xa5\xc1\xcb\xa1\xa3\xbf\xec\xc8\xa5\xbe\xc8\xcb\xfb"
                    "\xc3\xc7\xa1\xa3");
    check(codepage::detect(texts, why) == codepage::SIMPLIFIED_CHINESE, "Chinese");
}

const CharacterSet* setOfPage(i32 page)
{
    return page == codepage::TRADITIONAL_CHINESE ? CharacterSet::selected() : NULL;
}

font* g_cyrillic;

const font* fontOfPage(const font&, i32 page, i32)
{
    return page == codepage::CYRILLIC ? g_cyrillic : NULL;
}

// Letters of another page than the selected one's in the same line.
void foreignLetters()
{
    std::string zhe = CharacterSet::foreign(codepage::CYRILLIC, 0xe6);
    std::string attack = CharacterSet::foreign(codepage::TRADITIONAL_CHINESE, 0xa7f0);
    check(zhe.size() == 2 && attack.size() == 3, "a letter comes with its page");
    std::string text = "a" + zhe + attack + "b";
    check(CharacterSet::length(text.c_str() + 1) == 2 && CharacterSet::length(text.c_str() + 3) == 3,
          "the length of a foreign letter");
    check(CharacterSet::lengthBefore(text.c_str(), 6) == 3
              && CharacterSet::fit(text.c_str(), 5) == 3, "it is not taken apart");
    CharacterSet::useSets(setOfPage);
    font::UseForeign(fontOfPage);

    font::TFontSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.height = 2;
    spec.abc[i32('H')].abcB = 1;
    spec.Offset[i32('H')] = 0;
    spec.abc[i32('a')].abcB = 5;
    spec.abc[i32('b')].abcB = 5;
    spec.abc[i32('?')].abcB = 3;
    // The capital's foot is in the first row of this font and in the second
    // row of the other.
    u8 pixels[2] = { 0xff, 0 };
    font own("test.fnt", spec, sizeof(pixels), pixels);
    spec.abc[0xe6].abcB = 2;
    spec.Offset[0xe6] = 2;
    u8 foreignPixels[6] = { 0, 0xff, 0, 0, 0xff, 0xff };
    g_cyrillic = new font("test.fnt", spec, sizeof(foreignPixels), foreignPixels);
    check(own.get_string_width(text.c_str()) == 5 + 2 + 11 + 5, "their widths");

    Bitmap16Bit canvas(30, 4);
    canvas.FillRect(0, 0, 30, 4, 7);
    own.DrawBoundedString(zhe.c_str(), &canvas, 0, 0, 30, 4, font::WHITE, font::LEFT_JUSTIFIED);
    // The letter's second row stands on the first, where this font's letters end.
    const u16* rows = static_cast<const u16*>(canvas.GetMap());
    i32 pitch = canvas.GetPitch() / 2;
    check(rows[0] != 7 && rows[1] != 7 && rows[pitch] == 7 && rows[pitch + 1] == 7,
          "drawn on one line");
    font::UseForeign(NULL);
    CharacterSet::useSets(NULL);
}

// Letters 5 wide, spaces 4, double-byte characters 11.
void lines()
{
    font::TFontSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.height = 12;
    for (i32 i = 0x21; i < 0x7f; ++i)
        spec.abc[i].abcB = 5;
    spec.abc[' '].abcB = 4;
    u8 pixels[1] = { 0 };
    font test("test.fnt", spec, 1, pixels);
    const char* const attack = "\xa7\xf0";
    std::string six;
    for (i32 i = 0; i < 6; ++i)
        six += attack;
    check(test.get_string_width(six.c_str()) == 66, "a line's width");
    check(test.LineLength(six.c_str(), 33) == 2, "two lines of three");
    check(test.LongestWrappedLineWidth(six.c_str(), 40) == 33, "the widest of them");
    check(test.longest_word_length(six.c_str()) == 11, "a line can end after each");
    std::vector<std::string> result;
    // The comma would start the second line, so the character before it
    // goes with it.
    std::string comma = std::string(attack) + attack + attack + "\xa1\x41" + attack;
    test.wrap_text(comma.c_str(), 33, result);
    check(result.size() == 2 && result[0] == std::string(attack) + attack,
          "a comma does not start a line");
    test.wrap_text((std::string("{") + six + "}").c_str(), 33, result);
    check(result.size() == 2 && result[1][0] == '{', "a highlight goes on in the next line");
    // A trail byte that is a brace belongs to its character.
    check(test.LineWidth("ab cd") == 24, "Western text beside it");
    test.wrap_text((std::string("abc") + attack + "def ghi").c_str(), 34, result);
    check(result.size() == 2 && result[1] == "def ghi", "words stay whole beside Chinese");
}

font* g_sizes[3];

font* nextSize(const font& wanted)
{
    return &wanted == g_sizes[0] ? g_sizes[1] : &wanted == g_sizes[1] ? g_sizes[2] : NULL;
}

// A label beside a picture takes a lower size of its font, and no other font.
void sizes()
{
    u8 pixels[1] = { 0 };
    const char* const names[3] = { "test.fnt", "test2.fnt", "other.fnt" };
    for (i32 i = 0; i < 3; ++i) {
        font::TFontSpec spec;
        memset(&spec, 0, sizeof(spec));
        spec.height = 12 - i;
        spec.abc['a'].abcB = 7 - i;
        g_sizes[i] = new font(names[i], spec, 1, pixels);
    }
    check(&g_sizes[0]->sizeWithin("aaaa", 24) == g_sizes[0], "the font itself in English");
    font::UseSmaller(nextSize, NULL);
    check(&g_sizes[0]->sizeWithin("aaaa", 28) == g_sizes[0], "a label that has room");
    check(&g_sizes[0]->sizeWithin("aaaa", 27) == g_sizes[1], "a label in the lower size");
    check(&g_sizes[0]->sizeWithin("aaaa", 23) == g_sizes[0], "a label no size has room for");
    // Labels of one window follow each other (TArrowButtons).
    check(&g_sizes[0]->sizeWithin("aaaa", 27).sizeWithin("a", 27) == g_sizes[1],
          "a short label in the size of a long one");
    check(&g_sizes[0]->sizeWithin("a", 27).sizeWithin("aaaa", 27) == g_sizes[1],
          "in any order");
    font::UseSmaller(NULL, NULL);
}

// Real resource-layer drawing, without any installed game files. Both
// the native PCX heading crop and indexed DEF frame go through the same
// fitted slice planner the Graphics dialog calls. The pattern is authored
// here and contains only opaque palette indices.
void nativeSkinPixels()
{
    constexpr int width=481,height=100, canvasW=450,canvasH=100;
    constexpr u16 sentinel=0xffff;
    std::vector<u8> indexed(width*height);
    for (int y=0;y<height;++y)
        for (int x=0;x<width;++x)
            indexed[y*width+x]=static_cast<u8>(10+(x*17+y*37)%246);
    TPalette16 palette;
    for (int i=0;i<256;++i) palette.Palette[i]=static_cast<u16>(0x0800+i*13);
    Bitmap816 bitmap("synthetic.pcx",width,height,indexed.data(),palette,indexed.size());
    CSpriteFrame sprite("synthetic.def",width,height,indexed.data(),indexed.size());
    sprite.Encode(eEncodeGeneralRLE);
    const nativeskin::Rect destinations[]={{11,7,400,24},{31,7,97,28},{31,7,193,21},
                                          {31,7,1,2},{31,7,108,16}};
    constexpr auto title=graphicsoptions::titleCrop, section=graphicsoptions::sectionCrop;
    const nativeskin::Rect sources[]={
        {title.x,title.y,title.width,title.height},
        {section.x,section.y,section.width,section.height},{0,0,108,16}};

    for (const auto src:sources) for (const auto dst:destinations) {
        Bitmap16Bit fromBitmap(canvasW,canvasH),fromSprite(canvasW,canvasH);
        fromBitmap.FillRect(0,0,canvasW,canvasH,sentinel);
        fromSprite.FillRect(0,0,canvasW,canvasH,sentinel);
        const bool painted=nativeskin::forEachSlice(src,dst,4,3,
            [&](nativeskin::Rect a,nativeskin::Rect b) {
                bitmap.Draw(a.x,a.y,a.width,a.height,&fromBitmap,b.x,b.y,false);
                sprite.DrawInterface(a.x,a.y,a.width,a.height,fromSprite.GetMap(),
                    b.x,b.y,canvasW,canvasH,fromSprite.GetPitch(),palette,false);
            });
        check(painted,"native fitted bitmap and DEF draw plan");
        bool same=true, guards=true, corners=true, colors=true;
        for (int y=0;y<canvasH;++y) for (int x=0;x<canvasW;++x) {
            const u16 a=*fromBitmap.GetMap(x,y),b=*fromSprite.GetMap(x,y);
            same=same && a==b;
            const bool inside=x>=dst.x && x<dst.x+dst.width && y>=dst.y && y<dst.y+dst.height;
            guards=guards && (inside ? a!=sentinel : a==sentinel);
            if (inside)
                colors=colors && a>=0x0800 && a<=0x0800+255*13 && (a-0x0800)%13==0;
        }
        corners=corners && *fromBitmap.GetMap(dst.x,dst.y)==palette.Palette[indexed[src.y*width+src.x]];
        if (dst.width>=2 && dst.height>=2)
            corners=corners && *fromBitmap.GetMap(dst.x+dst.width-1,dst.y+dst.height-1)
                ==palette.Palette[indexed[(src.y+src.height-1)*width+src.x+src.width-1]];
        check(same && guards && corners && colors,
              "native PCX/DEF fitted pixels identical, palette exact, corners/guards retained");
    }
}

// Reproduce V10's two compositing failures using only invented pixels and
// the real game Bitmap816 / CSpriteFrame renderer. This is intentionally
// not a reconstruction of retail PCX/DEF artwork.
void oldCombatRenderingFailure()
{
    constexpr int w=481,oldHeight=431,newHeight=531;
    constexpr u16 brown=0x4a45,red=0xb800,portraitColor=0x07e0,guard=0xffff;
    TPalette16 palette;
    for (auto& c:palette.Palette) c=guard;
    palette.Palette[10]=brown; palette.Palette[11]=red; palette.Palette[12]=portraitColor;
    std::vector<u8> panel(w*oldHeight,10);
    // The authorized screenshot shows saturated red in the old bottom-band
    // source repeated into the extended content; use red sentinel pixels
    // rather than copying that protected artwork.
    std::fill(panel.begin()+w*410,panel.end(),11);
    Bitmap816 oldPanel("fixture.pcx",w,oldHeight,panel.data(),palette,panel.size());
    Bitmap16Bit oldScreen(w,newHeight);
    oldScreen.FillRect(0,0,w,newHeight,guard);
    oldPanel.Draw(0,0,w,410,&oldScreen,0,0,false);
    check(nativeskin::forEachSlice({0,410,w,21},{0,410,w,121},0,8,
        [&](nativeskin::Rect src,nativeskin::Rect dst){
            oldPanel.Draw(src.x,src.y,src.width,src.height,&oldScreen,dst.x,dst.y,false);
        }),"V10 actual fitted footer plan renders");
    check(*oldScreen.GetMap(240,200)==brown && *oldScreen.GetMap(240,488)==red,
          "V10 footer fitting reproduces red interior behind new controls");

    // A 32x32 icon and 12px count band cannot both occupy the original
    // 32-high log. Draw the old portrait and count in the old order.
    std::vector<u8> pixels(32*32,12);
    CSpriteFrame portrait("fixture.def",32,32,pixels.data(),pixels.size());
    portrait.Encode(eEncodeGeneralRLE);
    Bitmap16Bit card(34,34);
    card.FillRect(0,0,34,34,guard);
    portrait.DrawInterface(0,0,32,32,card.GetMap(),0,0,34,34,card.GetPitch(),palette,false);
    card.FillRect(1,32-12,30,11,red);
    int erased=0;
    for (int y=0;y<32;++y) for(int x=0;x<32;++x)
        erased+=*card.GetMap(x,y)!=portraitColor;
    check(erased==330,"V10 quantity band overwrites 330 actual portrait pixels with synthetic 11px count font");
}

// Exercise the new stock-component copy and full native fitted log bitmap
// paths with real indexed bitmap decoding. Source colors are synthetic
// sentinels (brown-like interior, red-like old border), not retail art.
void newCombatPanelPixels()
{
    namespace c=combatoptionslayout;
    constexpr u16 red=0xb800,leather=0x4a45,guard=0xffff;
    TPalette16 palette;
    for(int i=0;i<256;++i) palette.Palette[i]=static_cast<u16>(0x2800+i*3);
    palette.Palette[10]=red; palette.Palette[11]=leather;
    std::vector<u8> source(c::sourceWidth*c::sourceHeight,10);
    for(int y=16;y<410;++y) for(int x=20;x<c::sourceWidth-20;++x)
        source[y*c::sourceWidth+x]=static_cast<u8>(20+(x*3+y*17)%200);
    Bitmap816 original("synthetic.pcx",c::sourceWidth,c::sourceHeight,source.data(),palette,source.size());
    std::vector<u8> tile(256*256,11);
    Bitmap816 backdrop("tile.pcx",256,256,tile.data(),palette,tile.size());
    Bitmap16Bit screen(c::width,c::height);
    screen.FillRect(0,0,c::width,c::height,guard);
    for(int y=0;y<c::height;y+=256) for(int x=0;x<c::width;x+=256)
        backdrop.Draw(0,0,256,256,&screen,x,y,false);
    for(const auto& panel:c::panels) {
        auto src=panel.source,dst=panel.target;
        check(nativeskin::forEachSlice({src.x,src.y,src.width,src.height},
            {dst.x,dst.y,dst.width,dst.height},panel.edgeX,0,
            [&](nativeskin::Rect a,nativeskin::Rect b){
                original.Draw(a.x,a.y,a.width,a.height,&screen,b.x,b.y,false);
            }),"new inset panels use actual native indexed raster and horizontal fit");
        check(*screen.GetMap(dst.x,dst.y)==palette.Palette[source[src.y*c::sourceWidth+src.x]] &&
              *screen.GetMap(dst.x+dst.width-1,dst.y+dst.height-1)==
              palette.Palette[source[(src.y+src.height-1)*c::sourceWidth+src.x+src.width-1]],
              "inset source corner pixels preserved at target bounds");
    }
    for(int y=16;y<c::height-10;++y) for(int x=16;x<c::width-16;++x)
        check(*screen.GetMap(x,y)!=red && *screen.GetMap(x,y)!=guard,"new native panel content never samples red outer border");
    for(int i=0;i<c::actionCount;++i) {
        auto r=c::action(i);
        check(*screen.GetMap(r.x+r.width/2,r.y+r.height/2)==leather,"workflow row rests on actual native-style leather tile");
    }
    // Log backdrop expands from the native 400x32 PCX to the extended log
    // using production drawFittedNativeBitmap, without resampling its bevel.
    constexpr int sw=400,sh=32;
    std::vector<u8> log(sw*sh,11);
    for(int y=0;y<sh;++y) for(int x=0;x<sw;++x)
        if(x<2||x>=sw-2||y<2||y>=sh-2) log[y*sw+x]=static_cast<u8>(20+(x+y)%200);
    Bitmap816 logBitmap("log.pcx",sw,sh,log.data(),palette,log.size());
    const auto logRect=queuecard::layout(true).log;
    Bitmap16Bit battlefield(800,664);
    battlefield.FillRect(0,0,800,664,guard);
    drawFittedNativeBitmap(&logBitmap,&battlefield,{logRect.x,logRect.y,logRect.width,logRect.height},2,2);
    for(int y=0;y<664;++y) for(int x=0;x<800;++x)
        check(logRect.contains(x,y)?*battlefield.GetMap(x,y)!=guard:*battlefield.GetMap(x,y)==guard,
              "actual fitted log draw does not overwrite board, queue or other controls");
    check(*battlefield.GetMap(logRect.x,logRect.y)==palette.Palette[log.front()] &&
          *battlefield.GetMap(logRect.x+logRect.width-1,logRect.y+logRect.height-1)==palette.Palette[log.back()],
          "native fitted log preserves actual source corner colors");
}

// Real native sprite RLE raster first; independent floating overlap oracle
// verifies the exact production RGB565 alpha-area downsample on top of a
// synthetic patterned card background. Black and white are legitimate
// opaque palette colors, not magic transparency values.
void newQueuePortraitPixels()
{
    namespace qc=queuecard;
    constexpr int sw=65,sh=47;
    constexpr u16 guard=0x7bef;
    TPalette16 palette;
    for(auto& c:palette.Palette) c=0;
    palette.Palette[10]=0x0000;palette.Palette[11]=0xffff;
    palette.Palette[12]=0xf800;palette.Palette[13]=0x07e0;palette.Palette[14]=0x001f;
    std::vector<u8> source(sw*sh);
    for(int y=0;y<sh;++y) for(int x=0;x<sw;++x) {
        if((x+y)%5==0 || x<3 || y<3 || x>=sw-2 || y>=sh-2) continue;
        source[y*sw+x]=static_cast<u8>(10+(x*7+y*11)%5);
    }
    CSpriteFrame sprite("queuefixture.def",sw,sh,source.data(),source.size());
    sprite.Encode(eEncodeGeneralRLE);
    Bitmap16Bit black(sw,sh),white(sw,sh);
    black.FillRect(0,0,sw,sh,0);white.FillRect(0,0,sw,sh,0xffff);
    sprite.DrawInterface(0,0,sw,sh,black.GetMap(),0,0,sw,sh,black.GetPitch(),palette,false);
    sprite.DrawInterface(0,0,sw,sh,white.GetMap(),0,0,sw,sh,white.GetPitch(),palette,false);
    for(int y=0;y<sh;++y) for(int x=0;x<sw;++x) {
        const bool opaque=*black.GetMap(x,y)==*white.GetMap(x,y);
        check(opaque==(source[y*sw+x]!=0),"actual RLE native transparency distinguished even for opaque black/white");
        if(opaque) check(*black.GetMap(x,y)==palette.Palette[source[y*sw+x]],"native palette resolved accurately");
    }
    auto background=[](int x,int y)->u16 { return ((x+y)%2)?0x4a45:0x5aa6; };
    for(bool extended:{false,true}) {
        const auto cards=qc::cards(extended,extended?14:6,0);
        const auto card=cards.card(0),portrait=cards.portrait(0),number=cards.countBox(0,true),flag=cards.flagBox(0);
        const auto fitted=qc::fit({0,0,sw,sh},portrait);
        Bitmap16Bit board(800,664);
        board.FillRect(0,0,800,664,guard);
        for(int y=card.y;y<card.y+card.height;++y) for(int x=card.x;x<card.x+card.width;++x)
            *board.GetMap(x,y)=background(x,y);
        qc::scaleCoverage(sw,sh,fitted,[&](int x,int y){
            check(x>=0&&x<sw&&y>=0&&y<sh,"scale never reads outside actual native frame");
            return qc::Pixel{*black.GetMap(x,y),*black.GetMap(x,y)==*white.GetMap(x,y)};
        },[&](int x,int y){ return *board.GetMap(x,y); },[&](int x,int y,u16 pixel){
            check(fitted.contains(x,y)&&portrait.contains(x,y)&&!number.contains(x,y)&&!flag.contains(x,y),
                  "actual resized portrait never overwrites independent quantity/flag");
            *board.GetMap(x,y)=pixel;
        });
        int painted=0;
        for(int y=0;y<664;++y) for(int x=0;x<800;++x) {
            const u16 actual=*board.GetMap(x,y);
            if(!fitted.contains(x,y)) {
                check(actual==(card.contains(x,y)?background(x,y):guard),"board, adjacent cards, count and flag pixels unchanged");
                continue;
            }
            const double L=double(x-fitted.x)*sw/fitted.width,R=double(x-fitted.x+1)*sw/fitted.width;
            const double T=double(y-fitted.y)*sh/fitted.height,B=double(y-fitted.y+1)*sh/fitted.height;
            double rr=0,gg=0,bb=0;
            for(int sy=int(std::floor(T));sy<int(std::ceil(B));++sy)
                for(int sx=int(std::floor(L));sx<int(std::ceil(R));++sx) {
                    if(sx<0||sx>=sw||sy<0||sy>=sh) continue;
                    const double wgt=std::max(0.0,std::min(R,double(sx+1))-std::max(L,double(sx))) *
                        std::max(0.0,std::min(B,double(sy+1))-std::max(T,double(sy)));
                    const u8 p=source[sy*sw+sx];
                    const u16 col=p?palette.Palette[p]:background(x,y);
                    rr+=(col>>11)*wgt;gg+=((col>>5)&63)*wgt;bb+=(col&31)*wgt;
                }
            const double area=(R-L)*(B-T);
            const u16 expected=static_cast<u16>((int(std::floor(rr/area+0.500000001))<<11)|
                (int(std::floor(gg/area+0.500000001))<<5)|int(std::floor(bb/area+0.500000001)));
            check(actual==expected,"native sprite RGB565 area and transparency match independent oracle");
            if(actual!=background(x,y)) ++painted;
        }
        check(painted>0,"scaled actual sprite has visible non-background pixels in both layouts");
    }
}

// Optional diagnostic images of the synthetic fixture exactly at production
// layout coordinates. Not retail screenshots. Use the native pixel/skin/font
// renderers, and invented shape/texture inputs to make collisions obvious.
void combatDiagnostic()
{
    const char* folder=std::getenv("HOMM3_TEST_RENDER_DIR");
    if(!folder||!*folder) return;
    namespace qc=queuecard;
    namespace c=combatoptionslayout;
    auto save=[&](const char* name,Bitmap16Bit& image,int x,int y,int width,int height) {
        std::string path=std::string(folder)+"/"+name;
        FILE* file=std::fopen(path.c_str(),"wb");
        if(!file) {check(false,"diagnostic output file opens");return;}
        std::fprintf(file,"P6\n%d %d\n255\n",width,height);
        for(int row=y;row<y+height;++row) for(int col=x;col<x+width;++col) {
            const u16 p=*image.GetMap(col,row);
            const u8 rgb[3]={static_cast<u8>((p>>11)*255/31),static_cast<u8>(((p>>5)&63)*255/63),static_cast<u8>((p&31)*255/31)};
            std::fwrite(rgb,1,3,file);
        }
        std::fclose(file);
    };
    // Simple, invented 3x5 glyph patterns rendered by the actual font engine.
    // Uppercase letters and numbers only; no proprietary font data.
    constexpr const char* glyphs[]={
        "111101101101111","010110010010111","111001111100111","111001111001111","101101111001001",
        "111100111001111","111100111101111","111001010010010","111101111101111","111101111001111",
        "010101111101101","110101110101110","111100100100111","110101101101110","111100110100111",
        "111100110100100","111100101101111","101101111101101","111010010010111","001001001101111",
        "101101110101101","100100100100111","101111111101101","101111111111101","111101101101111",
        "111101111100100","111101101111001","110101110101101","111100111001111","111010010010010",
        "101101101101111","101101101101010","101101111111101","101101010101101","101101010010010","111001010100111"};
    font::TFontSpec spec{};spec.height=7;
    std::vector<u8> glyphData(256*5*7,0);
    for(int ch=32;ch<127;++ch) {
        spec.abc[ch].abcB=5;spec.abc[ch].abcC=1;spec.Offset[ch]=ch*35;
        int index=ch>='0'&&ch<='9'?ch-'0':ch>='A'&&ch<='Z'?10+ch-'A':-1;
        if(index<0) continue;
        for(int y=0;y<5;++y) for(int x=0;x<3;++x)
            if(glyphs[index][y*3+x]=='1') glyphData[ch*35+(y+1)*5+x+1]=255;
    }
    font diagnostic("fixture.fnt",spec,glyphData.size(),glyphData.data());
    TPalette16 fontPalette;for(auto& p:fontPalette.Palette)p=0xffdf;
    diagnostic.SetPalette(fontPalette);
    CharacterSet::select(NULL);font::UseSmaller(NULL,NULL);
    auto label=[&](Bitmap16Bit& image,qc::Rect r,const char* text) {
        diagnostic.DrawBoundedString(text,&image,r.x,r.y,r.width,r.height,font::WHITE,
            font::CENTER_JUSTIFIED|font::VERT_CENTER_JUSTIFIED);
    };
    TPalette16 palette;
    for(int i=0;i<256;++i) palette.Palette[i]=static_cast<u16>(0x2900+i*3);
    palette.Palette[10]=0x4a45;palette.Palette[11]=0x5aa6;palette.Palette[12]=0xbdf0;palette.Palette[13]=0x2104;
    palette.Palette[14]=0xef18;palette.Palette[15]=0xf800;palette.Palette[16]=0x07e0;palette.Palette[17]=0x001f;
    // A generic native-size indexed fixture skin with explicit bevel pixels.
    std::vector<u8> skinPixels(108*16,10);
    for(int y=0;y<16;++y) for(int x=0;x<108;++x) {
        if(x<2||y<2||x>=106||y>=14) skinPixels[y*108+x]=12;
        else if((x+y)%3==0) skinPixels[y*108+x]=11;
    }
    Bitmap816 skin("cardfixture.pcx",108,16,skinPixels.data(),palette,skinPixels.size());
    auto box=[&](Bitmap16Bit& image,qc::Rect r,const char* text) {
        drawFittedNativeBitmap(&skin,&image,{r.x,r.y,r.width,r.height},3,3);
        label(image,r,text);
    };
    for(bool extended:{false,true}) {
        const auto layout=qc::layout(extended);const int H=extended?664:600;
        Bitmap16Bit battle(800,H);battle.FillRect(0,0,800,H,0x2104);
        battle.FillRect(0,540,800,16,0x6328); // board sentinel strip, never altered by bar
        drawFittedNativeBitmap(&skin,&battle,{layout.bar.x,layout.bar.y,layout.bar.width,layout.bar.height},3,3);
        box(battle,layout.surrender,"S");box(battle,layout.retreat,"R");box(battle,layout.options,"O");
        box(battle,layout.autoCombat,"A");box(battle,layout.cast,"C");box(battle,layout.wait,"W");box(battle,layout.defend,"D");
        box(battle,layout.logUp,"U");box(battle,layout.logDown,"D");
        if(extended) {box(battle,layout.log,"SYNTHETIC SEPARATE COMBAT LOG");box(battle,layout.queueUp,"U");box(battle,layout.queueDown,"D");}
        const auto cards=qc::cards(extended,extended?14:6,0);
        for(int i=0;i<cards.count;++i) {
            const auto r=cards.card(i);
            drawFittedNativeBitmap(&skin,&battle,{r.x,r.y,r.width,r.height},3,3);
            if(i==0) battle.FrameRect(r.x,r.y,r.width,r.height,0xffe0);
            if(extended&&i==7) {label(battle,r,"R 2");continue;}
            const auto pane=cards.portrait(i),flag=cards.flagBox(i),count=cards.countBox(i,true);
            const auto fitted=qc::fit({0,0,65,47},pane);
            // Invented colored polygon-like silhouette on transparent canvas.
            std::vector<u8> raw(65*47,0);
            for(int y=3;y<44;++y) for(int x=3;x<62;++x)
                if(std::abs(x-32)<(43-y)/2+5 || (y>20&&y<29)) raw[y*65+x]=static_cast<u8>(15+(i%3));
            CSpriteFrame sp("shape.def",65,47,raw.data(),raw.size());sp.Encode(eEncodeGeneralRLE);
            Bitmap16Bit a(65,47),b(65,47);a.FillRect(0,0,65,47,0);b.FillRect(0,0,65,47,0xffff);
            sp.DrawInterface(0,0,65,47,a.GetMap(),0,0,65,47,a.GetPitch(),palette,false);
            sp.DrawInterface(0,0,65,47,b.GetMap(),0,0,65,47,b.GetPitch(),palette,false);
            qc::scaleCoverage(65,47,fitted,[&](int x,int y){return qc::Pixel{*a.GetMap(x,y),*a.GetMap(x,y)==*b.GetMap(x,y)};},
                [&](int x,int y){return *battle.GetMap(x,y);},[&](int x,int y,u16 p){*battle.GetMap(x,y)=p;});
            battle.FillRect(flag.x+1,flag.y+1,std::max(1,flag.width-2),std::max(1,flag.height-2),palette.Palette[15+i%3]);
            char text[16];std::snprintf(text,sizeof(text),"%d",i==4?9999:23+i*3);
            // This synthetic font has a 6px advance; mirror the production
            // flag-drop fit concept when 4 digits exceed the flagged pane.
            const bool flagFits=diagnostic.LongestLineWidth(text)<=count.width;
            if(!flagFits) drawFittedNativeBitmap(&skin,&battle,{flag.x,flag.y,flag.width,flag.height},1,1);
            label(battle,cards.countBox(i,flagFits),text);
        }
        save(extended?"queue-664-synthetic.ppm":"queue-600-synthetic.ppm",battle,0,540,800,H-540);
    }
    Bitmap16Bit options(c::width,c::height);options.FillRect(0,0,c::width,c::height,0x4a45);
    options.FrameRect(0,0,c::width,c::height,0xbdf0);options.FrameRect(3,3,c::width-6,c::height-6,0xbdf0);
    for(const auto& panel:c::panels)
        drawFittedNativeBitmap(&skin,&options,{panel.target.x,panel.target.y,panel.target.width,panel.target.height},3,3);
    label(options,{c::title.x,c::title.y,c::title.width,c::title.height},"SYNTHETIC COMBAT OPTIONS GEOMETRY");
    const char* left[]={"GRID","MOVE SHADOW","CURSOR SHADOW","QUEUE","SPELL ANIMATION"};
    const char* right[]={"CREATURES","SPELLS","CATAPULT","BALLISTA","FIRST AID"};
    auto rcast=[](c::Rect r){return qc::Rect{r.x,r.y,r.width,r.height};};
    for(int i=0;i<5;++i) {box(options,rcast(c::leftCheck(i)),"X");label(options,rcast(c::leftLabel(i)),left[i]);
        box(options,rcast(c::autoCheck(i)),"X");label(options,rcast(c::autoLabel(i)),right[i]);}
    label(options,rcast(c::autoHeader),"AUTO COMBAT");label(options,rcast(c::creatureHeader),"CREATURE INFO");
    for(int i=0;i<2;++i) {box(options,rcast(c::infoCheck(i)),"X");label(options,rcast(c::infoLabel(i)),i?"SPELLS":"ALL STATS");}
    label(options,rcast(c::animationHeading),"ANIMATION SPEED");label(options,rcast(c::musicHeading),"MUSIC VOLUME");label(options,rcast(c::effectsHeading),"EFFECTS VOLUME");
    for(int i=0;i<3;++i) {char n[4];std::snprintf(n,sizeof(n),"%d",i+1);box(options,rcast(c::animationSpeed(i)),n);}
    for(bool music:{false,true}) for(int i=0;i<10;++i) {const auto a=c::volume(music,i);options.FrameRect(a.x,a.y,a.width,a.height,0xbdf0);}
    box(options,rcast(c::graphics),"GRAPHICS");box(options,rcast(c::reset),"RESET");
    const char* buttons[]={"LOAD","RESTART","MAIN MENU","RETURN"};
    for(int i=0;i<c::actionCount;++i) box(options,rcast(c::action(i)),buttons[i]);
    save("combat-options-synthetic.ppm",options,0,0,c::width,c::height);
}

// Regression for the missing V5 headings: the actual font::drawLines
// vertical-center logic draws zero pixels when a 22px font is put in a
// 19px slot. These are synthetic metrics, not claims about retail .fnt.
// The V7 section slots are 24px; use the actual localized English labels,
// and the same metric-based fallback gate as the fitted controls.
void graphicsHeadingFonts()
{
    CharacterSet::select(NULL);
    font::UseSmaller(NULL,NULL);
    const auto makeSpec=[](int h) {
        font::TFontSpec spec={};
        spec.height=static_cast<u8>(h);
        for (i32 ch=32;ch<127;++ch) spec.abc[ch].abcB=6;
        return spec;
    };
    std::vector<u8> mediumPixels(6*22,0xff),bigPixels(6*28,0xff),smallPixels(6*16,0xff),
                    nativeButtonPixels(6*21,0xff);
    font medium("testmed.fnt",makeSpec(22),mediumPixels.size(),mediumPixels.data());
    font big("testbig.fnt",makeSpec(28),bigPixels.size(),bigPixels.data());
    font small("testsmall.fnt",makeSpec(16),smallPixels.size(),smallPixels.data());
    font nativeButton("testbutton.fnt",makeSpec(21),nativeButtonPixels.size(),nativeButtonPixels.data());
    TPalette16 palette;
    for (auto& pixel:palette.Palette) pixel=0xffe0;
    medium.SetPalette(palette);
    big.SetPalette(palette);
    small.SetPalette(palette);
    nativeButton.SetPalette(palette);
    constexpr u16 sentinel=0x1234;
    constexpr int canvasW=450,canvasH=256;
    Bitmap16Bit canvas(canvasW,canvasH);
    const auto draw=[&](font& type,const char* text,nativeskin::Rect r) {
        canvas.FillRect(0,0,canvasW,canvasH,sentinel);
        type.DrawBoundedString(text,&canvas,r.x,r.y,r.width,r.height,font::HEADING,
            font::CENTER_JUSTIFIED|font::VERT_CENTER_JUSTIFIED);
        int changed=0;
        bool outside=false;
        for (int y=0;y<canvasH;++y) for (int x=0;x<canvasW;++x)
            if (*canvas.GetMap(x,y)!=sentinel) {
                ++changed;
                outside=outside || x<r.x || y<r.y || x>=r.x+r.width || y>=r.y+r.height;
            }
        check(!outside,"actual font raster stays within its heading");
        return changed;
    };
    const char* widthText=language::English("graphics.width.title");
    check(draw(medium,widthText,{24,50,400,19})==0,
          "reproduce missing V5 heading with synthetic 22px font in 19px slot");
    constexpr graphicsoptions::Rect headers[]={graphicsoptions::widthHeader,graphicsoptions::filterHeader};
    const char* labels[]={widthText,language::English("graphics.scaling.title")};
    for (size_t i=0;i<2;++i) {
        const auto r=headers[i];
        const nativeskin::Rect rect={r.x,r.y,r.width,r.height};
        check(nativeskin::fitsCaption(medium.LongestLineWidth(labels[i]),medium.fs.height,rect),
              "new 24px slot accepts measured 22px font");
        check(draw(medium,labels[i],rect)>0,"new section heading actually rasterizes visible gold pixels");
    }
    const auto title=graphicsoptions::title;
    const nativeskin::Rect titleRect={title.x,title.y,title.width,title.height};
    const char* titleText=language::English("graphics.title");
    check(!nativeskin::fitsCaption(big.LongestLineWidth(titleText),big.fs.height,titleRect) &&
           nativeskin::fitsCaption(medium.LongestLineWidth(titleText),medium.fs.height,titleRect),
           "oversized title font falls back to medium even if text fits horizontally");
    check(draw(medium,titleText,titleRect)>0,"fallback title actually rasterizes");
    const auto button=graphicsoptions::mainButton;
    const auto caption=nativeskin::captionRect({button.x,button.y-100,button.width,button.height},false,5,2);
    const char* buttonText=language::English("graphics.menu_button");
    check(!nativeskin::fitsCaption(medium.LongestLineWidth(buttonText),medium.fs.height,caption) &&
           nativeskin::fitsCaption(small.LongestLineWidth(buttonText),small.fs.height,caption),
           "short main button uses measured small fallback if medium is too tall");
    check(draw(small,buttonText,caption)>0,"fallback button caption actually rasterizes");
    check(nativeskin::fitsCaption(nativeButton.LongestLineWidth(buttonText),nativeButton.fs.height,caption),
          "taller 25px main button retains a measured 21px native caption");
    check(draw(nativeButton,buttonText,caption)>0,"21px native caption actually rasterizes");
}

void entry(std::vector<std::string>& originals, std::vector<std::string>& translations,
           const char* code, const char* english, const char* text)
{
    originals.push_back(*code ? std::string(code) + '\4' + english : std::string());
    translations.push_back(text);
}

bool loadCatalog(const std::vector<std::string>& originals,
                 const std::vector<std::string>& translations,
                 language::MessageCatalog& catalog, std::string& problem)
{
    u32 count = originals.size();
    g_file.clear();
    dword(0x950412de);
    dword(0);
    dword(count);
    dword(28);
    dword(28 + 8 * count);
    dword(0);
    dword(0);
    u32 offset = 28 + 16 * count;
    std::string pool;
    for (const auto* table : { &originals, &translations }) {
        for (const std::string& text : *table) {
            dword(text.size());
            dword(offset + pool.size());
            pool += text;
            pool += '\0';
        }
    }
    g_file += pool;
    FILE* file = written();
    bool loaded = catalog.load(file, problem);
    fclose(file);
    return loaded;
}

void messages()
{
    check(strcmp(language::Tr("combat.luck.always"), "%s are always lucky") == 0, "English");
    std::vector<std::string> originals;
    std::vector<std::string> translations;
    entry(originals, translations, "", "", "Language: xx\n");
    entry(originals, translations, "combat.luck.always", "%s are always lucky", "lucky %s");
    static language::MessageCatalog catalog;
    std::string problem;
    check(loadCatalog(originals, translations, catalog, problem) && problem.empty(), "a catalog");
    language::SelectMessages(&catalog);
    check(strcmp(language::Tr("combat.luck.always"), "lucky %s") == 0, "a translation");
    check(strcmp(language::English("combat.luck.always"), "%s are always lucky") == 0,
          "the English text beside it");
    language::SelectMessages(NULL);
    language::MessageCatalog stale;
    entry(originals, translations, "kingdom.golems", "Golem", "x");
    check(!loadCatalog(originals, translations, stale, problem)
              && problem.find("kingdom.golems") != std::string::npos,
          "a catalog for another English text is refused");

    char buffer[128];
    language::FormatText(buffer, "Level %d %s", 7, "Knight");
    check(strcmp(buffer, "Level 7 Knight") == 0, "arguments in the game's order");
    language::FormatText(buffer, "%2$s %1$02d 100%%", 7, "Knight");
    check(strcmp(buffer, "Knight 07 100%") == 0, "numbered arguments");
    language::FormatText(buffer, "%3$s: %1$s", "a", 5, "c");
    check(strcmp(buffer, "c: a") == 0, "an argument left out");
}

}

i32 main()
{
    characters();
    codePages();
    foreignLetters();
    lines();
    sizes();
    messages();
    nativeSkinPixels();
    oldCombatRenderingFailure();
    newCombatPanelPixels();
    newQueuePortraitPixels();
    combatDiagnostic();
    graphicsHeadingFonts();
    CharacterSet::select(NULL);
    if (!g_failures)
        printf("text: all checks passed\n");
    return g_failures ? 1 : 0;
}
