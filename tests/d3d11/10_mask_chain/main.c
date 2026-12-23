/* NSUNSC ultimate-jutsu pattern (frame trace 20261221-020812 frame 3, events 588-697): per effect,
 * ClearRTV(A 64x64), draw A, ClearRTV(B 64x64), draw B sampling A, then a full-screen draw into the main target
 * sampling A and B. Repeated 8 times with the SAME A/B (pooled), each time with a different color, each main draw
 * confined to its own strip. Every strip must show its own iteration's color: a missing write->read barrier shows
 * the previous/garbage mask, a missing read->write barrier shows a later iteration's color. Prints IZZ_RESULT. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
typedef HRESULT (WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
#define W 512
#define H 64
#define N 8
static const char *SRC =
    "cbuffer C : register(b0) { float4 col; float4 rect; };\n"
    "struct O { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
    "O vq(uint id : SV_VertexID) { O o; float2 p = float2((id << 1) & 2, id & 2); o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = p; return o; }\n"
    "Texture2D ta : register(t0); Texture2D tb : register(t1); SamplerState s : register(s0);\n"
    "float4 pa(O i) : SV_Target { return col; }\n"                                  /* A = color */
    "float4 pb(O i) : SV_Target { return ta.Sample(s, i.uv); }\n"                  /* B = copy of A */
    "float4 pm(O i) : SV_Target { float4 b = tb.Sample(s, float2(0.5,0.5)); float4 a = ta.Sample(s, float2(0.5,0.5)); return float4(b.rgb, 1) * a.a; }\n";
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 30;
    int noclear = argc > 2 && argv[2][0] == 'n'; /* "n": skip the A/B clears (diagnosis) */
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll"); PFN_Compile C = dc ? (PFN_Compile)GetProcAddress(dc, "D3DCompile") : 0;
    if (!C) { printf("IZZ_RESULT mask_chain FAIL d3dcompiler\n"); return 1; }
    ID3D11Device *dev; ID3D11DeviceContext *ctx;
    if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &dev, 0, &ctx))) return 1;
    ID3DBlob *b, *er; ID3D11VertexShader *vq; ID3D11PixelShader *pa, *pb, *pm;
#define CS(e, t, T, out) if (FAILED(C(SRC, strlen(SRC), "s", 0, 0, e, t, 0, 0, &b, &er))) { printf("compile %s: %s\n", e, er ? (char *)ID3D10Blob_GetBufferPointer(er) : ""); return 1; } ID3D11Device_Create##T(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, out);
    CS("vq", "vs_4_0", VertexShader, &vq) CS("pa", "ps_4_0", PixelShader, &pa) CS("pb", "ps_4_0", PixelShader, &pb) CS("pm", "ps_4_0", PixelShader, &pm)
    D3D11_TEXTURE2D_DESC td = {64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D *ta, *tb, *tm; ID3D11RenderTargetView *ra, *rb, *rm; ID3D11ShaderResourceView *sa, *sb;
    ID3D11Device_CreateTexture2D(dev, &td, 0, &ta); ID3D11Device_CreateTexture2D(dev, &td, 0, &tb);
    td.Width = W; td.Height = H; ID3D11Device_CreateTexture2D(dev, &td, 0, &tm);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)ta, 0, &ra); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)tb, 0, &rb); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)tm, 0, &rm);
    ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)ta, 0, &sa); ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)tb, 0, &sb);
    D3D11_BUFFER_DESC cd = {32, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ID3D11Buffer *cb; ID3D11Device_CreateBuffer(dev, &cd, 0, &cb);
    D3D11_SAMPLER_DESC smp = {D3D11_FILTER_MIN_MAG_MIP_POINT, 3, 3, 3, 0, 1, D3D11_COMPARISON_NEVER, {0}, 0, D3D11_FLOAT32_MAX}; ID3D11SamplerState *ss; ID3D11Device_CreateSamplerState(dev, &smp, &ss);
    D3D11_BLEND_DESC bd = {0}; bd.RenderTarget[0].BlendEnable = TRUE; bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD; bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = 0xf; ID3D11BlendState *bs; ID3D11Device_CreateBlendState(dev, &bd, &bs);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, vq, 0, 0);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &ss);
    D3D11_TEXTURE2D_DESC sdsc = td; sdsc.Usage = D3D11_USAGE_STAGING; sdsc.BindFlags = 0; sdsc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *st; ID3D11Device_CreateTexture2D(dev, &sdsc, 0, &st);
    ID3D11ShaderResourceView *nul2[2] = {0, 0};
    int badframes = 0;
    for (int f = 0; f < frames; f++) {
        float z[4] = {0, 0, 0, 0}; ID3D11DeviceContext_ClearRenderTargetView(ctx, rm, z);
        for (int i = 0; i < N; i++) {
            float data[8] = {(i & 1) ? 1.f : 0.f, (i & 2) ? 1.f : 0.f, (i & 4) ? 1.f : 0.f, 1, 0, 0, 0, 0};
            if (i == 0) { data[0] = 1; data[1] = 1; data[2] = 1; }
            ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)cb, 0, 0, data, 0, 0);
            D3D11_VIEWPORT v64 = {0, 0, 64, 64, 0, 1}, vs = {(float)(i * (W / N)), 0, W / N, H, 0, 1};
            ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, nul2);
            ID3D11DeviceContext_OMSetBlendState(ctx, 0, 0, 0xffffffff);
            ID3D11DeviceContext_RSSetViewports(ctx, 1, &v64);
            if (!noclear) ID3D11DeviceContext_ClearRenderTargetView(ctx, ra, z); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &ra, 0);
            ID3D11DeviceContext_PSSetShader(ctx, pa, 0, 0); ID3D11DeviceContext_Draw(ctx, 3, 0);
            if (!noclear) ID3D11DeviceContext_ClearRenderTargetView(ctx, rb, z); ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rb, 0);
            ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &sa); ID3D11DeviceContext_PSSetShader(ctx, pb, 0, 0); ID3D11DeviceContext_Draw(ctx, 3, 0);
            ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rm, 0); ID3D11DeviceContext_RSSetViewports(ctx, 1, &vs);
            ID3D11ShaderResourceView *both[2] = {sa, sb}; ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 2, both);
            ID3D11DeviceContext_OMSetBlendState(ctx, bs, 0, 0xffffffff);
            ID3D11DeviceContext_PSSetShader(ctx, pm, 0, 0); ID3D11DeviceContext_Draw(ctx, 3, 0);
        }
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)tm);
        D3D11_MAPPED_SUBRESOURCE m; ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m);
        int bad = 0;
        for (int i = 0; i < N; i++) {
            unsigned char *px = (unsigned char *)m.pData + (H / 2) * m.RowPitch + (i * (W / N) + W / N / 2) * 4;
            int er_ = (i == 0 || (i & 1)) ? 255 : 0, eg = (i == 0 || (i & 2)) ? 255 : 0, eb = (i == 0 || (i & 4)) ? 255 : 0;
            if (px[0] != er_ || px[1] != eg || px[2] != eb) { if (!badframes && !bad) printf("frame %d strip %d = %d,%d,%d expected %d,%d,%d\n", f, i, px[0], px[1], px[2], er_, eg, eb); bad++; }
        }
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0);
        if (bad) badframes++;
    }
    if (badframes) { printf("IZZ_RESULT mask_chain FAIL %d/%d frames wrong\n", badframes, frames); return 1; }
    printf("IZZ_RESULT mask_chain PASS %d frames\n", frames);
    return 0;
}
