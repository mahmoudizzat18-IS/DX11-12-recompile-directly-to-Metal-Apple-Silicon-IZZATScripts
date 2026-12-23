/* 02_triangle: root signature (32-bit root constants), DXIL VS/PS, graphics PSO, input layout,
 * upload-heap vertex buffer, viewport/scissor, DrawInstanced, readback validation.
 * Expects triangle_vs.dxil and triangle_ps.dxil in the working directory. */
#define IZZ_TEST_NAME "02_triangle"
#include "../common/d3d12_test.h"
#include <stdlib.h>

#define W 64
#define H 64

static void *load_file(const char *path, SIZE_T *size) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("IZZ_RESULT %s FAIL cannot open %s\n", IZZ_TEST_NAME, path);
        fflush(stdout);
        ExitProcess(2);
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *buf = malloc((size_t)n);
    fread(buf, 1, (size_t)n, f);
    fclose(f);
    *size = (SIZE_T)n;
    return buf;
}

typedef struct Vtx { float pos[3]; float col[4]; } Vtx;

int main(void) {
    IzzGpu g;
    izz_gpu_init(&g);

    /* Root signature: one root-constant block (4 x 32-bit) at b0, IA input layout allowed. */
    D3D12_ROOT_PARAMETER rp = {0};
    rp.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    rp.Constants.ShaderRegister = 0;
    rp.Constants.Num32BitValues = 4;
    rp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd = {0};
    rsd.NumParameters = 1;
    rsd.pParameters = &rp;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob *rs_blob = NULL, *rs_err = NULL;
    IZZ_CHECK(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &rs_blob, &rs_err));
    ID3D12RootSignature *rs = NULL;
    IZZ_CHECK(ID3D12Device_CreateRootSignature(g.device, 0, ID3D10Blob_GetBufferPointer(rs_blob),
                                               ID3D10Blob_GetBufferSize(rs_blob), &IID_ID3D12RootSignature,
                                               (void **)&rs));

    SIZE_T vs_size, ps_size;
    void *vs = load_file("triangle_vs.dxil", &vs_size);
    void *ps = load_file("triangle_ps.dxil", &ps_size);

    D3D12_INPUT_ELEMENT_DESC il[2] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {0};
    pd.pRootSignature = rs;
    pd.VS.pShaderBytecode = vs;
    pd.VS.BytecodeLength = vs_size;
    pd.PS.pShaderBytecode = ps;
    pd.PS.BytecodeLength = ps_size;
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
    pd.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ZERO;
    pd.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
    pd.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
    pd.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
    pd.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pd.BlendState.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP;
    pd.SampleMask = 0xffffffffu;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.RasterizerState.DepthClipEnable = TRUE;
    pd.InputLayout.pInputElementDescs = il;
    pd.InputLayout.NumElements = 2;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pd.SampleDesc.Count = 1;
    ID3D12PipelineState *pso = NULL;
    IZZ_CHECK(ID3D12Device_CreateGraphicsPipelineState(g.device, &pd, &IID_ID3D12PipelineState, (void **)&pso));

    /* Full-height triangle covering the left/top-right; vertex colours are pure R, G, B. */
    const Vtx verts[3] = {
        {{-1.0f, -1.0f, 0.0f}, {1, 0, 0, 1}},
        {{-1.0f, 1.0f, 0.0f}, {0, 1, 0, 1}},
        {{1.0f, 1.0f, 0.0f}, {0, 0, 1, 1}},
    };
    ID3D12Resource *vb = izz_create_buffer(&g, D3D12_HEAP_TYPE_UPLOAD, sizeof verts, D3D12_RESOURCE_STATE_GENERIC_READ);
    void *map = NULL;
    D3D12_RANGE none = {0, 0};
    IZZ_CHECK(ID3D12Resource_Map(vb, 0, &none, &map));
    memcpy(map, verts, sizeof verts);
    ID3D12Resource_Unmap(vb, 0, NULL);
    D3D12_VERTEX_BUFFER_VIEW vbv = {ID3D12Resource_GetGPUVirtualAddress(vb), sizeof verts, sizeof(Vtx)};

    const float clear[4] = {0, 0, 0, 1};
    ID3D12Resource *rt = izz_create_rt(&g, W, H, DXGI_FORMAT_R8G8B8A8_UNORM, clear);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = 1;
    ID3D12DescriptorHeap *heap = NULL;
    IZZ_CHECK(ID3D12Device_CreateDescriptorHeap(g.device, &hd, &IID_ID3D12DescriptorHeap, (void **)&heap));
    D3D12_CPU_DESCRIPTOR_HANDLE rtv;
    heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(heap, &rtv);
    ID3D12Device_CreateRenderTargetView(g.device, rt, NULL, rtv);

    izz_gpu_reset(&g, pso);
    ID3D12GraphicsCommandList_SetGraphicsRootSignature(g.list, rs);
    const float tint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(g.list, 0, 4, tint, 0);
    D3D12_VIEWPORT vp = {0, 0, W, H, 0, 1};
    D3D12_RECT sc = {0, 0, W, H};
    ID3D12GraphicsCommandList_RSSetViewports(g.list, 1, &vp);
    ID3D12GraphicsCommandList_RSSetScissorRects(g.list, 1, &sc);
    ID3D12GraphicsCommandList_OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL);
    ID3D12GraphicsCommandList_ClearRenderTargetView(g.list, rtv, clear, 0, NULL);
    ID3D12GraphicsCommandList_IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D12GraphicsCommandList_IASetVertexBuffers(g.list, 0, 1, &vbv);
    ID3D12GraphicsCommandList_DrawInstanced(g.list, 3, 1, 0, 0);
    UINT pitch;
    ID3D12Resource *rb = izz_record_readback(&g, rt, W, H, &pitch);
    izz_gpu_submit_and_wait(&g);

    uint8_t *px = NULL;
    D3D12_RANGE rr = {0, (SIZE_T)pitch * H};
    IZZ_CHECK(ID3D12Resource_Map(rb, 0, &rr, (void **)&px));
    izz_write_ppm("02_triangle.ppm", px, W, H, pitch);

    /* Checks: bottom-right corner is outside the triangle (clear colour); near each vertex the
     * dominant channel matches that vertex colour; the interior is lit. */
    char detail[256] = "ok";
    int bad = 0;
    const uint8_t *br = px + (size_t)(H - 2) * pitch + (W - 2) * 4;   /* outside */
    const uint8_t *bl = px + (size_t)(H - 5) * pitch + 1 * 4;         /* near (-1,-1) red, off the diagonal edge */
    const uint8_t *tl = px + (size_t)1 * pitch + 1 * 4;               /* near (-1, 1) green */
    const uint8_t *tr = px + (size_t)1 * pitch + (W - 5) * 4;         /* near ( 1, 1) blue, off the diagonal edge */
    if (!izz_px_near(br, 0, 0, 0, 255, 1)) { snprintf(detail, sizeof detail, "outside=%u,%u,%u", br[0], br[1], br[2]); bad = 1; }
    else if (!(bl[0] > 200 && bl[1] < 60 && bl[2] < 60)) { snprintf(detail, sizeof detail, "red-corner=%u,%u,%u", bl[0], bl[1], bl[2]); bad = 1; }
    else if (!(tl[1] > 200 && tl[0] < 60 && tl[2] < 60)) { snprintf(detail, sizeof detail, "green-corner=%u,%u,%u", tl[0], tl[1], tl[2]); bad = 1; }
    else if (!(tr[2] > 200 && tr[0] < 60 && tr[1] < 60)) { snprintf(detail, sizeof detail, "blue-corner=%u,%u,%u", tr[0], tr[1], tr[2]); bad = 1; }
    ID3D12Resource_Unmap(rb, 0, NULL);
    printf("IZZ_RESULT %s %s %s\n", IZZ_TEST_NAME, bad ? "FAIL" : "PASS", detail);
    fflush(stdout);
    return bad;
}
