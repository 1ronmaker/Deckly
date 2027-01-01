R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 vT;
uniform sampler2D uBg;
uniform vec2 uStep;       // halka yaricapi (doku biriminde)
void main() {             // iki gecis: 1) yarim boya inis, 2) yarim boyda yumusatma (toplam yaklasik 5 px)
    vec2 a = uStep * vec2(0.707, 0.707), b = uStep * vec2(0.707, -0.707);
    vec2 x = vec2(uStep.x, 0.0), y = vec2(0.0, uStep.y);
    vec3 c = texture2D(uBg, vT).rgb * 0.16;
    c += (texture2D(uBg, vT + x).rgb + texture2D(uBg, vT - x).rgb + texture2D(uBg, vT + y).rgb + texture2D(uBg, vT - y).rgb +
          texture2D(uBg, vT + a).rgb + texture2D(uBg, vT - a).rgb + texture2D(uBg, vT + b).rgb + texture2D(uBg, vT - b).rgb) * 0.105;
    gl_FragColor = vec4(c, 1.0);
}
)GLSL"
