/* Leak soak (derived from 07): N frames (argv[1], default 3000), each with 200 small draws that update a
 * DEFAULT constant buffer (UpdateSubresource), a DYNAMIC constant buffer (Map WRITE_DISCARD) and a 256 KB dynamic
 * vertex buffer. argv[2]="q": also poll an EVENT query to completion mid-frame (GetData flush path). Host memory should stay flat; watch RSS from outside.
 * Original header: Frame-trace snapshot check: each frame draws a red triangle (depth 0.25) into an offscreen 256x128 RGBA8
 * target with a D32S8 depth buffer, then draws it to the swapchain. With IZZ_FRAME_TRACE + trigger, the
 * snapshots of the offscreen pass must show the triangle and depth 0.25 inside it, 1.0 outside. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef HRESULT (WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
static const char *SRC =
    "float4 vtri(uint id : SV_VertexID) : SV_Position { float2 p = id == 0 ? float2(-0.8,-0.8) : (id == 1 ? float2(0,0.8) : float2(0.8,-0.8)); return float4(p, 0.25, 1); }\n"
    "float4 ptri() : SV_Target { return float4(1, 0, 0, 1); }\n"
    "struct O { float4 pos : SV_Position; float2 uv : TEXCOORD0; };\n"
    "O vq(uint id : SV_VertexID) { O o; float2 p = float2((id << 1) & 2, id & 2); o.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); o.uv = p; return o; }\n"
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "float4 pq(O i) : SV_Target { return t.Sample(s, i.uv); }\n";
int main(int argc, char **argv) {
    int N = argc > 1 ? atoi(argv[1]) : 3000;
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll"); PFN_Compile C = dc ? (PFN_Compile)GetProcAddress(dc, "D3DCompile") : 0;
    if (!C) { printf("IZZ_RESULT snapshot FAIL d3dcompiler\n"); return 1; }
    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "izzleak"; RegisterClassA(&wc);
    HWND w = CreateWindowA("izzleak", "izz snap", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 320, 240, NULL, NULL, wc.hInstance, NULL);
    DXGI_SWAP_CHAIN_DESC sd = {0};
    sd.BufferDesc.Width = 320; sd.BufferDesc.Height = 240; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.OutputWindow = w; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    IDXGISwapChain *sc; ID3D11Device *dev; ID3D11DeviceContext *ctx;
    if (FAILED(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, NULL, &ctx))) { printf("IZZ_RESULT snapshot FAIL create\n"); return 1; }
    ID3D11Texture2D *bb; ID3D11RenderTargetView *bbv;
    IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb); ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, NULL, &bbv);
    D3D11_TEXTURE2D_DESC td = {256, 128, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D *off; ID3D11Device_CreateTexture2D(dev, &td, 0, &off);
    ID3D11RenderTargetView *offv; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)off, 0, &offv);
    ID3D11ShaderResourceView *offs; ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)off, 0, &offs);
    td.Format = DXGI_FORMAT_R32G8X24_TYPELESS; td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ID3D11Texture2D *ds; ID3D11Device_CreateTexture2D(dev, &td, 0, &ds);
    D3D11_DEPTH_STENCIL_VIEW_DESC dd = {DXGI_FORMAT_D32_FLOAT_S8X24_UINT, D3D11_DSV_DIMENSION_TEXTURE2D, 0}; ID3D11DepthStencilView *dsv; ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds, &dd, &dsv);
    ID3DBlob *b, *er; ID3D11VertexShader *vtri, *vq; ID3D11PixelShader *ptri, *pq;
#define CS(e, t, T, out) if (FAILED(C(SRC, strlen(SRC), "s", 0, 0, e, t, 0, 0, &b, &er))) { printf("compile %s\n", e); return 1; } ID3D11Device_Create##T(dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), 0, out);
    CS("vtri", "vs_4_0", VertexShader, &vtri) CS("ptri", "ps_4_0", PixelShader, &ptri) CS("vq", "vs_4_0", VertexShader, &vq) CS("pq", "ps_4_0", PixelShader, &pq)
    D3D11_SAMPLER_DESC smp = {D3D11_FILTER_MIN_MAG_MIP_POINT, 3, 3, 3, 0, 1, D3D11_COMPARISON_NEVER, {0}, 0, D3D11_FLOAT32_MAX}; ID3D11SamplerState *ss; ID3D11Device_CreateSamplerState(dev, &smp, &ss);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11ShaderResourceView *nul = 0;
    D3D11_BUFFER_DESC cbd = {64, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ID3D11Buffer *cbu; ID3D11Device_CreateBuffer(dev, &cbd, 0, &cbu);
    D3D11_BUFFER_DESC dbd = {64, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}; ID3D11Buffer *cbd2; ID3D11Device_CreateBuffer(dev, &dbd, 0, &cbd2);
    D3D11_BUFFER_DESC vbd = {262144, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}; ID3D11Buffer *vbig; ID3D11Device_CreateBuffer(dev, &vbd, 0, &vbig);
    float junk[16] = {0};
    D3D11_QUERY_DESC qd = {D3D11_QUERY_EVENT, 0}; ID3D11Query *ev; ID3D11Device_CreateQuery(dev, &qd, &ev);
    int useq = argc > 2 && argv[2][0] == 'q';
    for (int i = 0; i < N; i++) {
        MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
        float c0[4] = {0, 0, 0.5f, 1}, c1[4] = {0, 0, 0, 1};
        D3D11_VIEWPORT v1 = {0, 0, 256, 128, 0, 1}, v2 = {0, 0, 320, 240, 0, 1};
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &nul);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &offv, dsv); ID3D11DeviceContext_RSSetViewports(ctx, 1, &v1);
        ID3D11DeviceContext_ClearRenderTargetView(ctx, offv, c0); ID3D11DeviceContext_ClearDepthStencilView(ctx, dsv, 3, 1.0f, 0);
        ID3D11DeviceContext_VSSetShader(ctx, vtri, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, ptri, 0, 0);
        ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &cbu); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 1, 1, &cbd2);
        for (int k = 0; k < 200; k++) {
            junk[0] = (float)k; ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)cbu, 0, 0, junk, 0, 0);
            D3D11_MAPPED_SUBRESOURCE mp;
            if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cbd2, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) { memcpy(mp.pData, junk, 64); ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cbd2, 0); }
            if ((k & 15) == 0 && SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)vbig, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) { memset(mp.pData, 0, 4096); ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)vbig, 0); }
            ID3D11DeviceContext_Draw(ctx, 3, 0);
            if (useq && k == 100) { /* mid-frame event query polled to completion, as NSUNSC does */
                BOOL done = FALSE; ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)ev);
                while (ID3D11DeviceContext_GetData(ctx, (ID3D11Asynchronous *)ev, &done, sizeof done, 0) == S_FALSE) {}
            }
        }
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &bbv, NULL); ID3D11DeviceContext_RSSetViewports(ctx, 1, &v2);
        ID3D11DeviceContext_ClearRenderTargetView(ctx, bbv, c1);
        ID3D11DeviceContext_VSSetShader(ctx, vq, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, pq, 0, 0);
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &offs); ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &ss); ID3D11DeviceContext_Draw(ctx, 3, 0);
        /* second offscreen pass so the backbuffer pass boundary is also crossed */
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &nul);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &offv, dsv); ID3D11DeviceContext_RSSetViewports(ctx, 1, &v1);
        ID3D11DeviceContext_VSSetShader(ctx, vtri, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, ptri, 0, 0); ID3D11DeviceContext_Draw(ctx, 3, 0);
        { HRESULT hr = IDXGISwapChain_Present(sc, 0, 0); if (FAILED(hr)) { printf("IZZ_RESULT snapshot FAIL present %d hr=%08lx removed=%08lx\n", i, (unsigned long)hr, (unsigned long)ID3D11Device_GetDeviceRemovedReason(dev)); return 1; } }
    }
    printf("IZZ_RESULT leak_soak DONE %d frames\n", N);
    return 0;
}
