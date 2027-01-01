R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 vP;          // camin merkezine gore piksel
uniform sampler2D uBg;    // arkadaki sahne (yarim boy, bulanik); v = 0 ust
uniform vec4 uBox;        // merkez x,y, yari genislik, yari yukseklik
uniform vec4 uLens;       // kose yaricapi, egimli kenar genisligi, bukme (px), renk ayrismasi
uniform vec4 uVeil;       // sahnenin ustundeki perde (tam ekran sayfalar): renk, miktar
uniform vec4 uTint;       // cam rengi, miktar (ustte)
uniform vec4 uTintB;      // altta
uniform vec4 uGlow;       // parmak x,y (merkeze gore), yaricap, guc
uniform vec4 uOpt;        // saydamlik, golge, kenar isigi, ic buyutme

const vec3 LUM = vec3(0.2126, 0.7152, 0.0722);

float box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}
vec3 back(vec2 p) { return texture2D(uBg, (uBox.xy + p) / vec2(1280.0, 720.0)).rgb; }

void main() {
    vec2 b = uBox.zw;
    float r = uLens.x;
    float d = box(vP, b, r);
    float cov = clamp(0.5 - d, 0.0, 1.0);
    float sh = uOpt.y * (1.0 - smoothstep(-14.0, 24.0, box(vP - vec2(0.0, 9.0), b, r)));
    if (cov <= 0.0) {
        gl_FragColor = vec4(0.0, 0.0, 0.0, sh * uOpt.x);
        return;
    }
    // disari bakan kenar yonu
    vec2 q = abs(vP) - b + r;
    vec2 n = (q.x > 0.0 && q.y > 0.0) ? normalize(q) : (q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0));
    n *= vec2(vP.x < 0.0 ? -1.0 : 1.0, vP.y < 0.0 ? -1.0 : 1.0);

    // mercek: ortasi duz, kenara dogru dikleserek buker
    float k = 1.0 - clamp(-d / uLens.y, 0.0, 1.0);
    float bend = mix(k * k, 1.0 - sqrt(max(0.0, 1.0 - k * k)), 0.55) * uLens.z;
    vec2 p = vP * (1.0 - uOpt.w);
    vec3 c = vec3(back(p - n * bend * (1.0 - uLens.w)).r, back(p - n * bend).g, back(p - n * bend * (1.0 + uLens.w)).b);

    c = mix(c, uVeil.rgb, uVeil.a);
    c = mix(vec3(dot(c, LUM)), c, 1.38);
    float v = (vP.y + b.y) / (2.0 * b.y);
    c += 0.040 + 0.045 * (1.0 - v);
    vec4 tn = mix(uTint, uTintB, v);
    c = mix(c, tn.rgb, tn.a);

    // parmagin altindan yayilan isik
    vec2 t = (vP - uGlow.xy) / uGlow.z;
    float gl = uGlow.w * exp(-dot(t, t));
    c += gl * vec3(0.24, 0.25, 0.28);

    // okunurluk: ustundeki yazi icin zemin parlakligi sinirlanir (yumusak dizle)
    float g = sqrt(max(dot(c * c, LUM), 0.0001));
    float lim = g < 0.23 ? g : 0.23 + 0.115 * (1.0 - exp((0.23 - g) / 0.115));
    c = max(c * (lim / g), 0.0);

    // isik sol ustten: karsilikli iki kosede parlayan ince kenar + iceri dogru yumusak yansima
    float ln = dot(n, vec2(-0.53, -0.85));
    float hi = 0.13 + 0.87 * pow(max(ln, 0.0), 1.7) + 0.50 * pow(max(-ln, 0.0), 2.6);
    float edge = smoothstep(-2.3, -1.0, d);
    c *= 1.0 - 0.20 * k * k * (1.0 - edge) * (1.0 - hi);
    c += hi * uOpt.z * (0.62 * edge + 0.17 * k * k * k);

    c += uGlow.w * (0.30 * edge + 0.13 * k * k);  // basiliyken kenar parlar

    gl_FragColor = vec4(min(c, 1.0) * cov, cov + sh * (1.0 - cov)) * uOpt.x;
}
)GLSL"
