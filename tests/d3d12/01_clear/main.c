/* 01_clear: device + queue + allocator + command list + fence + RTV heap + ClearRenderTargetView
 * (full and rect-limited) + barrier + CopyTextureRegion readback. No shaders: isolates the API core. */
#define IZZ_TEST_NAME "01_clear"
#include "../common/d3d12_test.h"

#define W 64
#define H 64

int main(void) {
    IzzGpu g;
    izz_gpu_init(&g);

    const float clear_bg[4] = {0.0f, 0.25f, 0.5f, 1.0f};
    const float clear_rect[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    ID3D12Resource *rt = izz_create_rt(&g, W, H, DXGI_FORMAT_R8G8B8A8_UNORM, clear_bg);

    D3D12_DESCRIPTOR_HEAP_DESC hd = {0};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = 1;
    ID3D12DescriptorHeap *heap = NULL;
    IZZ_CHECK(ID3D12Device_CreateDescriptorHeap(g.device, &hd, &IID_ID3D12DescriptorHeap, (void **)&heap));
    D3D12_CPU_DESCRIPTOR_HANDLE rtv;
    heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(heap, &rtv); /* explicit aggregate-return ABI */
    ID3D12Device_CreateRenderTargetView(g.device, rt, NULL, rtv);

    izz_gpu_reset(&g, NULL);
    ID3D12GraphicsCommandList_ClearRenderTargetView(g.list, rtv, clear_bg, 0, NULL);
    D3D12_RECT r = {16, 16, 48, 48}; /* left, top, right, bottom */
    ID3D12GraphicsCommandList_ClearRenderTargetView(g.list, rtv, clear_rect, 1, &r);
    UINT pitch;
    ID3D12Resource *rb = izz_record_readback(&g, rt, W, H, &pitch);
    izz_gpu_submit_and_wait(&g);

    uint8_t *px = NULL;
    D3D12_RANGE rr = {0, (SIZE_T)pitch * H};
    IZZ_CHECK(ID3D12Resource_Map(rb, 0, &rr, (void **)&px));
    izz_write_ppm("01_clear.ppm", px, W, H, pitch);

    int bad = 0;
    char detail[256] = "ok";
    for (UINT y = 0; y < H && !bad; y++)
        for (UINT x = 0; x < W; x++) {
            const uint8_t *p = px + (size_t)y * pitch + x * 4;
            int inside = x >= 16 && x < 48 && y >= 16 && y < 48;
            int ok = inside ? izz_px_near(p, 255, 0, 0, 255, 1) : izz_px_near(p, 0, 64, 128, 255, 1);
            if (!ok) {
                snprintf(detail, sizeof detail, "pixel(%u,%u)=%u,%u,%u,%u expected %s", x, y, p[0], p[1], p[2], p[3],
                         inside ? "255,0,0,255" : "0,64,128,255");
                bad = 1;
                break;
            }
        }
    ID3D12Resource_Unmap(rb, 0, NULL);
    printf("IZZ_RESULT %s %s %s\n", IZZ_TEST_NAME, bad ? "FAIL" : "PASS", detail);
    fflush(stdout);
    return bad;
}
