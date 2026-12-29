#include "PixelArt.h"
#include "Fsr1Shaders.h"

#include <SDL3/SDL.h>
// SDL also supplies these declarations; no GL development headers or
// direct graphics library linkage are required.
#ifndef SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#define SDL_USE_BUILTIN_OPENGL_DEFINITIONS
#endif
#include <SDL3/SDL_opengles2.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <limits>
#include <vector>

namespace platform::window {

namespace {

bool flush(::SDL_Renderer* renderer) { return ::SDL_FlushRenderer(renderer); }

bool outputSize(::SDL_Renderer* renderer, i32& width, i32& height)
{
    return ::SDL_GetRenderOutputSize(renderer, &width, &height);
}

bool drawsWith(::SDL_Renderer* renderer, const char* name)
{
    const char* const found = ::SDL_GetRendererName(renderer);
    return found && std::strcmp(found, name) == 0;
}

// The functions of OpenGL ES that are used here, by SDL_GL_GetProcAddress, so
// that a program without it still links.
#define HOMM3_GL_FUNCTIONS(X) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLDISABLEPROC, glDisable) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays) \
    X(PFNGLENABLEPROC, glEnable) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) \
    X(PFNGLGETERRORPROC, glGetError) \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLGETVERTEXATTRIBIVPROC, glGetVertexAttribiv) \
    X(PFNGLISENABLEDPROC, glIsEnabled) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) \
    X(PFNGLSCISSORPROC, glScissor) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLVIEWPORTPROC, glViewport)

struct Gl {
#define HOMM3_GL_MEMBER(type, name) type name = nullptr;
    HOMM3_GL_FUNCTIONS(HOMM3_GL_MEMBER)
#undef HOMM3_GL_MEMBER

    bool find()
    {
        bool found = true;
#define HOMM3_GL_FIND(type, name) \
        name = reinterpret_cast<type>(::SDL_GL_GetProcAddress(#name)); \
        found = found && name;
        HOMM3_GL_FUNCTIONS(HOMM3_GL_FIND)
#undef HOMM3_GL_FIND
        return found;
    }
};

const char* const kVertex = R"(
attribute vec2 corner;
uniform vec2 shown;
varying highp vec2 place;
void main()
{
    place = vec2(corner.x, 1.0 - corner.y) * shown;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}
)";

// A pixel keeps its color but for its last half, which blends into the next
// one, as when every pixel is doubled and the result scaled:
//
//     pixel      |       a       |       b       |
//     doubled    |   a   |   a   |   b   |   b   |
//     blends         a   a   a>>>b   b   b   b>>>
//
// The texture's own blending does the mixing: it goes from a's middle to b's.
const char* const kFragment = R"(
precision highp float;
uniform sampler2D picture;
uniform vec2 size;
varying highp vec2 place;
void main()
{
    vec2 from = place - 0.25;
    vec2 pixel = floor(from);
    vec2 blend = clamp((from - pixel) * 2.0 - 1.0, 0.0, 1.0);
    gl_FragColor = vec4(texture2D(picture, (pixel + 0.5 + blend) / size).rgb, 1.0);
}
)";

// Cached RCAS is already at the physical output size; its row zero is
// the bottom of the framebuffer, unlike RGB565 source uploads.
const char* const kCopy = R"(
precision highp float;
uniform highp sampler2D picture;
uniform vec2 size;
varying highp vec2 place;
void main()
{
    vec2 uv = place / size;
    gl_FragColor = texture2D(picture, vec2(uv.x, 1.0-uv.y));
}
)";

struct Dirty {
    i32 left = 0, top = 0, right = 0, bottom = 0;
    bool empty() const { return left >= right || top >= bottom; }
    i32 width() const { return right - left; }
    i32 height() const { return bottom - top; }

    void add(Dirty other)
    {
        if (other.empty())
            return;
        if (empty()) {
            *this = other;
            return;
        }
        left = std::min(left, other.left);
        top = std::min(top, other.top);
        right = std::max(right, other.right);
        bottom = std::max(bottom, other.bottom);
    }

    Dirty expanded(i32 n, i32 w, i32 h) const
    {
        return {std::max(0,left-n), std::max(0,top-n),
                std::min(w,right+n), std::min(h,bottom+n)};
    }

    Dirty scaled(i32 w, i32 h, i32 sourceW, i32 sourceH) const
    {
        return {static_cast<i32>(static_cast<i64>(left)*w/sourceW),
                static_cast<i32>(static_cast<i64>(top)*h/sourceH),
                static_cast<i32>((static_cast<i64>(right)*w+sourceW-1)/sourceW),
                static_cast<i32>((static_cast<i64>(bottom)*h+sourceH-1)/sourceH)};
    }
};

const GLuint kCorner = 0;
// SDL's renderer uses the first four and leaves some enabled.
const GLuint kAttributes = 4;

}

struct PixelArt {
    struct Program {
        GLuint id = 0;
        GLint shown = -1;
        GLint size = -1;
    };

    Gl gl;
    ::SDL_Renderer* renderer = nullptr;
    i32 width = 0;
    i32 height = 0;
    PictureFilter filter = PictureFilter::PixelArt;
    Program program;
    Program easu;
    Program rcas;
    Program copy;
    GLuint texture = 0;
    GLuint corners = 0;
    GLuint fbo = 0;
    GLuint intermediate = 0;
    GLuint resolvedFbo = 0;
    GLuint resolved = 0;
    bool cacheValid = false;
    i32 lastFiltered = -1;
    GLint sourceSampling = GL_LINEAR;
    Dirty dirty;
    std::vector<u16> previous;
    std::vector<u16> packed;
    i32 intermediateWidth = 0;
    i32 intermediateHeight = 0;
    GLint maxTextureSize = 0;

    ~PixelArt()
    {
        if (fbo)
            gl.glDeleteFramebuffers(1, &fbo);
        if (resolvedFbo)
            gl.glDeleteFramebuffers(1, &resolvedFbo);
        if (intermediate)
            gl.glDeleteTextures(1, &intermediate);
        if (resolved)
            gl.glDeleteTextures(1, &resolved);
        if (texture)
            gl.glDeleteTextures(1, &texture);
        if (corners)
            gl.glDeleteBuffers(1, &corners);
        for (GLuint id : {program.id, easu.id, rcas.id, copy.id})
            if (id)
                gl.glDeleteProgram(id);
    }

    bool checkError(const char* where)
    {
        GLenum error = gl.glGetError();
        if (error == GL_NO_ERROR)
            return true;
        SDL_SetError("%s: OpenGL ES error 0x%x", where, static_cast<unsigned>(error));
        return false;
    }

    GLuint compile(GLenum kind, const char* source)
    {
        const GLuint shader = gl.glCreateShader(kind);
        if (!shader)
            return 0;
        gl.glShaderSource(shader, 1, &source, nullptr);
        gl.glCompileShader(shader);
        GLint compiled = GL_FALSE;
        gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
        if (compiled == GL_TRUE)
            return shader;
        char log[1024] = {};
        gl.glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        SDL_SetError("Pixel shader compilation: %s", log);
        gl.glDeleteShader(shader);
        return 0;
    }

    bool link(Program& result, const char* fragment)
    {
        const GLuint vertex = compile(GL_VERTEX_SHADER, kVertex);
        if (!vertex)
            return false;
        const GLuint pixel = compile(GL_FRAGMENT_SHADER, fragment);
        if (!pixel) {
            gl.glDeleteShader(vertex);
            return false;
        }
        result.id = gl.glCreateProgram();
        if (!result.id) {
            gl.glDeleteShader(vertex);
            gl.glDeleteShader(pixel);
            return false;
        }
        gl.glAttachShader(result.id, vertex);
        gl.glAttachShader(result.id, pixel);
        gl.glDeleteShader(vertex);
        gl.glDeleteShader(pixel);
        gl.glBindAttribLocation(result.id, kCorner, "corner");
        gl.glLinkProgram(result.id);
        GLint linked = GL_FALSE;
        gl.glGetProgramiv(result.id, GL_LINK_STATUS, &linked);
        if (linked != GL_TRUE) {
            char log[1024] = {};
            gl.glGetProgramInfoLog(result.id, sizeof(log), nullptr, log);
            SDL_SetError("Pixel shader link: %s", log);
            return false;
        }
        result.shown = gl.glGetUniformLocation(result.id, "shown");
        result.size = gl.glGetUniformLocation(result.id, "size");
        gl.glUseProgram(result.id);
        gl.glUniform1i(gl.glGetUniformLocation(result.id, "picture"), 0);
        return true;
    }

    void prepareTexture(GLuint name, GLint sampling)
    {
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, name);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sampling);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, sampling);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    bool make()
    {
        while (gl.glGetError() != GL_NO_ERROR) {}
        gl.glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
        if (width <= 0 || height <= 0 || width > maxTextureSize || height > maxTextureSize) {
            SDL_SetError("Game picture exceeds OpenGL ES maximum texture size");
            return false;
        }
        if (!link(program, kFragment)
            || (filter == PictureFilter::Fsr && (!link(easu, fsr1::kEasu) || !link(rcas, fsr1::kRcas)
                || !link(copy, kCopy))))
            return false;

        const float square[] = { 0, 0, 1, 0, 0, 1, 1, 1 };
        gl.glGenBuffers(1, &corners);
        gl.glBindBuffer(GL_ARRAY_BUFFER, corners);
        gl.glBufferData(GL_ARRAY_BUFFER, sizeof(square), square, GL_STATIC_DRAW);
        gl.glBindBuffer(GL_ARRAY_BUFFER, 0);

        gl.glGenTextures(1, &texture);
        prepareTexture(texture, GL_LINEAR);
        gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB,
                        GL_UNSIGNED_SHORT_5_6_5, nullptr);
        if (filter == PictureFilter::Fsr) {
            gl.glGenFramebuffers(1, &fbo);
            gl.glGenTextures(1, &intermediate);
            prepareTexture(intermediate, GL_NEAREST);
            gl.glGenFramebuffers(1, &resolvedFbo);
            gl.glGenTextures(1, &resolved);
            prepareTexture(resolved, GL_NEAREST);
        }
        return checkError("allocating pixel filter");
    }

    bool resizeFsr(i32 w, i32 h, GLuint windowTarget)
    {
        if (w == intermediateWidth && h == intermediateHeight)
            return true;
        if (w > maxTextureSize || h > maxTextureSize) {
            SDL_SetError("FSR output exceeds OpenGL ES maximum texture size");
            return false;
        }
        cacheValid = false;
        const auto allocate = [&](GLuint name, GLuint target) {
            gl.glActiveTexture(GL_TEXTURE0);
            gl.glBindTexture(GL_TEXTURE_2D, name);
            gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, target);
            gl.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, name, 0);
            GLenum status = gl.glCheckFramebufferStatus(GL_FRAMEBUFFER);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, windowTarget);
            if (status != GL_FRAMEBUFFER_COMPLETE) {
                SDL_SetError("FSR framebuffer incomplete: 0x%x", static_cast<unsigned>(status));
                return false;
            }
            return checkError("allocating FSR framebuffer");
        };
        if (!allocate(intermediate, fbo) || !allocate(resolved, resolvedFbo))
            return false;
        intermediateWidth = w;
        intermediateHeight = h;
        return true;
    }

    // Track actual pixels rather than trusting an invalidation count:
    // software pointer, focus overlays and direct surface writes all use
    // the same final RGB565 picture. Row memcmp skips the unchanged bulk.
    Dirty changed(const u16* pixels) const
    {
        Dirty result;
        if (previous.empty())
            return {0,0,width,height};
        for (i32 y = 0; y < height; ++y) {
            const u16* current = pixels + static_cast<size_t>(y)*width;
            const u16* old = previous.data() + static_cast<size_t>(y)*width;
            if (std::memcmp(current,old,static_cast<size_t>(width)*sizeof(u16)) == 0)
                continue;
            i32 left = 0, right = width;
            while (left < width && current[left] == old[left])
                ++left;
            while (right > left && current[right-1] == old[right-1])
                --right;
            result.add({left,y,right,y+1});
            if (result.left == 0 && result.top == 0
                && result.right == width && result.bottom == height)
                break;
        }
        return result;
    }

    void sampleSource(GLint sampling)
    {
        if (sourceSampling == sampling)
            return;
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, texture);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sampling);
        gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, sampling);
        sourceSampling = sampling;
    }

    void scissor(Dirty area, i32 w, i32 h)
    {
        if (area.left == 0 && area.top == 0 && area.right == w && area.bottom == h) {
            gl.glDisable(GL_SCISSOR_TEST);
            return;
        }
        gl.glEnable(GL_SCISSOR_TEST);
        gl.glScissor(area.left, h-area.bottom, area.width(), area.height());
    }

    void quad(const Program& pass, GLuint picture, i32 textureWidth, i32 textureHeight,
              float shownW, float shownH)
    {
        gl.glUseProgram(pass.id);
        gl.glUniform2f(pass.size, static_cast<float>(textureWidth), static_cast<float>(textureHeight));
        gl.glUniform2f(pass.shown, shownW, shownH);
        gl.glActiveTexture(GL_TEXTURE0);
        gl.glBindTexture(GL_TEXTURE_2D, picture);
        for (GLuint attribute = 0; attribute < kAttributes; ++attribute)
            gl.glDisableVertexAttribArray(attribute);
        gl.glBindBuffer(GL_ARRAY_BUFFER, corners);
        gl.glEnableVertexAttribArray(kCorner);
        gl.glVertexAttribPointer(kCorner, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        gl.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        gl.glDisableVertexAttribArray(kCorner);
        gl.glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
};

PixelArt* makePixelArt(::SDL_Renderer* renderer, i32 width, i32 height, PictureFilter filter)
{
    if (!drawsWith(renderer, "opengles2")) {
        SDL_SetError("Pixel shaders need the SDL OpenGL ES 2 renderer");
        return nullptr;
    }
    if (!flush(renderer))
        return nullptr;
    auto art = std::make_unique<PixelArt>();
    if (!art->gl.find()) {
        SDL_SetError("OpenGL ES 2 shader entry points are missing");
        return nullptr;
    }
    art->renderer = renderer;
    art->width = width;
    art->height = height;
    art->filter = filter;
    return art->make() ? art.release() : nullptr;
}

void destroyPixelArt(PixelArt* art)
{
    delete art;
}

bool updatePixelArt(PixelArt& art, const void* pixels)
{
    const auto* source = static_cast<const u16*>(pixels);
    const bool incremental = art.filter == PictureFilter::Fsr;
    Dirty change = incremental ? art.changed(source) : Dirty{0,0,art.width,art.height};
    if (change.empty())
        return true;
    if (!flush(art.renderer))
        return false;
    const Gl& gl = art.gl;
    gl.glActiveTexture(GL_TEXTURE0);
    gl.glBindTexture(GL_TEXTURE_2D, art.texture);
    // SDL's GLES2 renderer uses alignment 1 for its own tightly packed
    // texture uploads and assumes that state stays set. RGB565 is packed
    // too, including the odd-width dirty rectangles, so keep its alignment.
    gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    // GLES2 has no required GL_UNPACK_ROW_LENGTH. Pack only changed rows
    // for a small cursor/animation update; use the contiguous full picture
    // once the changed rectangle covers most of the image.
    const u16* upload = source;
    Dirty region = change;
    if (incremental && static_cast<i64>(change.width())*change.height()
        < static_cast<i64>(art.width)*art.height/2) {
        art.packed.resize(static_cast<size_t>(change.width())*change.height());
        for (i32 y = 0; y < change.height(); ++y)
            std::memcpy(art.packed.data()+static_cast<size_t>(y)*change.width(),
                        source+static_cast<size_t>(change.top+y)*art.width+change.left,
                        static_cast<size_t>(change.width())*sizeof(u16));
        upload = art.packed.data();
    } else {
        region = {0,0,art.width,art.height};
    }
    gl.glTexSubImage2D(GL_TEXTURE_2D, 0, region.left, region.top, region.width(), region.height(),
                       GL_RGB, GL_UNSIGNED_SHORT_5_6_5, upload);
    if (!art.checkError("uploading game picture"))
        return false;
    if (incremental) {
        // The latest uploaded source is always copied in full; a future
        // update can occur before draw, so keep the union of pending changes.
        const size_t count = static_cast<size_t>(art.width)*art.height;
        art.previous.resize(count);
        std::memcpy(art.previous.data(), source, count*sizeof(u16));
        art.dirty.add(change);
    }
    return true;
}

i32 lastFsrFilteredPixels(const PixelArt& art)
{
    return art.lastFiltered;
}

bool drawPixelArt(PixelArt& art)
{
    art.lastFiltered = -1;
    i32 windowWidth;
    i32 windowHeight;
    // What SDL was told to draw comes first.
    if (!flush(art.renderer) || !outputSize(art.renderer, windowWidth, windowHeight))
        return false;
    if (windowWidth <= 0 || windowHeight <= 0)
        return true;
    const float scale = std::min(static_cast<float>(windowWidth) / static_cast<float>(art.width),
                                 static_cast<float>(windowHeight) / static_cast<float>(art.height));
    // Preserve the existing pixel-art sizing. FSR uses SDL's own logical
    // presentation rectangle below, including odd/fractional black bars.
    const float kRounding = 0.01f;
    i32 w = static_cast<i32>(static_cast<float>(art.width) * scale + kRounding);
    i32 h = static_cast<i32>(static_cast<float>(art.height) * scale + kRounding);
    i32 left = (windowWidth - w) / 2;
    i32 bottom = (windowHeight - h) / 2;
    float shownW = static_cast<float>(w) / scale;
    float shownH = static_cast<float>(h) / scale;
    if (art.filter == PictureFilter::Fsr) {
        SDL_FRect rect;
        if (!SDL_GetRenderLogicalPresentationRect(art.renderer, &rect))
            return false;
        if (rect.w <= 0 || rect.h <= 0)
            return true;
        // SDL itself rounds the logical presentation offset down to an
        // integer pixel viewport, and the presentation width/height are
        // integral. Match SDL's native texture drawing, including an odd
        // one-pixel asymmetry in the letterbox.
        left = static_cast<i32>(std::floor(rect.x));
        const i32 top = static_cast<i32>(std::floor(rect.y));
        w = static_cast<i32>(rect.w);
        h = static_cast<i32>(rect.h);
        bottom = windowHeight - top - h;
        shownW = static_cast<float>(art.width);
        shownH = static_cast<float>(art.height);
    }
    if (w <= 0 || h <= 0)
        return true;

    const Gl& gl = art.gl;
    GLint framebuffer = 0;
    GLint previousViewport[4] = {};
    gl.glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
    gl.glGetIntegerv(GL_VIEWPORT, previousViewport);
    const bool fsr = art.filter == PictureFilter::Fsr && scale > 1.0f && w >= art.width && h >= art.height;
    // Resize outside the actual draws, making sure that even a failed FBO
    // allocation restores SDL's target so the caller can draw a fallback.
    if (fsr && !art.resizeFsr(w, h, static_cast<GLuint>(framebuffer)))
        return false;

    // SDL's GLES renderer enables its position/color arrays at creation,
    // not at each draw. SDL_FlushRenderer invalidates the cached program,
    // texture and texcoord state but cannot restore those permanent arrays.
    // Our quad disables competing arrays. Preserve their enable bits once
    // for the entire raw frame, including all FSR passes.
    GLint enabled[kAttributes] = {};
    for (GLuint attribute = 0; attribute < kAttributes; ++attribute)
        gl.glGetVertexAttribiv(attribute, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled[attribute]);

    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_SCISSOR_TEST);
    const GLboolean dither = gl.glIsEnabled(GL_DITHER);
    if (fsr) {
        art.lastFiltered = 0;
        gl.glDisable(GL_DITHER);
        // The two cached framebuffers keep previous pixels outside the
        // affected area. EASU takes source taps from [-1,+2] around floor
        // of source center, so a 2-native-pixel halo on each side covers
        // its full support. RCAS adds a one-output-pixel halo. Scissor
        // only, never change the pass viewport: sampling stays identical
        // to a full-frame FSR reconstruction.
        if (!art.cacheValid || !art.dirty.empty()) {
            Dirty easuArea = art.cacheValid
                ? art.dirty.expanded(2,art.width,art.height).scaled(w,h,art.width,art.height)
                : Dirty{0,0,w,h};
            Dirty rcasArea = easuArea.expanded(1,w,h);
            art.lastFiltered = static_cast<i32>(std::min<i64>(
                static_cast<i64>(rcasArea.width())*rcasArea.height(),
                std::numeric_limits<i32>::max()));
            art.sampleSource(GL_NEAREST);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, art.fbo);
            gl.glViewport(0, 0, w, h);
            art.scissor(easuArea,w,h);
            art.quad(art.easu, art.texture, art.width, art.height, shownW, shownH);
            gl.glBindFramebuffer(GL_FRAMEBUFFER, art.resolvedFbo);
            art.scissor(rcasArea,w,h);
            art.quad(art.rcas, art.intermediate, w, h, static_cast<float>(w), static_cast<float>(h));
            art.cacheValid = true;
            art.dirty = {};
        }
        gl.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
        gl.glDisable(GL_SCISSOR_TEST);
        gl.glViewport(left, bottom, w, h);
        art.quad(art.copy, art.resolved, w, h, static_cast<float>(w), static_cast<float>(h));
    } else {
        // FSR is an upsampler; keep native/downscaled frames on the old
        // pixel-art path rather than sharpening one-to-one or smaller.
        art.sampleSource(GL_LINEAR);
        gl.glViewport(left, bottom, w, h);
        art.quad(art.program, art.texture, art.width, art.height, shownW, shownH);
    }
    // quad() leaves all four arrays disabled. Restore only those that
    // were enabled on entry; SDL sets its own attribute pointers next.
    for (GLuint attribute = 0; attribute < kAttributes; ++attribute)
        if (enabled[attribute])
            gl.glEnableVertexAttribArray(attribute);
    if (dither)
        gl.glEnable(GL_DITHER);
    gl.glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
    // SDL_FlushRenderer invalidates its cached GLES2 state before returning
    // control to us. Invalidate again after drawing so a fallback can safely
    // issue normal SDL rendering commands immediately.
    const bool ok = art.checkError("drawing pixel filter");
    return flush(art.renderer) && ok;
}

}
