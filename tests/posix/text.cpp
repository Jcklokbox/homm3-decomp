// The text layer without game data: characters of a double-byte code
// page, line breaking, the messages' catalog and numbered arguments.
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

#include "bitmap16.h"
#include "bitmap816.h"
#include "cspriteframe.h"
#include "Game/graphicsoptions.h"
#include "Game/nativeskin.h"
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
    graphicsHeadingFonts();
    CharacterSet::select(NULL);
    if (!g_failures)
        printf("text: all checks passed\n");
    return g_failures ? 1 : 0;
}
