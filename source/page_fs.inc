R"GLSL(
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 vP;
uniform sampler2D uBg;
uniform vec4 uBox;
uniform vec4 uVeil;
uniform vec3 uOpt;        // saydamlik, kose yaricapi, 1: yalnizca yuvarlak kosenin disi
void main() {             // tam ekran sayfanin zemini: bulanik sahne + perde
    vec3 c = mix(texture2D(uBg, (uBox.xy + vP) / vec2(1280.0, 720.0)).rgb, uVeil.rgb, uVeil.a);
    vec2 q = abs(vP) - uBox.zw + uOpt.y;
    float d = length(max(q, 0.0)) - uOpt.y;
    float a = uOpt.x * mix(1.0, clamp(d + 0.5, 0.0, 1.0), uOpt.z);
    gl_FragColor = vec4(c * a, a);
}
)GLSL"
