// OpenGL 3.3, the graphics card outside Windows. Every frame goes into a framebuffer object of the window's size that
// is copied into the window, so a picture can be read back without a visible one.
#include <algorithm>
#include <cstddef>
#include <deque>
#include <map>
#include <stdexcept>
#include <vector>

#include <re/gl/api.h>
#include <re/gl/frame.h>
#include <re/gl/program.h>
#include <re/gl/stream_buffer.h>
#include <re/sdl/window.h>

#include "gfx/gl_shader.h"
#include "gfx/renderer.h"

namespace startopia {
namespace {

using namespace re::gl;

// Already projected, like the software rasteriser gets it.
struct SceneVertex {
    float x, y, z, q;
    float u, v;
    float light[3];
};

// Triangles one after another with the same texture and blending.
struct Batch {
    const Image* texture;
    bool blend, deep;
    GLint first;
    GLsizei count;
};

const void* offset(size_t bytes) {
    return reinterpret_cast<const void*>(bytes);  // NOLINT(performance-no-int-to-ptr): how OpenGL takes it
}

class Texture {
public:
    explicit Texture(const Api& gl) : gl_(gl) { gl_.glGenTextures(1, &id_); }
    ~Texture() { gl_.glDeleteTextures(1, &id_); }
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    void bind() const { gl_.glBindTexture(GL_TEXTURE_2D, id_); }
    // Read texel by texel.
    void fill_flat(int width, int height, const uint32_t* pixels) const {
        bind();
        set(GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        set(GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        fill(0, width, height, pixels);
    }
    // With its mip levels, filtered and repeating.
    void fill_scene(const Image& image) const {
        bind();
        set(GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
        set(GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        set(GL_TEXTURE_WRAP_S, GL_REPEAT);
        set(GL_TEXTURE_WRAP_T, GL_REPEAT);
        gl_.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, static_cast<GLint>(image.smaller.size()));
        fill(0, image.w, image.h, image.px.data());
        GLint level = 0;
        for (const Image& smaller : image.smaller) fill(++level, smaller.w, smaller.h, smaller.px.data());
    }

private:
    void set(GLenum what, GLenum value) const { gl_.glTexParameteri(GL_TEXTURE_2D, what, static_cast<GLint>(value)); }
    void fill(GLint level, int width, int height, const uint32_t* pixels) const {
        gl_.glTexImage2D(GL_TEXTURE_2D, level, static_cast<GLint>(GL_RGBA8), width, height, 0, GL_BGRA,
                         GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
    }

    const Api& gl_;
    GLuint id_ = 0;
};

class VertexArray {
public:
    explicit VertexArray(const Api& gl) : gl_(gl) { gl_.glGenVertexArrays(1, &id_); }
    ~VertexArray() { gl_.glDeleteVertexArrays(1, &id_); }
    VertexArray(const VertexArray&) = delete;
    VertexArray& operator=(const VertexArray&) = delete;
    void bind() const { gl_.glBindVertexArray(id_); }

private:
    const Api& gl_;
    GLuint id_ = 0;
};

class GlRenderer : public Renderer {
public:
    // context is current and lives as long as window.
    GlRenderer(Window& window, re::sdl::Window& context) : window_(window), context_(context) {
        scene_array_.bind();
        gl_.glBindBuffer(GL_ARRAY_BUFFER, vertices_.id());
        constexpr GLsizei kStride = sizeof(SceneVertex);
        gl_.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, kStride, offset(offsetof(SceneVertex, x)));
        gl_.glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, kStride, offset(offsetof(SceneVertex, u)));
        gl_.glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, kStride, offset(offsetof(SceneVertex, light)));
        for (GLuint i = 0; i < 3; ++i) gl_.glEnableVertexAttribArray(i);
        gl_.check("setting up the renderer");
    }
    GlRenderer(const GlRenderer&) = delete;
    GlRenderer& operator=(const GlRenderer&) = delete;
    ~GlRenderer() override { context_.make_current(); }  // the members delete what they have in it

    const char* name() const override { return "gl"; }

    bool draw(const Image& tex, const re::ViewRect& dst, Image* shot) override {
        if (!begin()) return false;
        start_flat(Cover::kOpaque);
        picture_.fill_flat(tex.w, tex.h, tex.px.data());
        draw_flat(dst);
        return finish(shot);
    }

    bool draw_frame(const Frame& frame, Image* shot) override {
        if (!begin()) return false;
        draw_scene(frame);
        draw_layers(frame.layers);
        return finish(shot);
    }

    void forget_textures() override {
        context_.make_current();
        textures_.clear();
    }

private:
    // false: minimised. Else the frame has the window's size and is black.
    bool begin() {
        const WindowSize size = window_.client_size();
        if (size.w <= 0 || size.h <= 0) return false;
        context_.make_current();
        target_.resize(size.w, size.h);
        target_.bind();
        gl_.glActiveTexture(GL_TEXTURE0);
        gl_.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl_.glDepthMask(GL_TRUE);
        gl_.glClearColor(0, 0, 0, 1);
        gl_.glClearDepth(1);
        gl_.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gl_.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);  // the picture stays opaque
        return true;
    }

    enum class Cover { kOpaque, kByAlpha };

    void start_flat(Cover cover) {
        flat_.use();
        gl_.glUniform2f(flat_.uniform("size"), static_cast<GLfloat>(target_.width()),
                        static_cast<GLfloat>(target_.height()));
        gl_.glUniform1i(flat_.uniform("opaque"), cover == Cover::kOpaque);
        no_array_.bind();
        gl_.glDisable(GL_DEPTH_TEST);
        cover == Cover::kOpaque ? gl_.glDisable(GL_BLEND) : gl_.glEnable(GL_BLEND);
    }

    // The bound texture into dst.
    void draw_flat(const re::ViewRect& dst) {
        if (dst.w <= 0 || dst.h <= 0) return;
        gl_.glUniform4i(flat_.uniform("rect"), dst.x, dst.y, dst.w, dst.h);
        gl_.glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    // The corners in window pixels, in the order they are drawn in.
    void collect(const Frame& frame) {
        corners_.clear();
        batches_.clear();
        // The near plane lies at depth 0; a little behind it, so that rounding cuts nothing off there.
        constexpr float kDepth = kNear * 0.9999f;
        for (const Triangle& t : frame.triangles) {
            if (batches_.empty() || t.texture != batches_.back().texture || t.blend != batches_.back().blend ||
                t.deep != batches_.back().deep)
                batches_.push_back({t.texture, t.blend, t.deep, static_cast<GLint>(corners_.size()), 0});
            batches_.back().count += 3;
            for (const RasterVertex& v : t.v)
                corners_.push_back({frame.x + v.x * frame.scale,
                                    frame.y + v.y * frame.scale,
                                    1 - kDepth * v.q,
                                    v.q,
                                    v.u,
                                    v.v,
                                    {v.light[0], v.light[1], v.light[2]}});
        }
    }

    void draw_scene(const Frame& frame) {
        collect(frame);
        if (batches_.empty()) return;
        const size_t at = vertices_.append(corners_.data(), corners_.size() * sizeof(SceneVertex), sizeof(SceneVertex));
        const auto first = static_cast<GLint>(at / sizeof(SceneVertex));
        scene_.use();
        gl_.glUniform2f(scene_.uniform("size"), static_cast<GLfloat>(target_.width()),
                        static_cast<GLfloat>(target_.height()));
        gl_.glUniform1f(scene_.uniform("mip_bias"), kMipBias);
        const GLint least_alpha = scene_.uniform("least_alpha");
        scene_array_.bind();
        gl_.glEnable(GL_DEPTH_TEST);
        gl_.glDepthFunc(GL_LEQUAL);
        gl_.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        for (const Batch& batch : batches_) {
            scene_texture(*batch.texture).bind();
            // Triangle::blend: colour over what is there, no depth written unless asked for, no texel left out.
            batch.blend ? gl_.glEnable(GL_BLEND) : gl_.glDisable(GL_BLEND);
            gl_.glDepthMask(!batch.blend || batch.deep ? GL_TRUE : GL_FALSE);
            gl_.glUniform1f(least_alpha, batch.blend ? 0.0f : 128.0f);
            gl_.glDrawArrays(GL_TRIANGLES, first + batch.first, batch.count);
        }
    }

    // Over everything, texel by texel, by the picture's alpha.
    void draw_layers(const std::vector<Layer>& layers) {
        start_flat(Cover::kByAlpha);
        gl_.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        while (layers_.size() < layers.size()) layers_.emplace_back(gl_);
        for (size_t i = 0; i < layers.size(); ++i) {
            // Uploaded every time: a layer's picture changes at will. Few and small, so this costs little.
            const Image& image = *layers[i].image;
            layers_[i].fill_flat(image.w, image.h, image.px.data());
            draw_flat(layers[i].dst);
        }
    }

    // Shows the frame, the performance display over it: after the shot, so that no shot has it.
    bool finish(Image* shot) {
        if (shot) {
            *shot = Image(target_.width(), target_.height());
            shot->px = target_.read();
            gl_.check("drawing a frame");
        }
        if (const re::perf::Image* over = next_overlay(target_.width(), target_.height())) draw_overlay(*over);
        target_.show(context_);
        if (context_.background()) gl_.glFlush();  // nothing is shown, which would send the frame to the card
        return true;
    }

    void draw_overlay(const re::perf::Image& over) {
        start_flat(Cover::kByAlpha);
        gl_.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);  // straight alpha
        overlay_.bind();
        if (overlay_revision_ != over.revision) {
            overlay_.fill_flat(over.width, over.height, over.pixels);
            overlay_revision_ = over.revision;
        }
        draw_flat({over.x, over.y, over.width * over.scale, over.height * over.scale});
    }

    // Uploaded once, keyed by the address of the picture: a scene keeps its textures while it is drawn
    // (forget_textures when it goes).
    const Texture& scene_texture(const Image& image) {
        const auto [entry, added] = textures_.try_emplace(&image, gl_);
        if (added) entry->second.fill_scene(image);
        return entry->second;
    }

    Window& window() const override { return window_; }

    Window& window_;
    re::sdl::Window& context_;
    const Api gl_;
    const Program flat_{gl_, "flat", kGlFlatVertex, kGlFlatPixel};
    const Program scene_{gl_, "scene", kGlSceneVertex, kGlScenePixel};
    re::gl::Frame target_{gl_, 1, 1};
    StreamBuffer vertices_{gl_, size_t{8} << 20};  // a few frames of the station; it grows
    const VertexArray scene_array_{gl_}, no_array_{gl_};
    std::map<const Image*, Texture> textures_;
    const Texture picture_{gl_}, overlay_{gl_};
    std::deque<Texture> layers_;     // by place in Frame::layers
    uint32_t overlay_revision_ = 0;  // of what the texture holds
    std::vector<SceneVertex> corners_;
    std::vector<Batch> batches_;
};

}  // namespace

std::unique_ptr<Renderer> make_card_renderer(Window& window, std::string* why) {
    re::sdl::Window* const context = window.open_gl(why);
    if (!context) return nullptr;
    try {
        context->make_current();
        return std::make_unique<GlRenderer>(window, *context);
    } catch (const std::exception& e) {
        if (why) *why = e.what();
        return nullptr;
    }
}

}  // namespace startopia
