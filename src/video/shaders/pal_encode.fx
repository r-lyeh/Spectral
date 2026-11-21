// PAL composite, 1 of 2: picture to signal. each texel is a sample of a scanline, 4 samples per color cycle.
// r,g: signal of even and odd fields. they have different carrier phases, so dots of one field hide the ones from the other.
// filters and levels were taken from PAL-CRT, by EMMIR: https://github.com/LMP88959/PAL-CRT
// parameters: x(time in seconds). parameters2: z(samples per line)
#define TAU 6.2831853
void fxShader(out vec4 color, in vec2 uv) {
    ivec2 size = textureSize(image, 0);
    int samples = int(parameters2.z), x = int(uv.x * parameters2.z), line = int(uv.y * float(size.y));

    /* limit bandwidth: 5.2 MHz for luma, 1.29 MHz for chroma */
    vec3 yuv = vec3(0.), weight = vec3(0.602, 0.2043, 0.2043), decay = 1. - weight;
    for( int i = 0; i < 20; ++i ) {
        vec3 rgb = texelFetch(image, ivec2(clamp((x - i) * size.x / samples, 0, size.x - 1), line), 0).rgb;
        float luma = dot(rgb, vec3(0.299, 0.587, 0.114));
        yuv += weight * vec3(luma, 0.492 * (rgb.b - luma), 0.877 * (rgb.r - luma));
        weight *= decay;
    }

    /* carrier. V changes its sign every line */
    vec2 phase = TAU * fract(float((x - line) & 3) * 0.25 - float(line) * 0.0016 + vec2(0., 0.25));
    float swing = (line & 1) == 1 ? -1. : 1.;
    vec2 signal = yuv.x + 1.6107 * (yuv.y * sin(phase) + swing * yuv.z * cos(phase));

    /* noise, and what a transmitter can send */
    float noise = fract(sin(dot(vec2(float(x), float(line)) + fract(parameters.x * 7.13) * 61., vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    signal = clamp(signal + noise * 0.03, 0., 1.1);
    color = vec4(signal, 0., 1.);
}
