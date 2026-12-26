// PAL composite, 1 of 2: picture to signal. each texel is a sample of a scanline, 4 samples per color cycle.
// r,g: signal of even and odd fields. their carrier phases may be different, so dots of one field hide the ones from the other.
// filters were taken from PAL-CRT, by EMMIR: https://github.com/LMP88959/PAL-CRT
// parameters: x(time in seconds), z(frame is odd: 0 or 1). parameters2: z(samples per line), w(timing: 1 spectrum 128K, 2 spectrum 48K)
#define TAU 6.2831853
/* carrier cycles that are left over: after each line, and after each field.
   128K: pixels and carrier come from the same crystal (17.7345 MHz / 2.5 and / 4). a line has 285 cycles exactly, so nothing moves.
   but it has 311 lines, so sign of V in each line is the opposite one in next frame. Chromatrons Attack inverts its patterns in every frame because of this.
   48K: they have their own crystals. 283.7516 cycles per line, and 312 lines.
   z: phase of first pixel. this one and the sign of V were fitted to a capture of Chromatrons Attack in a real 128K. */
vec3 carrier(int timing) { return timing == 1 ? vec3(0., 0., 0.0625) : vec3(-0.2484, 0.5, 0.); }
void fxShader(out vec4 color, in vec2 uv) {
    ivec2 size = textureSize(image, 0);
    int samples = int(parameters2.z), x = int(uv.x * parameters2.z), line = int(uv.y * float(size.y));

    /* limit bandwidth: 1.29 MHz for chroma. luma has almost no limit, so fine patterns get into the chroma */
    vec3 yuv = vec3(0.), weight = vec3(0.9, 0.2043, 0.2043), decay = 1. - weight;
    for( int i = 0; i < 20; ++i ) {
        vec3 rgb = texelFetch(image, ivec2(clamp((x - i) * size.x / samples, 0, size.x - 1), line), 0).rgb;
        float luma = dot(rgb, vec3(0.299, 0.587, 0.114));
        yuv += weight * vec3(luma, 0.492 * (rgb.b - luma), 0.877 * (rgb.r - luma));
        weight *= decay;
    }

    /* carrier. V changes its sign every line */
    vec3 cycles = carrier(int(parameters2.w));
    vec2 phase = TAU * fract(float(x & 3) * 0.25 + float(line) * cycles.x + cycles.z + vec2(0., cycles.y));
    float swing = ((line + int(parameters.z)) & 1) == 1 ? 1. : -1.;
    vec2 signal = yuv.x + (yuv.y * sin(phase) + swing * yuv.z * cos(phase));

    /* noise, and what a transmitter can send */
    float noise = fract(sin(dot(vec2(float(x), float(line)) + fract(parameters.x * 7.13) * 61., vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    signal = clamp(signal + noise * 0.02, -0.4, 1.4);
    color = vec4(signal, 0., 1.);
}
