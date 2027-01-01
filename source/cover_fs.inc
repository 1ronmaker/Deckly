R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 vP;
uniform sampler2D uBg;    // album kapagi
uniform vec4 uBox;        // merkez x,y, yari genislik, yari yukseklik
uniform vec3 uOpt;        // saydamlik, kose yaricapi, yatay kayma (px)
void main() {             // koseleri yuvarlak kapak; kayma gecisinde cerceve sabit, resim kayar
    vec2 q = abs(vP) - uBox.zw + uOpt.y;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - uOpt.y;
    vec2 t = (vP + uBox.zw - vec2(uOpt.z, 0.0)) / (2.0 * uBox.zw);
    float a = uOpt.x * clamp(0.5 - d, 0.0, 1.0) * step(0.0, t.x) * step(t.x, 1.0);
    gl_FragColor = vec4(texture2D(uBg, t).rgb * a, a);
}
)GLSL"
