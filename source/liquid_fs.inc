R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 vT;          // 0..1, y asagi
uniform vec4 uPh;         // yavas donen uc aci (0..2pi) ve kivrimlarin kaymasi
uniform vec4 uCol;        // isik rengi, saydamlik

float rnd(float n) { return fract(sin(n * 91.345 + 3.7) * 4737.5); }

// bir kivrim: f = 0 dip (kapkara), f = 1 sirt (ince isik cizgisi); s = sirtin yumusakligi
float fold(float f, float s) {
    float rise = smoothstep(0.18, 1.0, f);
    float d = 1.0 - f;
    return rise * rise * (0.26 + 0.10 * s) + (1.0 - s) * (0.30 * exp(-d * 15.0) + 0.50 * exp(-d * d * 2600.0));
}

void main() {
    vec2 p = vec2(vT.x * 1.7778, vT.y);
    // akis: ic ice kayan dalgalar yuzeyi buker
    vec2 w = p;
    w += 0.130 * sin(w.yx * vec2(2.3, 1.9) + vec2(uPh.x, uPh.y + 1.3));
    w += 0.070 * sin(w.yx * vec2(4.1, 3.3) + vec2(2.1 - uPh.y, uPh.z));
    w += 0.030 * sin(w.yx * vec2(7.7, 6.1) + vec2(uPh.z + 0.7, 4.0 - uPh.x));
    float along = dot(w, vec2(0.80, -0.60));
    float ph = dot(w, vec2(0.60, 0.80)) * 3.30 + 0.42 * sin(along * 2.1 + uPh.x) + uPh.w;

    float id = floor(ph), f = ph - id;
    float s0 = 0.5 + 0.5 * sin(along * 2.6 + rnd(id) * 40.0 + uPh.y);          // kivrimin sertligi yer yer degisir
    float a0 = 0.30 + 0.70 * smoothstep(-0.5, 0.9, sin(along * 1.7 + rnd(id + 7.0) * 40.0 - uPh.z));
    float s1 = 0.5 + 0.5 * sin(along * 2.6 + rnd(id - 1.0) * 40.0 + uPh.y);
    float a1 = 0.30 + 0.70 * smoothstep(-0.5, 0.9, sin(along * 1.7 + rnd(id + 6.0) * 40.0 - uPh.z));
    float soft = mix(0.006, 0.20, s1 * s1);                                     // onceki sirttan dibe inis: keskin ya da yumusak
    float v = a0 * fold(f, s0);
    v = mix(a1 * fold(1.0, s1) * (1.0 - 0.45 * smoothstep(0.0, 0.02, f) * (1.0 - s1)), v, smoothstep(0.0, soft, f));

    // genis, yumusak parlama: kivrimlarin ustunden gecen isik
    float sheen = 0.5 + 0.5 * sin(w.x * 2.2 - w.y * 3.1 + uPh.z);
    v *= 0.45 + 0.75 * sheen;
    v += 0.010;
    vec3 c = uCol.rgb * v;
    c += vec3(0.10) * smoothstep(0.45, 0.9, v);                                 // en parlak yerler beyaza doner
    gl_FragColor = vec4(c * uCol.a, uCol.a);
}
)GLSL"
