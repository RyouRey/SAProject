// Iris - sky_view.glsl: proyeksi arah langit ke layar dengan kamera dunia frame ini (game/camera: sumbu kanan layar,
// atas, depan + view window; sama dengan rekonstruksi posisi di pass cahaya deferred). Dipakai vertex benda langit.
uniform highp vec3 uCamR, uCamU, uCamF;      // sumbu kamera (dunia)
uniform highp vec2 uCamVW;                   // view window (tan setengah sudut pandang)
highp vec4 skyProject(highp vec3 d)
{
    highp float z = dot(d, uCamF);
    if(z <= 1e-4) return vec4(2.0, 2.0, 2.0, 1.0);                          // di belakang kamera: di luar layar
    return vec4(dot(d, uCamR) / (z * uCamVW.x), dot(d, uCamU) / (z * uCamVW.y), 0.0, 1.0);
}
