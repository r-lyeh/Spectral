// old RF look, over a decoded PAL picture. same effects as video/rf.h, that does this in the CPU before PAL.
// picture is twice as large as the zx one, so a zx pixel is 2x2 texels.
// parameters: x,y(left and top of paper, in zx pixels), z(frame number). parameters2: w(pass)
//   pass 0: sync glitches. it is averaged with previous frames: that is the ghosting
//   pass 1: scanlines, hue shift, jailbars and noise
vec3 at(ivec2 p) { return texelFetch(image, clamp(p, ivec2(0), textureSize(image, 0) - 1), 0).rgb; }
void fxShader(out vec4 color, in vec2 uv) {
    ivec2 p = ivec2(uv * vec2(textureSize(image, 0))), zx = p >> 1, in_paper = zx - ivec2(parameters.xy);
    bool paper = in_paper.x >= 0 && in_paper.y >= 0 && in_paper.x < 256 && in_paper.y < 192;
    int frame = int(parameters.z);

    if( parameters2.w < 0.5 ) {
        /* 1 out of 32 lines gets shifted a pixel to the right */
        float dice = fract(sin(dot(vec2(float(zx.y), float(frame % 997)), vec2(12.9898, 78.233))) * 43758.5453);
        color = vec4(at(paper && dice < 1. / 32. ? p - ivec2(2, 0) : p), 1.);
        return;
    }

    vec3 c0 = at(p);
    if( paper ) {
        /* cells of 8 pixels. even ones are displaced by 1, so there is a gap every 16 pixels, and then two of them overlap */
        int x = in_paper.x & 15, odd = x > 8 ? 1 : 0, i = x - (odd == 1 ? 8 : 1), cell = (in_paper.x >> 4) * 2 + odd;
        if( i >= 0 ) {
            /* hue shift: yellow or blue at left */
            vec3 c1 = at(p - ivec2(2, 0)), c2 = at(p - ivec2(4, 0));
            c0 = (i & 1) == 1 ? vec3(c0.rg, c2.b) : vec3(c0.rg * 3. + c1.rg, c1.b * 3. + c2.b) / 4.;
            /* jailbars */
            if( odd == 1 ) c0 *= 253. / 256.;
            /* noise */
            int count = in_paper.y * 256 + cell * 8 + i + 1 + (frame % 31) * 17;
            if( count % 31 < 2 ) c0 *= 243. / 256.;
        }
    }
    if( (zx.y & 1) == 0 ) c0 *= 251. / 256.;
    color = vec4(c0, 1.);
}
