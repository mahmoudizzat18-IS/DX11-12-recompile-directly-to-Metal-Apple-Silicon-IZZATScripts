/* Per-process driver for decanter's D3D12 conformance suite (tests/d3d12/d12t.c, MIT).
 *
 * Upstream runs all 35 cases in one process, so one device removal hides every later case. This driver
 * includes the upstream file unmodified, renames its entry point, and runs exactly ONE case named on the
 * command line (e.g. `d12t_iso.exe t_copy`), with the same device/queue/heap setup as upstream start().
 * Outputs (<case>.bin, d12t.log) are identical in name and format, so decanter's compare.py still applies.
 *
 * Some cases read globals created by earlier cases (found by reading d12t.c):
 *   gradient <- t_texcopy, rt/rtv <- t_clear (used by most draw cases), dsv_heap <- t_depth (t_texture),
 *   cpu_heap <- t_atomic (t_array), big_heap <- t_bindless (t_serialize).
 * Those producers run first. They rewrite their own .bin files with the same content, which is harmless.
 */
#define start d12t_upstream_start
#include "d12t.c"
#undef start

typedef void (*case_fn)(void);
static const struct { const char *name; case_fn fn; } CASES[] = {
#define C(n) {#n, n}
    C(t_info), C(t_copy), C(t_texcopy), C(t_clear), C(t_cs_root), C(t_cs_table), C(t_cs_tex), C(t_triangle),
    C(t_texture), C(t_depth), C(t_stencil), C(t_blend), C(t_instanced), C(t_msaa), C(t_array), C(t_atomic),
    C(t_typed), C(t_shared), C(t_indirect_draw), C(t_indirect_multi), C(t_queries), C(t_bundle),
    C(t_renderpass), C(t_stream), C(t_mips), C(t_bc1), C(t_bindless), C(t_gs), C(t_tess), C(t_placed),
    C(t_wave), C(t_views), C(t_swap), C(t_device_extra), C(t_serialize),
#undef C
};

static const char *last_arg(void) {
    const char *cl = GetCommandLineA(), *p = cl, *last = cl;
    while (*p) { if (*p == ' ' && p[1] && p[1] != ' ') last = p + 1; p++; }
    return last;
}

int main(void) {
    const char *want = last_arg();
    case_fn fn = NULL;
    for (unsigned i = 0; i < sizeof CASES / sizeof CASES[0]; i++)
        if (lstrcmpA(CASES[i].name, want) == 0) fn = CASES[i].fn;
    if (!fn) { log_line("unknown case"); ExitProcess(4); }
    /* Same setup as upstream start(). */
    AddVectoredExceptionHandler(1, veh);
    if (FAILED(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void**)&dev))) { log_line("device failed"); ExitProcess(1); }
    D3D12_COMMAND_QUEUE_DESC qd = { D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };
    ID3D12Device_CreateCommandQueue(dev, &qd, &IID_ID3D12CommandQueue, (void**)&q);
    ID3D12Device_CreateCommandAllocator(dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&alloc);
    ID3D12Device_CreateCommandList(dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, NULL, &IID_ID3D12GraphicsCommandList, (void**)&cl);
    ID3D12Device_CreateFence(dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&fence);
    fev = CreateEventA(NULL, FALSE, FALSE, NULL);
    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 16, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
    ID3D12Device_CreateDescriptorHeap(dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&srv_heap);
    srv_inc = ID3D12Device_GetDescriptorHandleIncrementSize(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    /* prerequisites (see header) */
    if (fn != t_texcopy) t_texcopy();
    if (fn != t_clear && fn != t_texcopy) t_clear();
    if (fn == t_texture) t_depth();
    if (fn == t_array) t_atomic();
    if (fn == t_serialize) t_bindless();
    log_line(want);
    fn();
    log_line("done");
    ExitProcess(0);
}
