// d3d9.dll is loaded at run time, so the program also starts without DirectX 9.
#include <windows.h>

#include <d3d9.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <vector>

#include "gfx/renderer.h"

namespace startopia {
namespace {

template <class T>
void release(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

class D3d9Renderer : public Renderer {
public:
    explicit D3d9Renderer(Window& window) : window_(window), hwnd_(window.hwnd()) {}
    D3d9Renderer(const D3d9Renderer&) = delete;
    D3d9Renderer& operator=(const D3d9Renderer&) = delete;

    ~D3d9Renderer() override {
        release(texture_);
        release(overlay_texture_);
        for (IDirect3DTexture9*& layer : layers_) release(layer);
        for (auto& entry : textures_) release(entry.second);
        release(device_);
        release(d3d_);
        if (dll_) FreeLibrary(dll_);
    }

    bool init(std::string* why) {
        dll_ = LoadLibraryA("d3d9.dll");
        using CreateFn = IDirect3D9*(WINAPI*)(UINT);
        const auto create = dll_ ? reinterpret_cast<CreateFn>(GetProcAddress(dll_, "Direct3DCreate9")) : nullptr;
        if (create) d3d_ = create(D3D_SDK_VERSION);
        if (!d3d_) return fail(why, "d3d9.dll or Direct3DCreate9 missing");
        fill_present_parameters();
        // 24 bit of depth where the card has it.
        for (const D3DFORMAT depth : {D3DFMT_D24X8, D3DFMT_D16}) {
            pp_.AutoDepthStencilFormat = depth;
            for (const DWORD processing : {D3DCREATE_HARDWARE_VERTEXPROCESSING, D3DCREATE_SOFTWARE_VERTEXPROCESSING}) {
                D3DPRESENT_PARAMETERS pp = pp_;
                if (SUCCEEDED(d3d_->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd_,
                                                 processing | D3DCREATE_FPU_PRESERVE, &pp, &device_)))
                    return true;
            }
        }
        return fail(why, "no Direct3D 9 HAL device");
    }

    const char* name() const override { return "d3d9"; }

    bool draw(const Image& tex, const re::ViewRect& dst, Image* shot) override {
        if (!ready() || !upload(texture_, tex)) return false;
        device_->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF000000, 1.0f, 0);
        if (FAILED(device_->BeginScene())) return false;
        set_states();
        device_->SetTexture(0, texture_);
        draw_quad(tex.w, tex.h, dst);
        device_->EndScene();
        if (shot && !read_back(*shot)) return false;
        return present();
    }

    bool draw_frame(const Frame& frame, Image* shot) override {
        if (!ready()) return false;
        device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000, 1.0f, 0);
        if (FAILED(device_->BeginScene())) return false;
        set_scene_states();
        std::vector<SceneVertex> batch;
        const Image* bound = nullptr;
        bool blending = false, deep = false, ok = true;
        const auto flush = [&] {
            if (!bound || batch.empty()) return;
            IDirect3DTexture9* texture = scene_texture(*bound);
            ok = ok && texture;
            device_->SetTexture(0, texture);
            device_->DrawPrimitiveUP(D3DPT_TRIANGLELIST, static_cast<UINT>(batch.size() / 3), batch.data(),
                                     sizeof(SceneVertex));
            batch.clear();
        };
        for (const Triangle& t : frame.triangles) {
            // 16-bit index limits of old cards: a draw call stays below 64k vertices.
            if (t.texture != bound || t.blend != blending || t.deep != deep || batch.size() > 60000) flush();
            bound = t.texture;
            if (t.blend != blending || t.deep != deep) set_blending(blending = t.blend, deep = t.deep);
            for (const RasterVertex& v : t.v) {
                const auto channel = [](float f) { return static_cast<int>(f < 1 ? f * 255 + 0.5f : 255.0f); };
                batch.push_back(
                    {frame.x + v.x * frame.scale - 0.5f, frame.y + v.y * frame.scale - 0.5f, 1 - kNear * v.q, v.q,
                     D3DCOLOR_XRGB(channel(v.light[0]), channel(v.light[1]), channel(v.light[2])), v.u, v.v});
            }
        }
        flush();
        if (!frame.layers.empty()) {
            // Over everything, texel by texel, by the picture's alpha; what has none is left out.
            set_states();
            device_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
            device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            device_->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
            device_->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
            device_->SetRenderState(D3DRS_ALPHAREF, 1);
            device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
            device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
            // Uploaded every time: a layer's picture changes at will. Few and small, so this costs little.
            if (layers_.size() < frame.layers.size()) layers_.resize(frame.layers.size());
            for (size_t i = 0; i < frame.layers.size(); ++i) {
                const Layer& layer = frame.layers[i];
                if (!upload(layers_[i], *layer.image, D3DFMT_A8R8G8B8)) {
                    ok = false;
                    continue;
                }
                device_->SetTexture(0, layers_[i]);
                draw_quad(layer.image->w, layer.image->h, layer.dst);
            }
        }
        device_->EndScene();
        if (!ok) return false;
        if (shot && !read_back(*shot)) return false;
        return present();
    }

    void forget_textures() override {
        for (auto& entry : textures_) release(entry.second);
        textures_.clear();
    }

private:
    // Already projected, like the software rasteriser gets it.
    struct SceneVertex {
        float x, y, z, rhw;
        D3DCOLOR color;
        float u, v;
    };

    // Shows the back buffer, the performance display over it: after read_back, so that no shot has it.
    bool present() {
        const re::perf::Image* over =
            next_overlay(static_cast<int>(pp_.BackBufferWidth), static_cast<int>(pp_.BackBufferHeight));
        if (over && SUCCEEDED(device_->BeginScene())) {
            draw_overlay(*over);
            device_->EndScene();
        }
        return SUCCEEDED(device_->Present(nullptr, nullptr, nullptr, nullptr));
    }

    // Without its texture the game goes on without the display.
    void draw_overlay(const re::perf::Image& over) {
        if (!overlay_texture_ || overlay_revision_ != over.revision) {
            Image picture(over.width, over.height);
            std::copy(over.pixels, over.pixels + picture.px.size(), picture.px.begin());
            if (!upload(overlay_texture_, picture, D3DFMT_A8R8G8B8)) return;
            overlay_revision_ = over.revision;
        }
        set_states();
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);  // straight alpha
        device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device_->SetTexture(0, overlay_texture_);
        draw_quad(over.width, over.height, {over.x, over.y, over.width * over.scale, over.height * over.scale});
    }

    static bool fail(std::string* why, const char* text) {
        if (why) *why = text;
        return false;
    }

    void fill_present_parameters() {
        RECT rc = {};
        GetClientRect(hwnd_, &rc);
        const D3DFORMAT depth = pp_.AutoDepthStencilFormat;
        pp_ = {};
        pp_.AutoDepthStencilFormat = depth;
        pp_.Windowed = TRUE;
        pp_.SwapEffect = D3DSWAPEFFECT_DISCARD;
        pp_.BackBufferFormat = D3DFMT_UNKNOWN;  // like the desktop (16 bit is common on XP)
        pp_.BackBufferWidth = rc.right > 0 ? rc.right : 1;
        pp_.BackBufferHeight = rc.bottom > 0 ? rc.bottom : 1;
        pp_.hDeviceWindow = hwnd_;
        pp_.EnableAutoDepthStencil = TRUE;
    }

    // Follows the client size and recovers a lost device. Managed textures survive Reset.
    bool ready() {
        RECT rc = {};
        GetClientRect(hwnd_, &rc);
        if (rc.right <= 0 || rc.bottom <= 0) return false;
        const HRESULT state = device_->TestCooperativeLevel();
        if (state != D3D_OK && state != D3DERR_DEVICENOTRESET) return false;
        if (state == D3D_OK && pp_.BackBufferWidth == static_cast<UINT>(rc.right) &&
            pp_.BackBufferHeight == static_cast<UINT>(rc.bottom))
            return true;
        fill_present_parameters();
        D3DPRESENT_PARAMETERS pp = pp_;
        return SUCCEEDED(device_->Reset(&pp));
    }

    bool upload(IDirect3DTexture9*& texture, const Image& tex, D3DFORMAT format = D3DFMT_X8R8G8B8) {
        D3DSURFACE_DESC desc = {};
        if (texture && (FAILED(texture->GetLevelDesc(0, &desc)) || desc.Width != static_cast<UINT>(tex.w) ||
                        desc.Height != static_cast<UINT>(tex.h)))
            release(texture);
        if (!texture && FAILED(device_->CreateTexture(tex.w, tex.h, 1, 0, format, D3DPOOL_MANAGED, &texture, nullptr)))
            return false;
        return fill(texture, tex);
    }

    // The bound texture, of width x height texels, into dst: a pre-transformed quad, shifted by half a pixel so that
    // pixel centres sample like blit_nearest.
    void draw_quad(int width, int height, const re::ViewRect& dst) {
        struct Quad {
            float x, y, z, rhw, u, v;
        };
        const float x0 = dst.x - 0.5f, y0 = dst.y - 0.5f, x1 = x0 + dst.w, y1 = y0 + dst.h;
        // At fractional scales pixel centres can fall exactly on a texel border. blit_nearest then takes the upper
        // texel; the GPU gets the same by a nudge of 1/256 texel.
        const float u = 1.0f / (256.0f * width), v = 1.0f / (256.0f * height);
        const Quad quad[4] = {
            {x0, y0, 0, 1, u, v}, {x1, y0, 0, 1, 1 + u, v}, {x0, y1, 0, 1, u, 1 + v}, {x1, y1, 0, 1, 1 + u, 1 + v}};
        device_->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        device_->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Quad));
    }

    void set_states() {
        device_->SetRenderState(D3DRS_LIGHTING, FALSE);
        device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device_->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        device_->SetRenderState(D3DRS_DITHERENABLE, FALSE);
        device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        device_->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }

    // Triangle::blend: colour over what is there, no depth written unless asked for, no texel left out.
    void set_blending(bool on, bool depth = false) {
        device_->SetRenderState(D3DRS_ALPHABLENDENABLE, on);
        device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device_->SetRenderState(D3DRS_ZWRITEENABLE, !on || depth);
        device_->SetRenderState(D3DRS_ALPHATESTENABLE, !on);
    }

    void set_scene_states() {
        set_states();
        device_->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
        set_blending(false);
        device_->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        device_->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
        device_->SetRenderState(D3DRS_ALPHAREF, 128);
        device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device_->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
        device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device_->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
        DWORD bias = 0;  // the state takes the float's bits
        std::memcpy(&bias, &kMipBias, sizeof(bias));
        device_->SetSamplerState(0, D3DSAMP_MIPMAPLODBIAS, bias);
        device_->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    }

    // Uploaded once, keyed by the address of the picture: a scene keeps its textures while it is drawn
    // (forget_textures when it goes).
    IDirect3DTexture9* scene_texture(const Image& image) {
        IDirect3DTexture9*& texture = textures_[&image];
        if (texture) return texture;
        const auto levels = static_cast<UINT>(1 + image.smaller.size());
        if (FAILED(device_->CreateTexture(image.w, image.h, levels, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture,
                                          nullptr)))
            return nullptr;
        bool ok = fill(texture, image, 0);
        for (UINT level = 1; ok && level < levels; ++level) ok = fill(texture, image.smaller[level - 1], level);
        if (!ok) release(texture);
        return texture;
    }

    static bool fill(IDirect3DTexture9* texture, const Image& image, UINT level = 0) {
        D3DLOCKED_RECT locked = {};
        if (FAILED(texture->LockRect(level, &locked, nullptr, 0))) return false;
        for (int y = 0; y < image.h; ++y)
            std::memcpy(static_cast<char*>(locked.pBits) + y * locked.Pitch,
                        image.px.data() + static_cast<size_t>(y) * image.w, static_cast<size_t>(image.w) * 4);
        texture->UnlockRect(level);
        return true;
    }

    bool read_back(Image& out) {
        IDirect3DSurface9* target = nullptr;
        IDirect3DSurface9* copy = nullptr;
        D3DSURFACE_DESC desc = {};
        bool ok = SUCCEEDED(device_->GetRenderTarget(0, &target)) && SUCCEEDED(target->GetDesc(&desc)) &&
                  SUCCEEDED(device_->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
                                                                 D3DPOOL_SYSTEMMEM, &copy, nullptr)) &&
                  SUCCEEDED(device_->GetRenderTargetData(target, copy));
        const bool wide = desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8;
        D3DLOCKED_RECT locked = {};
        ok = ok && (wide || desc.Format == D3DFMT_R5G6B5) &&
             SUCCEEDED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY));
        if (ok) {
            out = Image(static_cast<int>(desc.Width), static_cast<int>(desc.Height));
            for (int y = 0; y < out.h; ++y) {
                const char* row = static_cast<const char*>(locked.pBits) + y * locked.Pitch;
                for (int x = 0; x < out.w; ++x) {
                    uint32_t c = 0;
                    if (wide) {
                        std::memcpy(&c, row + x * 4, 4);
                    } else {
                        uint16_t s = 0;
                        std::memcpy(&s, row + x * 2, 2);
                        c = (s & 0xF800u) << 8 | (s & 0x07E0u) << 5 | (s & 0x001Fu) << 3;
                    }
                    out.at(x, y) = c | 0xFF000000u;
                }
            }
            copy->UnlockRect();
        }
        release(copy);
        release(target);
        return ok;
    }

    Window& window() const override { return window_; }

    Window& window_;
    HWND hwnd_;
    HMODULE dll_ = nullptr;
    IDirect3D9* d3d_ = nullptr;
    IDirect3DDevice9* device_ = nullptr;
    IDirect3DTexture9* texture_ = nullptr;
    IDirect3DTexture9* overlay_texture_ = nullptr;
    uint32_t overlay_revision_ = 0;  // of what the texture holds
    std::map<const Image*, IDirect3DTexture9*> textures_;
    std::vector<IDirect3DTexture9*> layers_;  // by place in Frame::layers
    D3DPRESENT_PARAMETERS pp_ = {};
};

}  // namespace

std::unique_ptr<Renderer> make_card_renderer(Window& window, std::string* why) {
    auto renderer = std::make_unique<D3d9Renderer>(window);
    if (!renderer->init(why)) return nullptr;
    return renderer;
}

}  // namespace startopia
