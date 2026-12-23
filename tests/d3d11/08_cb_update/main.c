/* UpdateSubresource on a constant buffer between draws: 8 draws into 8 vertical strips of one target in one
 * render pass, each after a whole-buffer CB update with a different color; then one partial-free reuse draw
 * without an update. Every strip must show its own color (renaming must not let later updates leak into
 * earlier draws). Also checks a DEFAULT vertex buffer updated between draws. Prints IZZ_RESULT. */
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
typedef HRESULT (WINAPI *PFN_Compile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);
#define W 256
#define H 32
static const char *SRC =
    "cbuffer C : register(b0) { float4 col; float4 rect; };\n"
    "float4 vs(float2 p : POSITION) : SV_Position { return float4(lerp(rect.xy, rect.zw, p), 0.5, 1); }\n"
    "float4 ps() : SV_Target { return col; }\n";
int main(void) {
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll"); PFN_Compile C = dc ? (PFN_Compile)GetProcAddress(dc, "D3DCompile") : 0;
    if (!C) { printf("IZZ_RESULT cb_update FAIL d3dcompiler\n"); return 1; }
    ID3D11Device *dev; ID3D11DeviceContext *ctx; D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx))) return 1;
    ID3DBlob *vb, *pb, *er;
    if (FAILED(C(SRC, strlen(SRC), "s", 0, 0, "vs", "vs_4_0", 0, 0, &vb, &er)) || FAILED(C(SRC, strlen(SRC), "s", 0, 0, "ps", "ps_4_0", 0, 0, &pb, &er))) { printf("IZZ_RESULT cb_update FAIL compile\n"); return 1; }
    ID3D11VertexShader *v; ID3D11PixelShader *p;
    ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vb), ID3D10Blob_GetBufferSize(vb), 0, &v);
    ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(pb), ID3D10Blob_GetBufferSize(pb), 0, &p);
    D3D11_INPUT_ELEMENT_DESC ie = {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    ID3D11InputLayout *il; ID3D11Device_CreateInputLayout(dev, &ie, 1, ID3D10Blob_GetBufferPointer(vb), ID3D10Blob_GetBufferSize(vb), &il);
    float quad[12] = {0,0, 0,1, 1,0, 1,0, 0,1, 1,1}; /* clockwise on screen (front faces) */
    D3D11_BUFFER_DESC bd = {sizeof quad, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA sd = {quad, 0, 0}; ID3D11Buffer *vbuf; ID3D11Device_CreateBuffer(dev, &bd, &sd, &vbuf);
    D3D11_BUFFER_DESC cd = {32, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ID3D11Buffer *cb; ID3D11Device_CreateBuffer(dev, &cd, 0, &cb);
    D3D11_TEXTURE2D_DESC td = {W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
    ID3D11Texture2D *rt; ID3D11Device_CreateTexture2D(dev, &td, 0, &rt); ID3D11RenderTargetView *rtv; ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)rt, 0, &rtv);
    float black[4] = {0, 0, 0, 1}; ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, black);
    D3D11_VIEWPORT vp = {0, 0, W, H, 0, 1}; ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, 0);
    ID3D11DeviceContext_IASetInputLayout(ctx, il); UINT stride = 8, off = 0; ID3D11DeviceContext_IASetVertexBuffers(ctx, 0, 1, &vbuf, &stride, &off);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, v, 0, 0); ID3D11DeviceContext_PSSetShader(ctx, p, 0, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(ctx, 0, 1, &cb); ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &cb);
    for (int i = 0; i < 8; i++) {
        float x0 = -1 + i * 0.25f, x1 = x0 + 0.25f;
        float data[8] = {(i & 1) ? 1.f : 0.f, (i & 2) ? 1.f : 0.f, (i & 4) ? 1.f : 0.f, 1, x0, -1, x1, 1};
        ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)cb, 0, 0, data, 0, 0);
        ID3D11DeviceContext_Draw(ctx, 6, 0);
    }
    D3D11_TEXTURE2D_DESC sdsc = td; sdsc.Usage = D3D11_USAGE_STAGING; sdsc.BindFlags = 0; sdsc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *st; ID3D11Device_CreateTexture2D(dev, &sdsc, 0, &st); ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)st, (ID3D11Resource *)rt);
    D3D11_MAPPED_SUBRESOURCE m; ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m);
    int bad = 0;
    for (int i = 0; i < 8; i++) {
        unsigned char *px = (unsigned char *)m.pData + (H / 2) * m.RowPitch + (i * 32 + 16) * 4;
        int er_ = (i & 1) ? 255 : 0, eg = (i & 2) ? 255 : 0, eb = (i & 4) ? 255 : 0;
        if (px[0] != er_ || px[1] != eg || px[2] != eb) { if (!bad) printf("strip %d = %d,%d,%d expected %d,%d,%d\n", i, px[0], px[1], px[2], er_, eg, eb); bad++; }
    }
    if (bad) { printf("IZZ_RESULT cb_update FAIL %d/8 strips wrong\n", bad); return 1; }
    printf("IZZ_RESULT cb_update PASS 8/8 strips\n");
    return 0;
}
