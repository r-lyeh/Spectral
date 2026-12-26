/* based on code by lalaoopybee https://www.shadertoy.com/view/DlfSz8 */
/* parameters: x(time in seconds), y,z(borders). parameters2: x(bloom), y(blur) */
#define CURVATURE 8.2 /* must match video_unwarp() in video/video.h */
#define BLUR .01
void fxShader(out vec4 color, in vec2 uv) {
    /* curvature */
    vec2 crtUV=uv*2.-1.;
    vec2 offset=crtUV.yx/CURVATURE;
    crtUV+=crtUV*offset*offset;
    crtUV=crtUV*.5+.5;

    /* edge blur */
    vec2 edge=smoothstep(0., BLUR, crtUV)*(1.-smoothstep(1.-BLUR, 1., crtUV));

    /* variable blur */
    vec2 tex_size = vec2(textureSize(image, 0));
    crtUV = mix(floor(crtUV * tex_size) + 0.5, crtUV * tex_size, 0.3+0.9*vec2(parameters2.y,parameters2.y)) / tex_size;
    color = texture(image, crtUV);

    /* chromatic aberration near the corners */
    float aberration = 0.15; /* off [0..1] max */
    vec2 expand = (crtUV-.5)/(1.0+aberration/80.)+.5;
    vec2 shifts = crtUV + (aberration/320.);
    color.g = texture(image, vec2(expand.x,expand.y)).g;
    color.b = texture(image, vec2(shifts.x,crtUV.y)).b;

    /* saturation */
    color *= parameters2.x;

    /* tv refresh line. params.x @ 50hz, make it x12.5 slower so it's less distracting; neg sign for upwards dir */
    float tvline = mod(parameters.x / -12.5, 1.) - uv.y;
    if(tvline > 0. && tvline < 0.03) color.rgb -= tvline;

    /* mix up */
    color.rgb *= edge.x * edge.y; /* not alpha, or picture would be seen through the menus */
}
