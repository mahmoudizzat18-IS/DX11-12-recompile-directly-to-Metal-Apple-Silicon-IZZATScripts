// 02_triangle: vertex-buffer-fed triangle with per-vertex colour and a root constant tint.
// Compiled to DXIL (SM 6.0) with DXC:  dxc -T vs_6_0 -E VSMain / -T ps_6_0 -E PSMain
cbuffer Tint : register(b0) { float4 tint; };

struct VSIn  { float3 pos : POSITION; float4 col : COLOR; };
struct VSOut { float4 pos : SV_Position; float4 col : COLOR; };

VSOut VSMain(VSIn i) {
    VSOut o;
    o.pos = float4(i.pos, 1.0);
    o.col = i.col;
    return o;
}

float4 PSMain(VSOut i) : SV_Target {
    return i.col * tint;
}
