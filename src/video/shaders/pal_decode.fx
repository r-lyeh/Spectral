// PAL composite, 2 of 2: signal to picture, twice as large. see pal_encode.fx
// parameters: z(frame is odd). parameters2: w(timing)
#define TAU 6.2831853
vec3 carrier(int timing) { return timing == 1 ? vec3(0., 0., 0.0625) : vec3(-0.2484, 0.5, 0.); } /* same as in encoder */
#define DELAY 2.4 /* samples lost in filters */
#define LUMAS 12
#define CHROMAS 20
const float lumas[LUMAS] = float[LUMAS](0.1358, 0.2300, 0.1890, 0.2739, 0.0810, 0.0452, 0.0236, 0.0117, 0.0056, 0.0026, 0.0012, 0.0005);
const float chromas[CHROMAS] = float[CHROMAS](0.0442, 0.0954, 0.1286, 0.1587, 0.1308, 0.1129, 0.0913, 0.0703, 0.0521, 0.0375, 0.0263, 0.0180, 0.0121, 0.0081, 0.0053, 0.0034, 0.0022, 0.0014, 0.0009, 0.0005);
void fxShader(out vec4 color, in vec2 uv) {
    ivec2 size = textureSize(image, 0);
    int row = int(uv.y * float(size.y) * 2.), line = row >> 1, above = max(line - 1, 0), field = row & 1;
    float at = uv.x * float(size.x) + DELAY, blend = fract(at);
    int x = int(floor(at));

    float swing = ((line + int(parameters.z)) & 1) == 1 ? 1. : -1., swing2 = ((above + int(parameters.z)) & 1) == 1 ? 1. : -1.;

    /* same carrier than encoder. there are only 4 phases per line: sines are x,y,z,w, and cosines are y,z,w,x */
    vec3 cycles = carrier(int(parameters2.w)); float start = cycles.z + float(field) * cycles.y;
    float p1 = TAU * fract(float(line) * cycles.x + start), p2 = TAU * fract(float(above) * cycles.x + start);
    vec4 wave1 = vec4(sin(p1), cos(p1), -sin(p1), -cos(p1)), wave2 = vec4(sin(p2), cos(p2), -sin(p2), -cos(p2));

    vec3 yuv = vec3(0.);
    for( int i = 0; i <= CHROMAS; ++i ) {
        int s = x + 1 - i, s_ = clamp(s, 0, size.x - 1);
        vec2 here2 = texelFetch(image, ivec2(s_, line), 0).rg, above2 = texelFetch(image, ivec2(s_, above), 0).rg;
        float here = field == 1 ? here2.g : here2.r, there = field == 1 ? above2.g : above2.r;

        /* between two samples */
        float wy = (i < LUMAS ? lumas[i] * blend : 0.) + (i > 0 && i <= LUMAS ? lumas[i-1] * (1. - blend) : 0.);
        float wc = (i < CHROMAS ? chromas[i] * blend : 0.) + (i > 0 ? chromas[i-1] * (1. - blend) : 0.);

        /* average with previous line (delay line) turns phase errors into less saturation */
        int a = s_ & 3, b = (a + 1) & 3;
        yuv += vec3(wy * here, wc * 0.5 * (here * vec2(wave1[a], swing * wave1[b]) + there * vec2(wave2[a], swing2 * wave2[b])));
    }

    /* monitor */
    float y = yuv.x * 1.0486 - 0.0077, u = yuv.y * 1.7360, v = yuv.z * 1.2797;
    color = vec4(clamp(vec3(y + 1.14 * v, y - 0.396 * u - 0.581 * v, y + 2.029 * u), 0., 1.), 1.);
}
