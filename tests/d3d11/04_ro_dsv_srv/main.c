/* D3D11 conformance: draw writes depth (z=0.5) into a D32_FLOAT_S8X24 target, then the next draws
 * bind the same depth with a READ_ONLY_DEPTH DSV (stencil writable) plus a depth SRV and sample it
 * (soft-particle pattern). Repeated 20 times with re-clears. Expected: every texel == 0.5. Shaders are compiled at runtime to DXBC
 * (ps_5_0) with d3dcompiler_47.dll from the working directory. Prints IZZ_RESULT. */
#define COBJMACROS
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <math.h>

typedef HRESULT (WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *,
                                      LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
static const char *SRC =
    "Texture2D<float> depthTex : register(t0);\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position {\n"
    "  float2 p = float2((id << 1) & 2, id & 2);\n"
    "  return float4(p * float2(2, -2) + float2(-1, 1), 0.5, 1); }\n"
    "float4 psw(float4 pos : SV_Position) : SV_Target { return 0; }\n"
    "float4 ps(float4 pos : SV_Position) : SV_Target {\n"
    "  float d = depthTex.Load(int3(pos.xy, 0));\n"
    "  return float4(d, d, d, 1); }\n";

#define W 64
#define H 64
#define FAIL(...) do { printf("IZZ_RESULT ro_dsv_srv FAIL " __VA_ARGS__); printf("\n"); return 1; } while (0)

static ID3DBlob *compile(PFN_Compile c, const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = c(SRC, strlen(SRC), "t.hlsl", NULL, NULL, entry, target, 0, 0, &code, &err);
    if (FAILED(hr)) {
        printf("compile %s failed %08lx %s\n", entry, hr, err ? (char *)ID3D10Blob_GetBufferPointer(err) : "");
        return NULL;
    }
    return code;
}

int main(void) {
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
    PFN_Compile compileFn = dc ? (PFN_Compile)GetProcAddress(dc, "D3DCompile") : NULL;
    if (!compileFn) FAIL("d3dcompiler_47.dll/D3DCompile not available");
    ID3D11Device *dev; ID3D11DeviceContext *ctx; D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx)))
        FAIL("D3D11CreateDevice");
    D3D11_TEXTURE2D_DESC td = {W, H, 1, 1, DXGI_FORMAT_R32G8X24_TYPELESS, {1, 0}, D3D11_USAGE_DEFAULT,
                               D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, 0, 0};
    ID3D11Texture2D *ds;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &ds))) FAIL("depth texture");
    D3D11_DEPTH_STENCIL_VIEW_DESC dsvd = {DXGI_FORMAT_D32_FLOAT_S8X24_UINT, D3D11_DSV_DIMENSION_TEXTURE2D, 0};
    ID3D11DepthStencilView *dsv;
    if (FAILED(ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds, &dsvd, &dsv))) FAIL("DSV");
    D3D11_DEPTH_STENCIL_VIEW_DESC rod = dsvd; rod.Flags = D3D11_DSV_READ_ONLY_DEPTH;
    ID3D11DepthStencilView *rodsv;
    if (FAILED(ID3D11Device_CreateDepthStencilView(dev, (ID3D11Resource *)ds, &rod, &rodsv))) FAIL("RO DSV");
    D3D11_DEPTH_STENCIL_DESC dw = {TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_ALWAYS, FALSE, 0xff, 0xff,
        {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS},
        {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS}};
    D3D11_DEPTH_STENCIL_DESC dr = dw; dr.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dr.DepthFunc = D3D11_COMPARISON_ALWAYS;
    ID3D11DepthStencilState *dssw, *dssr;
    ID3D11Device_CreateDepthStencilState(dev, &dw, &dssw);
    ID3D11Device_CreateDepthStencilState(dev, &dr, &dssr);
    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {0};
    srvd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    ID3D11ShaderResourceView *srv;
    if (FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)ds, &srvd, &srv))) FAIL("SRV");
    td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D *rt; ID3D11RenderTargetView *rtv;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &rt))) FAIL("RT");
    if (FAILED(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)rt, NULL, &rtv))) FAIL("RTV");
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *st;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &st))) FAIL("staging");
    ID3DBlob *vsb = compile(compileFn, "vs", "vs_5_0"), *psb = compile(compileFn, "ps", "ps_5_0");
    ID3DBlob *pswb = compile(compileFn, "psw", "ps_5_0");
    if (!vsb || !psb || !pswb) FAIL("shader compile");
    ID3D11VertexShader *vs; ID3D11PixelShader *ps, *psw;
    ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(pswb), ID3D10Blob_GetBufferSize(pswb), NULL, &psw);
    ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &vs);
    ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &ps);
    const float depth = 0.5f;
    float black[4] = {0, 0, 0, 0};
    D3D11_VIEWPORT vp = {0, 0, W, H, 0, 1};
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0);
    ID3D11ShaderResourceView *nullsrv = NULL;
    for (int it = 0; it < 20; it++) {
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &nullsrv);
        ID3D11DeviceContext_ClearDepthStencilView(ctx, dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, black);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, dsv);
        ID3D11DeviceContext_OMSetDepthStencilState(ctx, dssw, 0);
        ID3D11DeviceContext_PSSetShader(ctx, psw, NULL, 0);
        ID3D11DeviceContext_Draw(ctx, 3, 0);              /* writes depth 0.5 */
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, rodsv);
        ID3D11DeviceContext_OMSetDepthStencilState(ctx, dssr, 0);
        ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0);
        ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &srv);
        ID3D11DeviceContext_Draw(ctx, 3, 0);              /* samples depth via SRV */
    }
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)rt);
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) FAIL("Map");
    int bad = 0; float first_bad = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float *p = (float *)((char *)m.pData + y * m.RowPitch) + x * 4;
            if (fabsf(p[0] - depth) > 1e-6f) { if (!bad) first_bad = p[0]; bad++; }
        }
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)st, 0);
    if (bad) FAIL("%d/%d texels wrong (first %.6f, expected %.6f)", bad, W * H, first_bad, depth);
    printf("IZZ_RESULT ro_dsv_srv PASS %d texels == %.6f\n", W * H, depth);
    return 0;
}
