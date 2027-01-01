/* printed on paper, as in a magazine: 4 inks, each one with its own screen of dots. parameters2: w(1:pulp, 2:glossy, 3:comic) */
/* dots are drawn at the resolution of the window: the larger it is, the finer and rounder they are. */
/* inspired by https://www.shadertoy.com/view/flyyWd and https://www.shadertoy.com/view/t3dGzr by lalaoopybee, and by OrangeLazer https://www.shadertoy.com/user/OrangeLazer */

float hash(vec2 p) {
    vec3 q = fract(p.xyx*.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y)*q.z);
}

vec3 pixel(vec2 p, float zoom) { // amount of light, as the area of the dots has to be proportional to it. p in zx pixels, with sharp edges
    vec2 f = fract(p) - .5, flat_ = vec2(.5 - .5/max(zoom, 1.));
    vec3 c = texture(image, (floor(p) + .5 + (f - clamp(f, -flat_, flat_))*zoom)/vec2(textureSize(image, 0))).rgb;
    return pow(clamp((c - .09)/.89, 0., 1.), vec3(2.2)); // blacks of our palettes are not that black
}

vec4 inks(vec3 rgb, bool mixed) { // cmyk. if mixed, black ink is for shadows only: greys and dark colours are made of the other three, and that is what makes the rosettes
    float k = 1. - max(rgb.r, max(rgb.g, rgb.b));
    if( mixed ) k *= k*k;
    return vec4(1. - min(rgb/max(1. - k, 1e-3), 1.), k);
}

float dots(vec2 at, float degrees, float pitch, float area) { // 1 if there is ink. area of paper to be covered: 0..1
    if( area < .004 ) return 0.;
    if( area > .996 ) return 1.;
    float a = radians(degrees), s = sin(a), c = cos(a), step_ = 6.2831853/pitch;
    vec2 w = mat2(c, s, -s, c)*at*step_;
    float spot = (cos(w.x) + cos(w.y))*.5; // round dots up to 50%, then round holes. same as in real presses
    float u = area*2. - 1., v = u*u;
    float level = -u*(.5076 + v*(1.061 + v*(-1.0259 + v*.4636))); // so covered area is the one requested
    float slope = length(sin(w))*.5*step_;
    return clamp((spot - level)/max(slope, .06*step_) + .5, 0., 1.); // antialiased
}

void fxShader(out vec4 color, in vec2 uv) {
    bool pulp = parameters2.w < 1.5, comic = parameters2.w > 2.5;

    float pitch  = pulp || comic ? 1.5 : 1.;    // distance between dots, in zx pixels
    float finest = pulp ? 6. : comic ? 5. : 4.5; // but never closer than this, in pixels of the screen
    float solid  = pulp ? .88 : comic ? 1. : .96; // solid colours leave some paper in between dots. 1: they do not
    float shift  = pulp ? .25 : 0.;             // how bad the inks are registered, in zx pixels
    float grain  = pulp ? .20 : comic ? 0. : .03; // roughness of paper
    vec3 paper   = pulp ? vec3(.86, .74, .52) : comic ? vec3(1.) : vec3(.95, .94, .90);
    vec3 cyan    = pulp ? vec3(.07, .48, .76) : comic ? vec3(0., 1., 1.) : vec3(.00, .50, .85);
    vec3 magenta = pulp ? vec3(.78, .05, .16) : comic ? vec3(1., 0., 1.) : vec3(.84, .00, .24);
    vec3 yellow  = pulp ? vec3(1.0, .74, .06) : comic ? vec3(1., 1., 0.) : vec3(1.0, .84, .00);
    vec3 black   = pulp ? vec3(.03, .028, .035) : vec3(comic ? 0. : .008);

    vec2 p = uv*vec2(textureSize(image, 0));
    float zoom = 1./max(abs(dFdx(p.x)), 1e-4);
    vec2 at = p*zoom; // pixels of the screen
    pitch = max(pitch*zoom, finest);

    // a plate per ink
    float c = inks(pixel(p + vec2( .8,-.4)*shift, zoom), !comic).x*solid;
    float m = inks(pixel(p + vec2(-.6,-.7)*shift, zoom), !comic).y*solid;
    float y = inks(pixel(p + vec2( .3, .9)*shift, zoom), !comic).z*solid;
    float k = inks(pixel(p, zoom), !comic).w;

    // each one has its own angle, or there would be moire
    vec3 ink = paper*(1. - grain*hash(floor(at)));
    ink *= mix(vec3(1.), yellow,  dots(at,  0., pitch, y));
    ink *= mix(vec3(1.), magenta, dots(at, 75., pitch, m));
    ink *= mix(vec3(1.), cyan,    dots(at, 15., pitch, c));
    ink *= mix(vec3(1.), black,   dots(at, 45., pitch, k));
    color = vec4(pow(ink, vec3(1./2.2)), 1.);
}
