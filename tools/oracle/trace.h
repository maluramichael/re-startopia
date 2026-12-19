// The Direct3D 7 calls of one frame as text: how the original lights and draws its world. Part of hook.cpp, which
// gives logf, original and hook_slot.
#pragma once

FILE* g_trace = nullptr;
D3DLIGHT7 g_light[512];
bool g_light_on[512], g_light_set[512];

void trace_light(DWORD i) {
    const D3DLIGHT7& l = g_light[i];
    fprintf(g_trace,
            "light %lu %s type %d diffuse %g %g %g specular %g %g %g ambient %g %g %g pos %g %g %g dir %g %g %g range "
            "%g falloff %g att %g %g %g theta %g phi %g\n",
            i, g_light_on[i] ? "on" : "off", static_cast<int>(l.dltType), l.dcvDiffuse.r, l.dcvDiffuse.g,
            l.dcvDiffuse.b, l.dcvSpecular.r, l.dcvSpecular.g, l.dcvSpecular.b, l.dcvAmbient.r, l.dcvAmbient.g,
            l.dcvAmbient.b, l.dvPosition.x, l.dvPosition.y, l.dvPosition.z, l.dvDirection.x, l.dvDirection.y,
            l.dvDirection.z, l.dvRange, l.dvFalloff, l.dvAttenuation0, l.dvAttenuation1, l.dvAttenuation2, l.dvTheta,
            l.dvPhi);
}

// One frame from a Flip to the next.
void trace_frame() {
    if (g_trace) {
        fclose(g_trace);
        g_trace = nullptr;
        InterlockedExchange(&g->trace_done, g->trace_request);
    } else if (g->trace_request != g->trace_done) {
        g_trace = fopen(g->trace_path, "w");
        for (DWORD i = 0; g_trace && i < 512; ++i)
            if (g_light_set[i]) trace_light(i);
    }
}

void trace_matrix(IDirect3DDevice7* d, D3DTRANSFORMSTATETYPE which, const char* name) {
    D3DMATRIX m = {};
    d->GetTransform(which, &m);
    fprintf(g_trace, "  %s %g %g %g %g | %g %g %g %g | %g %g %g %g | %g %g %g %g\n", name, m._11, m._12, m._13, m._14,
            m._21, m._22, m._23, m._24, m._31, m._32, m._33, m._34, m._41, m._42, m._43, m._44);
}

// Each texture of the frame once, as <trace>.<address>.raw: the surface's bytes, to be matched with the game's files.
void trace_texture(IDirectDrawSurface7* texture) {
    char path[300];
    snprintf(path, sizeof(path), "%s.%p.raw", g->trace_path, static_cast<void*>(texture));
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
    DDSURFACEDESC2 desc = {};
    desc.dwSize = sizeof(desc);
    if (FAILED(texture->Lock(nullptr, &desc, DDLOCK_READONLY | DDLOCK_WAIT, nullptr))) return;
    if (FILE* f = fopen(path, "wb")) {
        const DWORD four = desc.ddpfPixelFormat.dwFourCC;
        // A compressed surface reports its whole size, any other one the bytes of a row.
        const size_t size = desc.ddpfPixelFormat.dwFlags & DDPF_FOURCC
                                ? desc.dwLinearSize
                                : static_cast<size_t>(desc.lPitch) * desc.dwHeight;
        fprintf(f, "%lu %lu %lu %lu\n", desc.dwWidth, desc.dwHeight, four, desc.ddpfPixelFormat.dwRGBBitCount);
        fwrite(desc.lpSurface, 1, size, f);
        fclose(f);
    }
    texture->Unlock(nullptr);
}

// vertices may be null (strided or locked away); count is the number of vertices.
void trace_draw(IDirect3DDevice7* d, const char* call, DWORD type, DWORD fvf, const void* vertices, DWORD count) {
    if (!g_trace) return;
    static const DWORD states[] = {137, 139, 141, 145, 147, 148, 29, 27, 19, 20, 28, 34, 35, 36, 37, 140};
    DWORD value = 0;
    fprintf(g_trace, "draw %s type %lu fvf 0x%lx count %lu states", call, type, fvf, count);
    for (const DWORD s : states) {
        d->GetRenderState(static_cast<D3DRENDERSTATETYPE>(s), &value);
        fprintf(g_trace, " %lu=0x%lx", s, value);
    }
    for (int s = 1; s <= 4; ++s) {  // colour operation and its two arguments of stage 0
        d->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(s), &value);
        fprintf(g_trace, " t%d=%lu", s, value);
    }
    for (int s = 16; s <= 21; ++s) {  // filters, LOD bias, smallest level and anisotropy
        d->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(s), &value);
        fprintf(g_trace, " t%d=%lu", s, value);
    }
    D3DMATERIAL7 m = {};
    d->GetMaterial(&m);
    fprintf(g_trace, "\n  material diffuse %g %g %g %g ambient %g %g %g emissive %g %g %g\n", m.diffuse.r,
            m.diffuse.g, m.diffuse.b, m.diffuse.a, m.ambient.r, m.ambient.g, m.ambient.b, m.emissive.r, m.emissive.g,
            m.emissive.b);
    IDirectDrawSurface7* texture = nullptr;
    d->GetTexture(0, &texture);
    if (texture) {
        DDSURFACEDESC2 desc = {};
        desc.dwSize = sizeof(desc);
        texture->GetSurfaceDesc(&desc);
        fprintf(g_trace, "  texture %p %lux%lu mips %lu\n", static_cast<void*>(texture), desc.dwWidth, desc.dwHeight,
                desc.dwMipMapCount);
        trace_texture(texture);
        texture->Release();
    }
    trace_matrix(d, D3DTRANSFORMSTATE_WORLD, "world");
    trace_matrix(d, D3DTRANSFORMSTATE_VIEW, "view");
    if (!vertices) return;
    // Position, then normal, reserved, diffuse, specular and texture coordinates as the format says.
    const size_t position = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW ? 16 : 12;
    const size_t normal = fvf & D3DFVF_NORMAL ? 12 : 0, reserved = fvf & D3DFVF_RESERVED1 ? 4 : 0;
    const size_t diffuse = fvf & D3DFVF_DIFFUSE ? 4 : 0, specular = fvf & D3DFVF_SPECULAR ? 4 : 0;
    const size_t stride = position + normal + reserved + diffuse + specular + ((fvf >> 8) & 15) * 8;
    const BYTE* p = static_cast<const BYTE*>(vertices);
    for (DWORD i = 0; i < count; ++i, p += stride) {
        const float* f = reinterpret_cast<const float*>(p);
        fprintf(g_trace, "  v %g %g %g", f[0], f[1], f[2]);
        if (normal) {
            const float* n = reinterpret_cast<const float*>(p + position);
            fprintf(g_trace, " n %g %g %g", n[0], n[1], n[2]);
        }
        if (diffuse) fprintf(g_trace, " c %08lx", *reinterpret_cast<const DWORD*>(p + position + normal + reserved));
        if (fvf >> 8 & 15) {  // the first pair of texture coordinates
            const float* t = reinterpret_cast<const float*>(p + position + normal + reserved + diffuse + specular);
            fprintf(g_trace, " t %g %g", t[0], t[1]);
        }
        fprintf(g_trace, "\n");
    }
}

HRESULT WINAPI dev_SetLight(IDirect3DDevice7* self, DWORD i, LPD3DLIGHT7 light) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, DWORD, LPD3DLIGHT7);
    if (i < 512 && light) {
        g_light[i] = *light;
        g_light_set[i] = true;
        if (g_trace) trace_light(i);
    }
    return reinterpret_cast<F>(original(self, 18))(self, i, light);
}
HRESULT WINAPI dev_LightEnable(IDirect3DDevice7* self, DWORD i, BOOL on) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, DWORD, BOOL);
    if (i < 512) g_light_on[i] = on != FALSE;
    if (g_trace) fprintf(g_trace, "enable %lu %d\n", i, on);
    return reinterpret_cast<F>(original(self, 44))(self, i, on);
}
HRESULT WINAPI dev_DrawPrimitive(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, DWORD fvf, LPVOID v, DWORD n, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, DWORD);
    trace_draw(self, "plain", t, fvf, v, n);
    return reinterpret_cast<F>(original(self, 25))(self, t, fvf, v, n, flags);
}
HRESULT WINAPI dev_DrawIndexedPrimitive(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, DWORD fvf, LPVOID v, DWORD n,
                                        LPWORD ix, DWORD ni, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, DWORD, LPVOID, DWORD, LPWORD, DWORD, DWORD);
    trace_draw(self, "indexed", t, fvf, v, n);
    return reinterpret_cast<F>(original(self, 26))(self, t, fvf, v, n, ix, ni, flags);
}
HRESULT WINAPI dev_DrawPrimitiveStrided(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, DWORD fvf,
                                        LPD3DDRAWPRIMITIVESTRIDEDDATA v, DWORD n, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD, DWORD);
    trace_draw(self, "strided", t, fvf, nullptr, n);
    return reinterpret_cast<F>(original(self, 29))(self, t, fvf, v, n, flags);
}
HRESULT WINAPI dev_DrawIndexedPrimitiveStrided(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, DWORD fvf,
                                               LPD3DDRAWPRIMITIVESTRIDEDDATA v, DWORD n, LPWORD ix, DWORD ni,
                                               DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, DWORD, LPD3DDRAWPRIMITIVESTRIDEDDATA, DWORD,
                                LPWORD, DWORD, DWORD);
    trace_draw(self, "indexed-strided", t, fvf, nullptr, n);
    return reinterpret_cast<F>(original(self, 30))(self, t, fvf, v, n, ix, ni, flags);
}
void trace_buffer(IDirect3DDevice7* self, const char* call, DWORD type, IDirect3DVertexBuffer7* vb, DWORD start,
                  DWORD count) {
    if (!g_trace || !vb) return;
    D3DVERTEXBUFFERDESC desc = {};
    desc.dwSize = sizeof(desc);
    vb->GetVertexBufferDesc(&desc);
    void* data = nullptr;
    DWORD size = 0;
    const bool locked = SUCCEEDED(vb->Lock(DDLOCK_READONLY | DDLOCK_WAIT, &data, &size));
    const size_t stride = desc.dwNumVertices ? size / desc.dwNumVertices : 0;
    trace_draw(self, call, type, desc.dwFVF, locked ? static_cast<BYTE*>(data) + start * stride : nullptr, count);
    if (locked) vb->Unlock();
}
HRESULT WINAPI dev_DrawPrimitiveVB(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, LPDIRECT3DVERTEXBUFFER7 vb, DWORD start,
                                   DWORD n, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, DWORD);
    trace_buffer(self, "buffer", t, vb, start, n);
    return reinterpret_cast<F>(original(self, 31))(self, t, vb, start, n, flags);
}
HRESULT WINAPI dev_DrawIndexedPrimitiveVB(IDirect3DDevice7* self, D3DPRIMITIVETYPE t, LPDIRECT3DVERTEXBUFFER7 vb,
                                          DWORD start, DWORD n, LPWORD ix, DWORD ni, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirect3DDevice7*, D3DPRIMITIVETYPE, LPDIRECT3DVERTEXBUFFER7, DWORD, DWORD, LPWORD,
                                DWORD, DWORD);
    trace_buffer(self, "indexed-buffer", t, vb, start, n);
    return reinterpret_cast<F>(original(self, 32))(self, t, vb, start, n, ix, ni, flags);
}

HRESULT WINAPI d3d_CreateDevice(IDirect3D7* self, REFCLSID kind, LPDIRECTDRAWSURFACE7 target, LPDIRECT3DDEVICE7* out) {
    typedef HRESULT(WINAPI * F)(IDirect3D7*, REFCLSID, LPDIRECTDRAWSURFACE7, LPDIRECT3DDEVICE7*);
    const HRESULT hr = reinterpret_cast<F>(original(self, 4))(self, kind, target, out);
    logf("CreateDevice hr=0x%08lx", hr);
    if (SUCCEEDED(hr) && out && *out) {
        hook_slot(*out, 18, dev_SetLight);
        hook_slot(*out, 25, dev_DrawPrimitive);
        hook_slot(*out, 26, dev_DrawIndexedPrimitive);
        hook_slot(*out, 29, dev_DrawPrimitiveStrided);
        hook_slot(*out, 30, dev_DrawIndexedPrimitiveStrided);
        hook_slot(*out, 31, dev_DrawPrimitiveVB);
        hook_slot(*out, 32, dev_DrawIndexedPrimitiveVB);
        hook_slot(*out, 44, dev_LightEnable);
    }
    return hr;
}

HRESULT WINAPI dd_QueryInterface(IUnknown* self, REFIID iid, void** out) {
    typedef HRESULT(WINAPI * F)(IUnknown*, REFIID, void**);
    const HRESULT hr = reinterpret_cast<F>(original(self, 0))(self, iid, out);
    if (SUCCEEDED(hr) && out && *out && IsEqualGUID(iid, IID_IDirect3D7)) hook_slot(*out, 4, d3d_CreateDevice);
    return hr;
}
