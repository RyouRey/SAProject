// water_shore.glsl - ombak pantai & busa (WATER.md), dipakai water_compose. Butuh uWaves (0 riak, 1 renda, 2 peta pantai)
//   m = peta pantai: x kedalaman (m), y waktu tempuh ke garis air T (dtk), zw arah ke pantai x keterbukaan laut
//   Puncak ombak ke-n ada di T = (n - fase) x periode, jadi datang makin rapat & sejajar pantai. Pecah kalau tinggi > 0,78 x dalam.
uniform vec4 uShore;        // xy sudut jendela (m), z 1 / lebar jendela, w 1 = ada peta
uniform vec4 uSurfOpt;      // x fase (ombak), y periode (dtk), z tinggi ombak (m), w tinggi muka air rata-rata peta (m)

vec4 shoreAt(vec2 w)
{
    vec2 u = (w - uShore.xy) * uShore.z; float e = min(min(u.x, u.y), min(1.0 - u.x, 1.0 - u.y));
    if(uShore.w < 0.5 || e < 0.01) return vec4(12.0, 60.0, 0.0, 0.0);
    vec4 m = textureLod(uWaves, vec3(u * 0.5, 2.0), 0.0);
    m.zw *= smoothstep(0.01, 0.08, e);
    return m;
}
// tinggi relatif ombak ke-n: tiap ombak berbeda, dan sepanjang pantai naik turun
float crest(float n, float along) { n = mod(n, 1024.0); return (0.5 + 0.8 * fract(sin(n * 12.9898) * 43758.5453)) * (0.8 + 0.4 * sin(6.28318531 * (along + n * 0.37))); }
float foamLife(float d) { return mix(1.7, 2.8, clamp(d, 0.0, 1.0)); }      // dtk: gelembung di pasir pecah lebih cepat

// ombak di permukaan: cov = bagian yang tertutup busa, slope = kemiringan gelombang datang, q = letak busa (terbawa maju mundur)
void surfAt(vec2 w, vec4 m, float zs, out float cov, out vec2 slope, out vec2 q)
{
    float E = length(m.zw); cov = 0.0; slope = vec2(0.0); q = w;
    m.x += clamp(zs - uSurfOpt.w, -1.0, 1.5);                              // ombak game menaikkan & menurunkan airnya
    if(E < 0.02 || m.x > 8.0) return;
    vec2 dir = m.zw / E, nz = textureLod(uWaves, vec3(w * 0.021, 1.0), 0.0).ba;
    float d = max(m.x, 0.02), P = uSurfOpt.y, ph = uSurfOpt.x + (max(m.y, 0.0) + 0.9 * nz.x) / P, n = floor(ph), f = ph - n, s = f * P;
    vec3 H = uSurfOpt.z * E * vec3(crest(n + 1.0, nz.y), crest(n, nz.y), crest(n - 1.0, nz.y));      // yang akan datang, terakhir, sebelumnya
    vec3 br = 1.0 - smoothstep(vec3(0.85), vec3(1.3), 0.78 * d / max(H, 1e-3));
    vec3 A = br * vec3(smoothstep(P - 0.12, P, s), exp(-vec2(s, s + P) / foamLife(d)));
    cov = (1.0 - (1.0 - A.x) * (1.0 - A.y) * (1.0 - A.z)) * smoothstep(0.02, 0.2, E);
    // punggung ombak: puncak runcing, lembah datar; meninggi saat mendangkal (hukum Green) sampai pecah
    float c = sqrt(9.81 * max(d, 0.12)), a = min(H.y * pow(clamp(2.5 / d, 1.0, 6.0), 0.25), 0.78 * d) * (1.0 - smoothstep(3.0, 7.0, d));
    float p = exp(3.0 * (cos(6.28318531 * f) - 1.0));
    slope = dir * (a * 18.8495559 * sin(6.28318531 * f) * p / (c * P));
    q = w - dir * (0.9 * sin(6.28318531 * f) * max(br.y, br.z));
}
// renda busa: cov bagian luas yang tertutup. Segar = hampir rapat, tua = tinggal dinding sel. thick = tebal gelembung
float lace(vec2 q, float cov, float fp, out float thick)
{
    float lod = log2(max(fp * 64.0, 1.0));
    vec4 a = textureLod(uWaves, vec3(q * 0.25, 1.0), lod), b = textureLod(uWaves, vec3(vec2(0.8 * q.x + 0.6 * q.y, 0.8 * q.y - 0.6 * q.x) * 0.11, 1.0), max(lod - 1.2, 0.0));
    float h = clamp((mix(a.r, b.r, 0.4) - 0.5) * 1.39 + 0.5, 0.0, 1.0), w = 0.10 + 0.40 * clamp(lod * 0.2, 0.0, 1.0);
    thick = a.g;
    return smoothstep(1.0 - cov - w, 1.0 - cov + w, h) * smoothstep(0.0, 0.08, cov);
}
