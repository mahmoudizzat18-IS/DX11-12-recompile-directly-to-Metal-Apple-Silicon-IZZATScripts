/* Shared helpers for the IZZATscripts D3D12 conformance samples.
 * Built for x86_64-windows-gnu (PE32+) with zig cc; run natively on Windows (reference) or through the
 * native Metal backend on macOS. Each sample renders off-screen, copies the render target to a readback
 * buffer, checks pixels against expected values and prints one machine-readable verdict line:
 *     IZZ_RESULT <name> PASS|FAIL <detail>
 * The process exit code is 0 on PASS, 1 on FAIL, 2 on setup failure.
 */
#pragma once
#define COBJMACROS
#define WIDL_EXPLICIT_AGGREGATE_RETURNS /* correct MSVC ABI for methods returning structs */
#define INITGUID
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define IZZ_CHECK(expr)                                                                       \
    do {                                                                                      \
        HRESULT hr__ = (expr);                                                                \
        if (FAILED(hr__)) {                                                                   \
            printf("IZZ_RESULT %s FAIL %s:%d %s -> hr=0x%08lx\n", IZZ_TEST_NAME, __FILE__,    \
                   __LINE__, #expr, (unsigned long)hr__);                                     \
            fflush(stdout);                                                                   \
            ExitProcess(2);                                                                   \
        }                                                                                     \
    } while (0)

typedef struct IzzGpu {
    ID3D12Device *device;
    ID3D12CommandQueue *queue;
    ID3D12CommandAllocator *alloc;
    ID3D12GraphicsCommandList *list;
    ID3D12Fence *fence;
    HANDLE fence_event;
    UINT64 fence_value;
} IzzGpu;

static void izz_gpu_init(IzzGpu *g) {
    memset(g, 0, sizeof *g);
    IZZ_CHECK(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&g->device));
    D3D12_COMMAND_QUEUE_DESC qd = {0};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    IZZ_CHECK(ID3D12Device_CreateCommandQueue(g->device, &qd, &IID_ID3D12CommandQueue, (void **)&g->queue));
    IZZ_CHECK(ID3D12Device_CreateCommandAllocator(g->device, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                  &IID_ID3D12CommandAllocator, (void **)&g->alloc));
    IZZ_CHECK(ID3D12Device_CreateCommandList(g->device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, g->alloc, NULL,
                                             &IID_ID3D12GraphicsCommandList, (void **)&g->list));
    IZZ_CHECK(ID3D12Device_CreateFence(g->device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&g->fence));
    g->fence_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    /* Lists are created open. Close it so every sample starts recording with izz_gpu_reset(); resetting an
     * allocator whose list is still recording is invalid in D3D12 (E_FAIL). */
    IZZ_CHECK(ID3D12GraphicsCommandList_Close(g->list));
}

static void izz_gpu_submit_and_wait(IzzGpu *g) {
    IZZ_CHECK(ID3D12GraphicsCommandList_Close(g->list));
    ID3D12CommandList *lists[] = {(ID3D12CommandList *)g->list};
    ID3D12CommandQueue_ExecuteCommandLists(g->queue, 1, lists);
    g->fence_value++;
    IZZ_CHECK(ID3D12CommandQueue_Signal(g->queue, g->fence, g->fence_value));
    if (ID3D12Fence_GetCompletedValue(g->fence) < g->fence_value) {
        IZZ_CHECK(ID3D12Fence_SetEventOnCompletion(g->fence, g->fence_value, g->fence_event));
        if (WaitForSingleObject(g->fence_event, 10000) != WAIT_OBJECT_0) {
            printf("IZZ_RESULT %s FAIL fence wait timed out\n", IZZ_TEST_NAME);
            fflush(stdout);
            ExitProcess(1);
        }
    }
}

static void izz_gpu_reset(IzzGpu *g, ID3D12PipelineState *pso) {
    IZZ_CHECK(ID3D12CommandAllocator_Reset(g->alloc));
    IZZ_CHECK(ID3D12GraphicsCommandList_Reset(g->list, g->alloc, pso));
}

static ID3D12Resource *izz_create_rt(IzzGpu *g, UINT w, UINT h, DXGI_FORMAT fmt, const float clear[4]) {
    D3D12_HEAP_PROPERTIES hp = {0};
    hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = w;
    rd.Height = h;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.Format = fmt;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE cv = {0};
    cv.Format = fmt;
    memcpy(cv.Color, clear, sizeof(float) * 4);
    ID3D12Resource *res = NULL;
    IZZ_CHECK(ID3D12Device_CreateCommittedResource(g->device, &hp, D3D12_HEAP_FLAG_NONE, &rd,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, &cv,
                                                   &IID_ID3D12Resource, (void **)&res));
    return res;
}

static ID3D12Resource *izz_create_buffer(IzzGpu *g, D3D12_HEAP_TYPE type, UINT64 size, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES hp = {0};
    hp.Type = type;
    D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = size;
    rd.Height = 1;
    rd.DepthOrArraySize = 1;
    rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource *res = NULL;
    IZZ_CHECK(ID3D12Device_CreateCommittedResource(g->device, &hp, D3D12_HEAP_FLAG_NONE, &rd, state, NULL,
                                                   &IID_ID3D12Resource, (void **)&res));
    return res;
}

static void izz_barrier(ID3D12GraphicsCommandList *list, ID3D12Resource *r, D3D12_RESOURCE_STATES before,
                        D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b = {0};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b);
}

/* Records RENDER_TARGET -> COPY_SOURCE and a copy of the whole RGBA8 texture into a readback buffer.
 * Row pitch is aligned to D3D12_TEXTURE_DATA_PITCH_ALIGNMENT (256). */
static ID3D12Resource *izz_record_readback(IzzGpu *g, ID3D12Resource *rt, UINT w, UINT h, UINT *pitch_out) {
    UINT pitch = (w * 4 + 255) & ~255u;
    ID3D12Resource *rb = izz_create_buffer(g, D3D12_HEAP_TYPE_READBACK, (UINT64)pitch * h, D3D12_RESOURCE_STATE_COPY_DEST);
    izz_barrier(g->list, rt, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION dst = {0}, src = {0};
    dst.pResource = rb;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    dst.PlacedFootprint.Footprint.Width = w;
    dst.PlacedFootprint.Footprint.Height = h;
    dst.PlacedFootprint.Footprint.Depth = 1;
    dst.PlacedFootprint.Footprint.RowPitch = pitch;
    src.pResource = rt;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    ID3D12GraphicsCommandList_CopyTextureRegion(g->list, &dst, 0, 0, 0, &src, NULL);
    *pitch_out = pitch;
    return rb;
}

/* Writes the readback as a binary PPM next to the executable (reference-frame artifact). */
static void izz_write_ppm(const char *path, const uint8_t *px, UINT w, UINT h, UINT pitch) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (UINT y = 0; y < h; y++)
        for (UINT x = 0; x < w; x++) fwrite(px + (size_t)y * pitch + x * 4, 1, 3, f);
    fclose(f);
}

static int izz_px_near(const uint8_t *p, int r, int g, int b, int a, int tol) {
    return abs(p[0] - r) <= tol && abs(p[1] - g) <= tol && abs(p[2] - b) <= tol && abs(p[3] - a) <= tol;
}
