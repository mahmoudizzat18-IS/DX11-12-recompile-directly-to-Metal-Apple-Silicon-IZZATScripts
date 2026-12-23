/* dxbcdis: disassemble DXBC files with d3dcompiler_47.dll (D3DDisassemble). Usage: dxbcdis in.dxbc... ;
 * writes in.dxbc.asm next to each input. Runs under port-runner. */
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
typedef HRESULT (WINAPI *PFN_Dis)(LPCVOID, SIZE_T, UINT, LPCSTR, ID3DBlob **);
int main(int argc, char **argv) {
    HMODULE dc = LoadLibraryA("d3dcompiler_47.dll");
    PFN_Dis dis = dc ? (PFN_Dis)GetProcAddress(dc, "D3DDisassemble") : NULL;
    if (!dis) { printf("no D3DDisassemble\n"); return 1; }
    int ok = 0;
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb"); if (!f) { printf("open %s failed\n", argv[i]); continue; }
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        void *buf = malloc(n); fread(buf, 1, n, f); fclose(f);
        ID3DBlob *out = NULL;
        if (FAILED(dis(buf, n, 0, NULL, &out))) { printf("disassemble %s failed\n", argv[i]); continue; }
        char path[1024]; snprintf(path, sizeof path, "%s.asm", argv[i]);
        FILE *o = fopen(path, "wb"); fwrite(out->lpVtbl->GetBufferPointer(out), 1, out->lpVtbl->GetBufferSize(out) - 1, o); fclose(o);
        ok++;
    }
    printf("IZZ_RESULT dxbcdis %d/%d\n", ok, argc - 1);
    return 0;
}
