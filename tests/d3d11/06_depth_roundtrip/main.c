/* D3D11 conformance with the game's own shaders (NARUTO STORM CONNECTIONS main-menu depth save/restore):
 * pack.dxbc reads D32 depth through an SRV and stores its raw bits as RGBA8; unpack.dxbc rebuilds the bits
 * and writes SV_Depth. Scene depth -> pack(A) -> clear depth -> unpack -> pack(B). Expected: A == B
 * byte for byte. Run with point and bilinear samplers (argv[1] = "point" | "linear"). Prints IZZ_RESULT. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef HRESULT (WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
#define W 256
#define H 128
static const char *SRC =
    "struct O { float4 pos : SV_Position; float2 uv : TEXCOORD0; float2 inv : TEXCOORD1; };\n"
    "O vs(uint id : SV_VertexID) { O o; float2 p = float2((id << 1) & 2, id & 2);\n"
    "  o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = p; o.inv = float2(1.0/256, 1.0/128); return o; }\n"
    "float4 vscene(uint id : SV_VertexID) : SV_Position { float2 p = float2((id << 1) & 2, id & 2);\n"
    "  float z = id == 0 ? 0.31 : (id == 1 ? 0.97 : 0.62); return float4(p * float2(2, -2) + float2(-1, 1), z, 1); }\n"
    "float4 pscene() : SV_Target { return 0; }\n"
    "float4 pone() : SV_Target { return 1; }\n";
static PFN_Compile C;
static ID3DBlob *comp(const char *e, const char *t) { ID3DBlob *b = 0, *er = 0; if (FAILED(C(SRC, strlen(SRC), "t", 0, 0, e, t, 0, 0, &b, &er))) { printf("compile %s: %s\n", e, er ? (char *)ID3D10Blob_GetBufferPointer(er) : ""); exit(1); } return b; }
static void *slurp(const char *p, long *n) { FILE *f = fopen(p, "rb"); if (!f) { printf("IZZ_RESULT depth_roundtrip FAIL open %s\n", p); exit(1); } fseek(f, 0, 2); *n = ftell(f); fseek(f, 0, 0); void *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static ID3D11Texture2D *tex(DXGI_FORMAT f, UINT bind) { D3D11_TEXTURE2D_DESC d = {W, H, 1, 1, f, {1, 0}, D3D11_USAGE_DEFAULT, bind, 0, 0}; ID3D11Texture2D *t; if (FAILED(ID3D11Device_CreateTexture2D(dev, &d, 0, &t))) { printf("IZZ_RESULT depth_roundtrip FAIL tex %d\n", f); exit(1); } return t; }
static ID3D11RenderTargetView *rtv(ID3D11Texture2D *t) { ID3D11RenderTargetView *v; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)t, 0, &v); return v; }
static ID3D11ShaderResourceView *srv(ID3D11Texture2D *t) { ID3D11ShaderResourceView *v; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)t, 0, &v); return v; }
static void readback(ID3D11Texture2D *t, unsigned char *out) {
    D3D11_TEXTURE2D_DESC d = {W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
    ID3D11Texture2D *s; ID3D11Device_CreateTexture2D(dev, &d, 0, &s); ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)s, (ID3D11Resource *)t);
    D3D11_MAPPED_SUBRESOURCE m; ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)s, 0, D3D11_MAP_READ, 0, &m);
    for (int y = 0; y < H; y++) memcpy(out + y * W * 4, (char *)m.pData + y * m.RowPitch, W * 4);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)s, 0);
}
int main(int argc, char **argv) {
    int linear = argc > 1 && !strcmp(argv[1], "linear");
    int game = argc > 2 && !strcmp(argv[2], "game");
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll"); C = dc ? (PFN_Compile)GetProcAddress(dc, "D3DCompile") : 0;
    if (!C) { printf("IZZ_RESULT depth_roundtrip FAIL d3dcompiler\n"); return 1; }
    D3D_FEATURE_LEVEL fl; if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx))) return 1;
    long np, nu; void *pk = slurp("pack.dxbc", &np), *up = slurp("unpack.dxbc", &nu);
    ID3D11PixelShader *ppack, *punpack, *pscene, *pone; ID3D11VertexShader *vq, *vsc;
    if (FAILED(ID3D11Device_CreatePixelShader(dev, pk, np, 0, &ppack)) || FAILED(ID3D11Device_CreatePixelShader(dev, up, nu, 0, &punpack))) { printf("IZZ_RESULT depth_roundtrip FAIL game shaders\n"); return 1; }
    ID3DBlob *b;
    b = comp("vs", "vs_4_0"); ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, &vq);
    b = comp("vscene", "vs_4_0"); ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, &vsc);
    b = comp("pscene", "ps_4_0"); ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, &pscene);
    b = comp("pone", "ps_4_0"); ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, &pone);
    ID3D11Texture2D *ds = tex(DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE);
    D3D11_DEPTH_STENCIL_VIEW_DESC dd = {DXGI_FORMAT_D32_FLOAT_S8X24_UINT, D3D11_DSV_DIMENSION_TEXTURE2D, 0}; ID3D11DepthStencilView *dsv; ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds, &dd, &dsv);
    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {0}; sd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
    ID3D11ShaderResourceView *dsrv; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)ds, &sd, &dsrv);
    ID3D11Texture2D *A = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE), *Bt = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    ID3D11Texture2D *g0 = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE), *g1 = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE);
    ID3D11Texture2D *o0 = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET), *o1 = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET);
    ID3D11RenderTargetView *rA = rtv(A), *rB = rtv(Bt), *rg0 = rtv(g0), *rg1 = rtv(g1), *ro[2] = {rtv(o0), rtv(o1)};
    ID3D11ShaderResourceView *sA = srv(A), *sg0 = srv(g0), *sg1 = srv(g1);
    D3D11_SAMPLER_DESC smp = {linear ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_CLAMP, 0, 1, D3D11_COMPARISON_NEVER, {0}, 0, D3D11_FLOAT32_MAX};
    ID3D11SamplerState *ss; ID3D11Device_CreateSamplerState(dev, &smp, &ss); ID3D11SamplerState *ss4[4] = {ss, ss, ss, ss};
    D3D11_DEPTH_STENCIL_DESC dw = {TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_ALWAYS, FALSE, 0xff, 0xff, {1, 1, 1, 8}, {1, 1, 1, 8}};
    ID3D11DepthStencilState *dsw; ID3D11Device_CreateDepthStencilState(dev, &dw, &dsw);
    D3D11_DEPTH_STENCIL_DESC dle = dw; dle.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    ID3D11DepthStencilState *dsle; ID3D11Device_CreateDepthStencilState(dev, &dle, &dsle);
    ID3D11Texture2D *o2 = tex(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET); ID3D11RenderTargetView *ro3[3] = {0, 0, rtv(o2)};
    D3D11_TEXTURE2D_DESC sm = {4, 4, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D *t4; ID3D11Device_CreateTexture2D(dev, &sm, 0, &t4); ID3D11RenderTargetView *r4 = rtv(t4); ID3D11ShaderResourceView *s4 = srv(t4);
    D3D11_VIEWPORT vp = {0, 0, W, H, 0, 1}; ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 4, ss4);
    ID3D11ShaderResourceView *nul[4] = {0};
    /* gbuffer inputs: all ones so the unpack shader takes its direct-copy path */
    float one[4] = {1, 1, 1, 1}; ID3D11DeviceContext_ClearRenderTargetView(ctx, rg0, one); ID3D11DeviceContext_ClearRenderTargetView(ctx, rg1, one);
    /* 1. scene depth */
    ID3D11DeviceContext_ClearDepthStencilView(ctx, dsv, 3, 1.0f, 0);
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &ro[0], dsv); ID3D11DeviceContext_OMSetDepthStencilState(ctx, dsw, 0);
    ID3D11DeviceContext_VSSetShader(ctx, vsc, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, pscene, 0, 0); ID3D11DeviceContext_Draw(ctx, 3, 0);
    /* 2. pack -> A */
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rA, 0); ID3D11DeviceContext_VSSetShader(ctx, vq, 0, 0);
    ID3D11DeviceContext_PSSetShader(ctx, ppack, 0, 0); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &dsrv); ID3D11DeviceContext_Draw(ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 4, nul);
    /* 3. clear depth, unpack writes SV_Depth from A */
    float z4[4] = {0, 0, 0, 0};
    if (game) ID3D11DeviceContext_ClearRenderTargetView(ctx, r4, z4);
    ID3D11DeviceContext_ClearDepthStencilView(ctx, dsv, 1, 1.0f, 0);
    if (game) { ro3[0] = ro[0]; ro3[1] = ro[1]; ID3D11DeviceContext_OMSetRenderTargets(ctx, 3, ro3, dsv); ID3D11DeviceContext_OMSetDepthStencilState(ctx, dsle, 0); }
    else ID3D11DeviceContext_OMSetRenderTargets(ctx, 2, ro, dsv);
    ID3D11ShaderResourceView *in[4] = {sg0, sg1, sA, game ? s4 : sg0};
    ID3D11DeviceContext_PSSetShader(ctx, punpack, 0, 0); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 4, in); ID3D11DeviceContext_Draw(ctx, 3, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 4, nul);
    /* 4. pack again -> B */
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rB, 0);
    ID3D11DeviceContext_PSSetShader(ctx, ppack, 0, 0); ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &dsrv); ID3D11DeviceContext_Draw(ctx, 3, 0);
    static unsigned char a[W * H * 4], bb[W * H * 4]; readback(A, a); readback(Bt, bb);
    int bad = 0, byte_bad[4] = {0}; unsigned first = 0, firstb = 0; float fa = 0, fb = 0;
    for (int i = 0; i < W * H; i++) {
        int diff = 0; for (int c = 0; c < 4; c++) if (a[i * 4 + c] != bb[i * 4 + c]) { byte_bad[c]++; diff = 1; }
        if (diff && !bad++) { memcpy(&first, a + i * 4, 4); memcpy(&firstb, bb + i * 4, 4); memcpy(&fa, &first, 4); memcpy(&fb, &firstb, 4); }
    }
    float d0; memcpy(&d0, a + (H / 2 * W + W / 2) * 4, 4);
    /* the scene triangle covers the center with depth ~0.554: a packed 1.0 means the pack pass read depth
     * before the scene draw's depth write was visible (a missing write->read barrier) */
    if (d0 > 0.6f || d0 < 0.5f) { printf("IZZ_RESULT depth_roundtrip(%s%s) FAIL pack pass saw depth %g at center, expected ~0.554 (write->read hazard)\n", linear ? "linear" : "point", game ? ",game" : "", d0); return 1; }
    if (bad) { printf("IZZ_RESULT depth_roundtrip(%s%s) FAIL %d/%d texels differ (bytes r%d g%d b%d a%d); first %08x(%g) -> %08x(%g)\n", linear ? "linear" : "point", game ? ",game" : "", bad, W * H, byte_bad[0], byte_bad[1], byte_bad[2], byte_bad[3], first, fa, firstb, fb); return 1; }
    printf("IZZ_RESULT depth_roundtrip(%s%s) PASS %d texels bit-exact (center depth %g)\n", linear ? "linear" : "point", game ? ",game" : "", W * H, d0);
    return 0;
}
