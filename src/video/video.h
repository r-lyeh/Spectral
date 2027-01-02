// video: takes a small RGBA bitmap, and shows it in a window, through a TV effect.
//
// - VIDEO_GPU:  SDL_GPU (Direct3D 12, Vulkan or Metal). shaders are precompiled, see shaders/build.py
// - VIDEO_GL:   OpenGL 3.3. for user shaders (.fx files are GLSL), and fallback when there is no SDL_GPU driver
// - VIDEO_SOFT: CPU blit, no effects. last resort: remote desktops, virtual machines, broken drivers
//
// VIDEO_FX_PALTV emulates the PAL signal (composite). it takes 3 passes: picture to signal, signal to picture, and present.
// VIDEO_SOFT does the same in CPU, which is way slower.
//
// on top of the picture there are two layers, in window pixels. both have premultiplied alpha:
// - video_overlay(): user interface. changes in every frame. it is in the same screen than the picture: with CRT and PAL, it gets crt.fx too
// - video_sprite(): a small picture, smoothed, with no effects. stays there until told otherwise

#include "video/shaders.h"
#include "video/3rd_palcrt.h"

enum { VIDEO_NONE, VIDEO_GPU, VIDEO_GL, VIDEO_SOFT };
enum { VIDEO_FX_PLAIN, VIDEO_FX_CRT, VIDEO_FX_PALTV, VIDEO_FX_PULP, VIDEO_FX_USER, VIDEO_FX_COUNT };

struct video_params {
    float parameters[4];  // x: time in seconds, y,z: borders
    float parameters2[4]; // x: bloom [1..2], y: blur [0..1], w: kind of paper, see shaders/pulp.fx
    float background[4];
};

static struct video {
    SDL_Window *win;
    int api, fx;
    char error[1024];      // why did last video_effect() fail

    // gpu
    SDL_GPUDevice *dev;
    SDL_GPUGraphicsPipeline *pipelines[VIDEO_FX_USER];
    SDL_GPUSampler *sampler;
    SDL_GPUTexture *tex;
    SDL_GPUTransferBuffer *upload;
    int tex_w, tex_h;
    SDL_GPUGraphicsPipeline *pal_pipelines[2]; // encode, decode
    SDL_GPUTexture *pal_tex[2];
    SDL_GPUGraphicsPipeline *rf_pipelines[2]; // last pass, and first one (averages)
    SDL_GPUTexture *rf_tex[2];                // average of previous pictures, and result
    int rf_ready;                             // there are previous pictures
    int pal_w, pal_h, pal_timing, pal_odd;
    int rf, rf_frame, rf_left, rf_top; // see: shaders/rf.fx

    // copy of what is shown, with layers or not. see: video_capture()
    byte *cap; int cap_w, cap_h, cap_ready, cap_layers;
    SDL_GPUTexture *cap_tex; SDL_GPUTransferBuffer *cap_download; SDL_GPUTextureFormat format; // gpu
    unsigned gl_cap_tex, gl_cap_fbo;

    // gl
    SDL_GLContext ctx;
    unsigned gl_tex, gl_vao, gl_programs[VIDEO_FX_COUNT];
    unsigned gl_pal_programs[2], gl_pal_tex[2], gl_pal_fbo[2];
    unsigned gl_rf_program, gl_rf_tex[2], gl_rf_fbo[2];

    // overlay, sprite
    SDL_GPUGraphicsPipeline *layer_pipeline, *layer_crt;
    struct video_layer {
        const void *pixels; int w, h, dirty; float pos[4];
        SDL_GPUTexture *tex; SDL_GPUTransferBuffer *upload; int tex_w, tex_h; // gpu
        unsigned gl_tex;
    } layers[2];
} video;

enum { VIDEO_OVERLAY, VIDEO_SPRITE };

static bool layer_params(int i, const struct video_params *params, struct video_params *p) { // returns true if this layer has to be drawn with crt.fx
    bool crt = i == VIDEO_OVERLAY && (video.fx == VIDEO_FX_CRT || video.fx == VIDEO_FX_PALTV);
    memset(p, 0, sizeof(*p));
    if( crt ) *p = *params;
    p->parameters2[0] = 1; // no bloom: it would change alpha
    if( !crt ) p->parameters2[1] = i == VIDEO_SPRITE;
    return crt;
}

// pal passes: size of what they render, given the size of the picture. see shaders/pal_encode.fx
static void pal_size(int pass, int w, int h, int *W, int *H) {
    // samples per line, and lines. 4 samples per carrier cycle (4.4336 MHz), so 2.5 per pixel in a 128K (7.0938 MHz) and 2.5335 in a 48K (7 MHz)
    if( pass == 0 ) *W = video.pal_timing == 1 ? w * 5 / 2 : (int)(w * 2.5335f + 0.5f), *H = h;
    else *W = w * 2, *H = h * 2;                // two fields
}

void video_pal_signal(int timing, int odd) { // timing: 1: spectrum 128K, 2: spectrum 48K. odd: frame is odd. see: shaders/pal_encode.fx
    if( video.pal_timing != timing ) video.pal_timing = timing, video.pal_w = 0; // textures have another size
    video.pal_odd = odd && timing == 1; // 311 lines. 48K has 312, an even number
}
bool video_pal_rf(int enabled, int left, int top) { // RF look after PAL. left,top: paper area. returns false if it cannot be done
    enabled = enabled && video.fx == VIDEO_FX_PALTV && (video.api == VIDEO_GPU || video.api == VIDEO_GL);
    if( !enabled ) video.rf_ready = 0;
    video.rf_frame++, video.rf_left = left, video.rf_top = top;
    return video.rf = enabled;
}

// ----------------------------------------------------------------------------- sdl_gpu

static SDL_GPUShader *gpu_shader(const char *name, int is_vertex) {
    SDL_GPUShaderCreateInfo info = {0};
    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(video.dev);
    #define BLOB(NAME,EXT) info.code = NAME##_##EXT, info.code_size = sizeof(NAME##_##EXT)
    #define PICK(NAME) \
        if( formats & SDL_GPU_SHADERFORMAT_DXIL ) { BLOB(NAME,dxil); info.format = SDL_GPU_SHADERFORMAT_DXIL; info.entrypoint = "main"; } \
        else if( formats & SDL_GPU_SHADERFORMAT_MSL ) { BLOB(NAME,msl); info.format = SDL_GPU_SHADERFORMAT_MSL; info.entrypoint = "main0"; } \
        else { BLOB(NAME,spv); info.format = SDL_GPU_SHADERFORMAT_SPIRV; info.entrypoint = "main"; }
    /**/ if( is_vertex )            { PICK(present_vert) }
    else if( !strcmp(name, "crt") ) { PICK(crt_frag) }
    else if( !strcmp(name, "pal_encode") ) { PICK(pal_encode_frag) }
    else if( !strcmp(name, "pal_decode") ) { PICK(pal_decode_frag) }
    else if( !strcmp(name, "rf") )  { PICK(rf_frag) }
    else if( !strcmp(name, "pulp") ) { PICK(pulp_frag) }
    else                            { PICK(plain_frag) }
    #undef PICK
    #undef BLOB
    info.stage = is_vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_uniform_buffers = 1;
    info.num_samplers = !is_vertex;
    return SDL_CreateGPUShader(video.dev, &info);
}

static SDL_GPUGraphicsPipeline *gpu_pipeline(const char *name, SDL_GPUTextureFormat format, int blend) {
    SDL_GPUShader *vs = gpu_shader(name, 1), *fs = gpu_shader(name, 0);
    SDL_GPUGraphicsPipeline *pipeline = NULL;
    if( vs && fs ) {
        SDL_GPUColorTargetDescription target = {0};
        target.format = format;
        if( blend == 2 ) { // average
            target.blend_state.enable_blend = true;
            target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            target.blend_state.src_color_blendfactor = target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_CONSTANT_COLOR; // 0.5
            target.blend_state.dst_color_blendfactor = target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR;
        }
        else if( blend ) { // premultiplied alpha
            target.blend_state.enable_blend = true;
            target.blend_state.color_blend_op = target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            target.blend_state.src_color_blendfactor = target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            target.blend_state.dst_color_blendfactor = target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        }
        SDL_GPUGraphicsPipelineCreateInfo info = {0};
        info.vertex_shader = vs;
        info.fragment_shader = fs;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        pipeline = SDL_CreateGPUGraphicsPipeline(video.dev, &info);
    }
    if( vs ) SDL_ReleaseGPUShader(video.dev, vs);
    if( fs ) SDL_ReleaseGPUShader(video.dev, fs);
    return pipeline;
}

static void gpu_close() {
    if( !video.dev ) return;
    SDL_WaitForGPUIdle(video.dev);
    for( int i = 0; i < VIDEO_FX_USER; ++i )
    if( video.pipelines[i] && (i != VIDEO_FX_PALTV) ) SDL_ReleaseGPUGraphicsPipeline(video.dev, video.pipelines[i]);
    for( int i = 0; i < 2; ++i ) {
        if( video.pal_pipelines[i] ) SDL_ReleaseGPUGraphicsPipeline(video.dev, video.pal_pipelines[i]);
        if( video.pal_tex[i] ) SDL_ReleaseGPUTexture(video.dev, video.pal_tex[i]);
        if( video.rf_pipelines[i] ) SDL_ReleaseGPUGraphicsPipeline(video.dev, video.rf_pipelines[i]);
        if( video.rf_tex[i] ) SDL_ReleaseGPUTexture(video.dev, video.rf_tex[i]);
    }
    if( video.layer_pipeline ) SDL_ReleaseGPUGraphicsPipeline(video.dev, video.layer_pipeline);
    if( video.layer_crt ) SDL_ReleaseGPUGraphicsPipeline(video.dev, video.layer_crt);
    for( int i = 0; i < 2; ++i ) {
        if( video.layers[i].tex ) SDL_ReleaseGPUTexture(video.dev, video.layers[i].tex);
        if( video.layers[i].upload ) SDL_ReleaseGPUTransferBuffer(video.dev, video.layers[i].upload);
    }
    if( video.cap_tex ) SDL_ReleaseGPUTexture(video.dev, video.cap_tex);
    if( video.cap_download ) SDL_ReleaseGPUTransferBuffer(video.dev, video.cap_download);
    if( video.tex ) SDL_ReleaseGPUTexture(video.dev, video.tex);
    if( video.upload ) SDL_ReleaseGPUTransferBuffer(video.dev, video.upload);
    if( video.sampler ) SDL_ReleaseGPUSampler(video.dev, video.sampler);
    SDL_ReleaseWindowFromGPUDevice(video.dev, video.win);
    SDL_DestroyGPUDevice(video.dev);
}

static bool gpu_open() {
    SDL_GPUShaderFormat formats = SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_DXIL|SDL_GPU_SHADERFORMAT_MSL;
    #ifdef _WIN32 // vulkan first. sdl would rather go for d3d12. see also SDL_GPU_DRIVER environment variable
    if( !SDL_GetHint(SDL_HINT_GPU_DRIVER) ) video.dev = SDL_CreateGPUDevice(formats, false, "vulkan");
    #endif
    if( !video.dev ) video.dev = SDL_CreateGPUDevice(formats, false, NULL);
    if( !video.dev ) return false;
    printf("video: %s\n", SDL_GetGPUDeviceDriver(video.dev));
    if( !SDL_ClaimWindowForGPUDevice(video.dev, video.win) ) { SDL_DestroyGPUDevice(video.dev); return false; }

    // emulator has its own pace (50 Hz, or full speed while loading), so never wait for the monitor
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
    if( SDL_WindowSupportsGPUPresentMode(video.dev, video.win, SDL_GPU_PRESENTMODE_MAILBOX) ) mode = SDL_GPU_PRESENTMODE_MAILBOX;
    else
    if( SDL_WindowSupportsGPUPresentMode(video.dev, video.win, SDL_GPU_PRESENTMODE_IMMEDIATE) ) mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
    SDL_SetGPUSwapchainParameters(video.dev, video.win, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);

    SDL_GPUSamplerCreateInfo info = {0};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    video.sampler = SDL_CreateGPUSampler(video.dev, &info);
    SDL_GPUTextureFormat screen = video.format = SDL_GetGPUSwapchainTextureFormat(video.dev, video.win);
    video.pipelines[VIDEO_FX_PLAIN] = gpu_pipeline("plain", screen, 0);
    video.pipelines[VIDEO_FX_PALTV] = // same screen, but signal gets there in another way
    video.pipelines[VIDEO_FX_CRT] = gpu_pipeline("crt", screen, 0);
    video.pipelines[VIDEO_FX_PULP] = gpu_pipeline("pulp", screen, 0);
    video.pal_pipelines[0] = gpu_pipeline("pal_encode", SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT, 0);
    video.pal_pipelines[1] = gpu_pipeline("pal_decode", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 0);
    video.rf_pipelines[0] = gpu_pipeline("rf", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 0);
    video.rf_pipelines[1] = gpu_pipeline("rf", SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, 2);
    video.layer_pipeline = gpu_pipeline("plain", screen, 1);
    video.layer_crt = gpu_pipeline("crt", screen, 1);
    if( video.sampler && video.pipelines[VIDEO_FX_PLAIN] && video.pipelines[VIDEO_FX_CRT] ) return true;

    gpu_close();
    return false;
}

static void gpu_draw(SDL_GPUCommandBuffer *cmd, SDL_GPUGraphicsPipeline *pipeline, SDL_GPUTexture *from, SDL_GPUTexture *to, const float rect[4], const struct video_params *params) {
    SDL_GPUColorTargetInfo target = {0};
    target.texture = to;
    target.clear_color = (SDL_FColor){ params->background[0], params->background[1], params->background[2], 1 };
    target.load_op = pipeline == video.layer_pipeline || pipeline == video.layer_crt || pipeline == video.rf_pipelines[1] ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    target.store_op = SDL_GPU_STOREOP_STORE;
    target.cycle = to == video.pal_tex[0] || to == video.pal_tex[1];
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &target, 1, NULL);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_SetGPUBlendConstants(pass, (SDL_FColor){ 0.5f, 0.5f, 0.5f, 0.5f });
    SDL_GPUTextureSamplerBinding bind = {0}; bind.texture = from; bind.sampler = video.sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &bind, 1);
    SDL_PushGPUVertexUniformData(cmd, 0, rect, sizeof(float) * 4);
    SDL_PushGPUFragmentUniformData(cmd, 0, params->parameters, sizeof(float) * 8);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

static bool gpu_pal_ready(int w, int h) { // intermediate textures
    if( !video.pal_pipelines[0] || !video.pal_pipelines[1] ) return false;
    if( video.pal_w != w || video.pal_h != h ) {
        for( int i = 0; i < 2; ++i ) {
            if( video.pal_tex[i] ) SDL_ReleaseGPUTexture(video.dev, video.pal_tex[i]);
            int W, H; pal_size(i, w, h, &W, &H);
            SDL_GPUTextureCreateInfo tex = {0};
            tex.type = SDL_GPU_TEXTURETYPE_2D;
            tex.format = i ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
            tex.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            tex.width = W, tex.height = H, tex.layer_count_or_depth = 1, tex.num_levels = 1;
            video.pal_tex[i] = SDL_CreateGPUTexture(video.dev, &tex);
            if( i ) for( int k = 0; k < 2; ++k ) {
                if( video.rf_tex[k] ) SDL_ReleaseGPUTexture(video.dev, video.rf_tex[k]);
                video.rf_tex[k] = SDL_CreateGPUTexture(video.dev, &tex);
            }
        }
        video.rf_ready = 0;
        video.pal_w = w, video.pal_h = h;
    }
    return video.pal_tex[0] && video.pal_tex[1];
}

static bool gpu_upload(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture **tex, SDL_GPUTransferBuffer **upload, int *tex_w, int *tex_h, const void *pixels, int w, int h) {
    if( w != *tex_w || h != *tex_h ) {
        if( *tex ) SDL_ReleaseGPUTexture(video.dev, *tex);
        if( *upload ) SDL_ReleaseGPUTransferBuffer(video.dev, *upload);
        SDL_GPUTextureCreateInfo info = {0};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = w, info.height = h, info.layer_count_or_depth = 1, info.num_levels = 1;
        *tex = SDL_CreateGPUTexture(video.dev, &info);
        SDL_GPUTransferBufferCreateInfo buf = {0};
        buf.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        buf.size = w * h * 4;
        *upload = SDL_CreateGPUTransferBuffer(video.dev, &buf);
        *tex_w = w, *tex_h = h;
    }
    void *map = *tex && *upload ? SDL_MapGPUTransferBuffer(video.dev, *upload, true) : NULL;
    if( !map ) { *tex_w = *tex_h = 0; return false; }
    memcpy(map, pixels, w * h * 4), SDL_UnmapGPUTransferBuffer(video.dev, *upload);

    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureTransferInfo src = {0}; src.transfer_buffer = *upload; src.pixels_per_row = w; src.rows_per_layer = h;
    SDL_GPUTextureRegion dst = {0}; dst.texture = *tex; dst.w = w, dst.h = h, dst.d = 1;
    SDL_UploadToGPUTexture(copy, &src, &dst, true);
    SDL_EndGPUCopyPass(copy);
    return true;
}

static bool gpu_capture(SDL_GPUCommandBuffer *cmd) { // size has changed: textures are made again. returns false if it cannot be done
    if( !video.cap_w || video.cap_tex ) return video.cap_w && video.cap_download;
    SDL_GPUTextureCreateInfo info = {0};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = video.format; // same pipelines
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.width = video.cap_w, info.height = video.cap_h, info.layer_count_or_depth = 1, info.num_levels = 1;
    video.cap_tex = SDL_CreateGPUTexture(video.dev, &info);
    SDL_GPUTransferBufferCreateInfo buf = {0};
    buf.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    buf.size = video.cap_w * video.cap_h * 4;
    if( video.cap_tex ) video.cap_download = SDL_CreateGPUTransferBuffer(video.dev, &buf);
    return !!video.cap_download;
}
static void gpu_captured(SDL_GPUCommandBuffer *cmd) { // submits, and waits for the picture
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if( !fence ) return;
    SDL_WaitForGPUFences(video.dev, true, &fence, 1), SDL_ReleaseGPUFence(video.dev, fence);
    const byte *from = SDL_MapGPUTransferBuffer(video.dev, video.cap_download, false);
    if( !from ) return;
    int bgra = video.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, r = bgra ? 2 : 0;
    for( byte *to = video.cap, *end = to + video.cap_w * video.cap_h * 4; to < end; to += 4, from += 4 )
        to[0] = from[r], to[1] = from[1], to[2] = from[2-r], to[3] = 255;
    SDL_UnmapGPUTransferBuffer(video.dev, video.cap_download);
    video.cap_ready = 1;
}

static void gpu_layers(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *to, const struct video_params *params) {
    for( int i = 0; i < 2; ++i ) {
        struct video_layer *l = &video.layers[i];
        if( !l->pixels || l->dirty || !video.layer_pipeline ) continue;
        struct video_params p;
        gpu_draw(cmd, layer_params(i, params, &p) && video.layer_crt ? video.layer_crt : video.layer_pipeline, l->tex, to, l->pos, &p);
    }
}

static void gpu_present(const void *pixels, int w, int h, const float rect[4], const struct video_params *params) {
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(video.dev);
    if( !cmd ) return;

    // no swapchain (window is minimized, or GPU is still busy with previous frames): skip frame
    SDL_GPUTexture *screen = NULL;
    if( !SDL_AcquireGPUSwapchainTexture(cmd, video.win, &screen, NULL, NULL) || !screen ) { SDL_SubmitGPUCommandBuffer(cmd); return; }

    if( !gpu_upload(cmd, &video.tex, &video.upload, &video.tex_w, &video.tex_h, pixels, w, h) ) { SDL_SubmitGPUCommandBuffer(cmd); return; }
    for( int i = 0; i < 2; ++i ) { // uploaded only when they change
        struct video_layer *l = &video.layers[i];
        if( l->pixels && l->dirty ) l->dirty = !gpu_upload(cmd, &l->tex, &l->upload, &l->tex_w, &l->tex_h, l->pixels, l->w, l->h);
    }

    SDL_GPUTexture *from = video.tex;
    struct video_params last = *params;
    if( video.fx == VIDEO_FX_PALTV && gpu_pal_ready(w, h) ) for( int i = 0; i < 2; ++i ) {
        const float all[4] = { -1, 1, 1, -1 };
        int W, H; pal_size(i, w, h, &W, &H);
        struct video_params p = *params; p.parameters[2] = video.pal_odd, p.parameters2[2] = W, p.parameters2[3] = video.pal_timing;
        gpu_draw(cmd, video.pal_pipelines[i], from, video.pal_tex[i], all, &p);
        from = video.pal_tex[i], last.parameters2[1] = 0.7f / 0.9f; // smooth. see: crt.fx
        if( i && video.rf && video.rf_pipelines[0] && video.rf_pipelines[1] && video.rf_tex[0] && video.rf_tex[1] ) {
            struct video_params q = {{ video.rf_left, video.rf_top, video.rf_frame }};
            gpu_draw(cmd, video.rf_pipelines[!!video.rf_ready], from, video.rf_tex[0], all, &q);
            q.parameters2[3] = 1;
            gpu_draw(cmd, video.rf_pipelines[0], video.rf_tex[0], video.rf_tex[1], all, &q);
            from = video.rf_tex[1], video.rf_ready = 1;
        }
    }
    gpu_draw(cmd, video.pipelines[video.pipelines[video.fx] ? video.fx : VIDEO_FX_PLAIN], from, screen, rect, &last);
    gpu_layers(cmd, screen, params);
    if( gpu_capture(cmd) ) {
        gpu_draw(cmd, video.pipelines[video.pipelines[video.fx] ? video.fx : VIDEO_FX_PLAIN], from, video.cap_tex, rect, &last);
        if( video.cap_layers ) gpu_layers(cmd, video.cap_tex, params);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion src = {0}; src.texture = video.cap_tex; src.w = video.cap_w, src.h = video.cap_h, src.d = 1;
        SDL_GPUTextureTransferInfo dst = {0}; dst.transfer_buffer = video.cap_download; dst.pixels_per_row = video.cap_w; dst.rows_per_layer = video.cap_h;
        SDL_DownloadFromGPUTexture(copy, &src, &dst);
        SDL_EndGPUCopyPass(copy);
        gpu_captured(cmd);
    }
    else SDL_SubmitGPUCommandBuffer(cmd);
}

// ----------------------------------------------------------------------------- opengl

#define VIDEO_GL_FUNCS(X) \
    X(void,     ActiveTexture,      (GLenum)) \
    X(void,     AttachShader,       (GLuint,GLuint)) \
    X(void,     BindFramebuffer,    (GLenum,GLuint)) \
    X(void,     BindTexture,        (GLenum,GLuint)) \
    X(void,     BindVertexArray,    (GLuint)) \
    X(void,     BlendColor,         (GLfloat,GLfloat,GLfloat,GLfloat)) \
    X(void,     BlendFunc,          (GLenum,GLenum)) \
    X(void,     Clear,              (GLbitfield)) \
    X(void,     ClearColor,         (GLfloat,GLfloat,GLfloat,GLfloat)) \
    X(void,     CompileShader,      (GLuint)) \
    X(GLuint,   CreateProgram,      (void)) \
    X(void,     Disable,            (GLenum)) \
    X(void,     Enable,             (GLenum)) \
    X(GLuint,   CreateShader,       (GLenum)) \
    X(void,     DeleteProgram,      (GLuint)) \
    X(void,     DeleteShader,       (GLuint)) \
    X(void,     DrawArrays,         (GLenum,GLint,GLsizei)) \
    X(void,     FramebufferTexture2D, (GLenum,GLenum,GLenum,GLuint,GLint)) \
    X(void,     GenFramebuffers,    (GLsizei,GLuint*)) \
    X(void,     GenTextures,        (GLsizei,GLuint*)) \
    X(void,     GenVertexArrays,    (GLsizei,GLuint*)) \
    X(void,     GetProgramInfoLog,  (GLuint,GLsizei,GLsizei*,char*)) \
    X(void,     GetProgramiv,       (GLuint,GLenum,GLint*)) \
    X(void,     GetShaderInfoLog,   (GLuint,GLsizei,GLsizei*,char*)) \
    X(void,     GetShaderiv,        (GLuint,GLenum,GLint*)) \
    X(GLint,    GetUniformLocation, (GLuint,const char*)) \
    X(void,     LinkProgram,        (GLuint)) \
    X(void,     ReadPixels,         (GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)) \
    X(void,     ShaderSource,       (GLuint,GLsizei,const char*const*,const GLint*)) \
    X(void,     TexImage2D,         (GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
    X(void,     TexParameteri,      (GLenum,GLenum,GLint)) \
    X(void,     Uniform1i,          (GLint,GLint)) \
    X(void,     Uniform4fv,         (GLint,GLsizei,const GLfloat*)) \
    X(void,     UseProgram,         (GLuint)) \
    X(void,     Viewport,           (GLint,GLint,GLsizei,GLsizei))

static struct {
    #define X(RET,NAME,ARGS) RET (APIENTRY *NAME) ARGS;
    VIDEO_GL_FUNCS(X)
    #undef X
} gl;

static unsigned gl_program(const char *fx) { // returns 0 and sets video.error if shader is invalid
    const char *vs_src[] = {
        "#version 330 core\n"
        "out vec2 uv;\n"
        "uniform vec4 rect;\n"
        "void main() {\n"
        "    uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
        "    gl_Position = vec4(mix(rect.xy, rect.zw, uv), 0.0, 1.0);\n"
        "}\n" };
    const char *fs_src[] = {
        "#version 330 core\n"
        "in vec2 uv;\n"
        "out vec4 color;\n"
        "uniform sampler2D image;\n"
        "uniform vec4 parameters;\n"
        "uniform vec4 parameters2;\n"
        "void fxShader(out vec4 color, in vec2 coord);\n"
        "void main() { fxShader(color, uv); }\n"
        "#line 1\n", fx };

    GLint ok = 0;
    GLuint vs = gl.CreateShader(GL_VERTEX_SHADER), fs = gl.CreateShader(GL_FRAGMENT_SHADER), program = gl.CreateProgram();
    gl.ShaderSource(vs, 1, vs_src, NULL); gl.CompileShader(vs);
    gl.ShaderSource(fs, 2, fs_src, NULL); gl.CompileShader(fs);
    gl.GetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if( !ok ) gl.GetShaderInfoLog(fs, sizeof(video.error), NULL, video.error);
    else {
        gl.AttachShader(program, vs); gl.AttachShader(program, fs); gl.LinkProgram(program);
        gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
        if( !ok ) gl.GetProgramInfoLog(program, sizeof(video.error), NULL, video.error);
    }
    gl.DeleteShader(vs);
    gl.DeleteShader(fs);
    if( !ok ) gl.DeleteProgram(program), program = 0;
    return program;
}

static void gl_attributes() { // to be called before window creation
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG); // macos
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
}

static void gl_close() {
    if( video.ctx ) SDL_GL_DestroyContext(video.ctx);
}

static bool gl_open() {
    video.ctx = SDL_GL_CreateContext(video.win);
    if( !video.ctx ) return false;
    SDL_GL_SetSwapInterval(0);

    bool ok = true;
    #define X(RET,NAME,ARGS) *(SDL_FunctionPointer*)&gl.NAME = SDL_GL_GetProcAddress("gl" #NAME), ok = ok && gl.NAME;
    VIDEO_GL_FUNCS(X)
    #undef X
    if( ok ) {
        gl.GenVertexArrays(1, &video.gl_vao);
        gl.GenTextures(1, &video.gl_tex);
        gl.GenTextures(2, video.gl_pal_tex);
        gl.GenFramebuffers(2, video.gl_pal_fbo);
        gl.GenTextures(2, video.gl_rf_tex);
        gl.GenFramebuffers(2, video.gl_rf_fbo);
        video.gl_programs[VIDEO_FX_PLAIN] = gl_program(plain_fx);
        video.gl_programs[VIDEO_FX_PALTV] = // same screen, but signal gets there in another way
        video.gl_programs[VIDEO_FX_CRT] = gl_program(crt_fx);
        video.gl_programs[VIDEO_FX_PULP] = gl_program(pulp_fx);
        video.gl_pal_programs[0] = gl_program(pal_encode_fx);
        video.gl_pal_programs[1] = gl_program(pal_decode_fx);
        video.gl_rf_program = gl_program(rf_fx);
        ok = video.gl_programs[VIDEO_FX_PLAIN] && video.gl_programs[VIDEO_FX_CRT];
    }
    if( !ok ) gl_close();
    return ok;
}

static void gl_texture(unsigned tex, int internal, int w, int h, int format, int type, const void *pixels) {
    gl.BindTexture(GL_TEXTURE_2D, tex);
    gl.TexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, pixels);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void gl_draw(unsigned program, unsigned from, const float rect[4], const struct video_params *params) {
    gl.UseProgram(program);
    gl.BindTexture(GL_TEXTURE_2D, from);
    gl.Uniform1i(gl.GetUniformLocation(program, "image"), 0);
    gl.Uniform4fv(gl.GetUniformLocation(program, "rect"), 1, rect);
    gl.Uniform4fv(gl.GetUniformLocation(program, "parameters"), 1, params->parameters);
    gl.Uniform4fv(gl.GetUniformLocation(program, "parameters2"), 1, params->parameters2);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static void gl_layers(const struct video_params *params, int flip) {
    for( int i = 0; i < 2; ++i ) {
        struct video_layer *l = &video.layers[i];
        if( !l->pixels ) continue;
        struct video_params p; bool crt = layer_params(i, params, &p);
        if( !l->gl_tex ) gl.GenTextures(1, &l->gl_tex), l->dirty = 1;
        if( l->dirty ) gl_texture(l->gl_tex, GL_RGBA8, l->w, l->h, GL_RGBA, GL_UNSIGNED_BYTE, l->pixels), l->dirty = 0;
        const float pos[4] = { l->pos[0], flip ? -l->pos[1] : l->pos[1], l->pos[2], flip ? -l->pos[3] : l->pos[3] };
        gl.Enable(GL_BLEND);
        gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        gl_draw(video.gl_programs[crt ? VIDEO_FX_CRT : VIDEO_FX_PLAIN], l->gl_tex, pos, &p);
        gl.Disable(GL_BLEND);
    }
}

static void gl_present(const void *pixels, int w, int h, const float rect[4], const struct video_params *params) {
    int win_w, win_h; SDL_GetWindowSizeInPixels(video.win, &win_w, &win_h);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.BindVertexArray(video.gl_vao);
    gl_texture(video.gl_tex, GL_RGBA8, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);

    unsigned from = video.gl_tex;
    struct video_params last = *params;
    if( video.fx == VIDEO_FX_PALTV && video.gl_pal_programs[0] && video.gl_pal_programs[1] ) for( int i = 0; i < 2; ++i ) {
        const float all[4] = { -1, -1, 1, 1 }; // first row of a texture is at the bottom in here
        int W, H; pal_size(i, w, h, &W, &H);
        if( video.pal_w != w || video.pal_h != h ) {
            gl_texture(video.gl_pal_tex[i], i ? GL_RGBA8 : GL_RG16F, W, H, i ? GL_RGBA : GL_RG, i ? GL_UNSIGNED_BYTE : GL_FLOAT, NULL);
            gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_pal_fbo[i]);
            gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, video.gl_pal_tex[i], 0);
            if( i ) for( int k = 0; k < 2; ++k ) {
                gl_texture(video.gl_rf_tex[k], GL_RGBA8, W, H, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
                gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_rf_fbo[k]);
                gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, video.gl_rf_tex[k], 0);
            }
            if( i ) video.pal_w = w, video.pal_h = h, video.rf_ready = 0;
        }
        struct video_params p = *params; p.parameters[2] = video.pal_odd, p.parameters2[2] = W, p.parameters2[3] = video.pal_timing;
        gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_pal_fbo[i]);
        gl.Viewport(0, 0, W, H);
        gl_draw(video.gl_pal_programs[i], from, all, &p);
        from = video.gl_pal_tex[i], last.parameters2[1] = 0.7f / 0.9f; // smooth. see: crt.fx
        if( i && video.rf && video.gl_rf_program ) {
            struct video_params q = {{ video.rf_left, video.rf_top, video.rf_frame }};
            gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_rf_fbo[0]);
            if( video.rf_ready ) {
                gl.Enable(GL_BLEND);
                gl.BlendColor(0.5f, 0.5f, 0.5f, 0.5f);
                gl.BlendFunc(0x8001/*GL_CONSTANT_COLOR*/, 0x8002/*GL_ONE_MINUS_CONSTANT_COLOR*/);
            }
            gl_draw(video.gl_rf_program, from, all, &q);
            gl.Disable(GL_BLEND);
            q.parameters2[3] = 1;
            gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_rf_fbo[1]);
            gl_draw(video.gl_rf_program, video.gl_rf_tex[0], all, &q);
            from = video.gl_rf_tex[1], video.rf_ready = 1;
        }
    }

    if( video.cap_w ) {
        if( !video.gl_cap_fbo ) gl.GenTextures(1, &video.gl_cap_tex), gl.GenFramebuffers(1, &video.gl_cap_fbo);
        gl_texture(video.gl_cap_tex, GL_RGBA8, video.cap_w, video.cap_h, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        gl.BindFramebuffer(GL_FRAMEBUFFER, video.gl_cap_fbo);
        gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, video.gl_cap_tex, 0);
        gl.Viewport(0, 0, video.cap_w, video.cap_h);
        const float flip[4] = { rect[0], -rect[1], rect[2], -rect[3] }; // first row of a texture is at the bottom in here
        gl_draw(video.gl_programs[video.gl_programs[video.fx] ? video.fx : VIDEO_FX_PLAIN], from, flip, &last);
        if( video.cap_layers ) gl_layers(params, 1);
        gl.ReadPixels(0, 0, video.cap_w, video.cap_h, GL_RGBA, GL_UNSIGNED_BYTE, video.cap);
        for( int i = 3; i < video.cap_w * video.cap_h * 4; i += 4 ) video.cap[i] = 255;
        video.cap_ready = 1;
    }

    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl.Viewport(0, 0, win_w, win_h);
    gl.ClearColor(params->background[0], params->background[1], params->background[2], 1);
    gl.Clear(GL_COLOR_BUFFER_BIT);
    gl_draw(video.gl_programs[video.gl_programs[video.fx] ? video.fx : VIDEO_FX_PLAIN], from, rect, &last);
    gl_layers(params, 0);
    SDL_GL_SwapWindow(video.win);
}

// ----------------------------------------------------------------------------- software

static void soft_present(const void *pixels, int w, int h, const float rect[4], const struct video_params *params) {
    SDL_Surface *screen = SDL_GetWindowSurface(video.win);
    SDL_Surface *image = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, (void*)pixels, w * 4);
    if( screen && image ) {
        SDL_Rect r;
        r.x = floorf((rect[0] + 1) * 0.5f * screen->w + 0.5f), r.w = (rect[2] - rect[0]) * 0.5f * screen->w + 0.5f;
        r.y = floorf((1 - rect[1]) * 0.5f * screen->h + 0.5f), r.h = (rect[1] - rect[3]) * 0.5f * screen->h + 0.5f;
        SDL_SetSurfaceBlendMode(image, SDL_BLENDMODE_NONE);
        SDL_ClearSurface(screen, params->background[0], params->background[1], params->background[2], 1);
        SDL_BlitSurfaceScaled(image, NULL, screen, &r, SDL_SCALEMODE_NEAREST);
        for( int i = 0; i < 2; ++i ) {
            struct video_layer *l = &video.layers[i];
            SDL_Surface *layer = l->pixels ? SDL_CreateSurfaceFrom(l->w, l->h, SDL_PIXELFORMAT_RGBA32, (void*)l->pixels, l->w * 4) : NULL;
            if( !layer ) continue;
            const float *p = l->pos;
            r.x = (p[0] + 1) * 0.5f * screen->w + 0.5f, r.w = (p[2] - p[0]) * 0.5f * screen->w + 0.5f;
            r.y = (1 - p[1]) * 0.5f * screen->h + 0.5f, r.h = (p[1] - p[3]) * 0.5f * screen->h + 0.5f;
            SDL_SetSurfaceBlendMode(layer, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
            SDL_BlitSurfaceScaled(layer, NULL, screen, &r, i == VIDEO_SPRITE ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
            SDL_DestroySurface(layer);
        }
        SDL_UpdateWindowSurface(video.win);
    }
    SDL_DestroySurface(image);
}

// ----------------------------------------------------------------------------- pal tv, in cpu. only for VIDEO_SOFT

static int SDLCALL paltv_band(void *arg) {
    struct paltv_job { struct PAL_CRT *tv; int noise, field, from, to, rc; } *j = arg;
    return j->rc = pal_demod_band(j->tv, j->noise, j->field, j->from, j->to), 0;
}

static void paltv_bands(struct PAL_CRT *tv, int noise, int field) { // decodes picture in parallel
    enum { MAX_BANDS = 8 };
    struct paltv_job { struct PAL_CRT *tv; int noise, field, from, to, rc; } jobs[MAX_BANDS];
    SDL_Thread *threads[MAX_BANDS] = {0};
    int n = SDL_clamp(SDL_GetNumLogicalCPUCores(), 1, MAX_BANDS), lines = PAL_LINES;
    for( int i = 0; i < n; ++i ) {
        jobs[i] = (struct paltv_job){ tv, noise, field, PAL_TOP + lines * i / n, PAL_TOP + lines * (i+1) / n };
        if( i ) threads[i] = SDL_CreateThread(paltv_band, "paltv", &jobs[i]);
    }
    paltv_band(&jobs[0]);
    for( int i = 1; i < n; ++i ) if( threads[i] ) SDL_WaitThread(threads[i], NULL); else paltv_band(&jobs[i]);
    tv->hsync = jobs[n-1].rc;
}

static const void *paltv(const void *pixels, int *w, int *h) { // simulates a PAL composite signal, and a TV decoding it
    enum { SCALE = 2, TOP = 5, MARGIN = 20, YOFF = 13 };
    static struct PAL_CRT *tv;
    static unsigned char *out;
    static int tv_w, tv_h;
    static struct PAL_SETTINGS s;
    static Uint64 last, cost;

    // a real signal has a fixed bandwidth, so a wide window would stretch same samples over more pixels, and look blurry.
    // make our lines longer instead (same samples per pixel at any width), and use exactly a line per row.
    int hres = PAL_HRES_STD + ((*w - 384) * 922 / 384 & ~3); hres = SDL_clamp(hres, PAL_HRES_STD, PAL_HRES_MAX);
    int rows = SDL_min(*h, PAL_VRES_MAX - PAL_TOP - MARGIN);
    int vres = (rows + PAL_TOP + MARGIN + 3) & ~3; vres = SDL_clamp(vres, PAL_VRES_STD, PAL_VRES_MAX);

    // overscan: decode the whole signal, then crop it to the picture. also hides sync glitches
    int W = *w * SCALE, H = *h * SCALE;
    int resized = !tv || W != tv_w || H != tv_h;
    pal_hres = hres, pal_vres = vres, pal_rows = rows;
    int outh = PAL_LINES * H / rows, top = TOP * H / rows;
    if( resized ) {
        out = realloc(out, W * (outh + SCALE) * 4); memset(out, 0, W * (outh + SCALE) * 4);
        if( !tv ) tv = calloc(1, sizeof(*tv)), pal_init(tv, W, outh, PAL_PIX_FORMAT_RGBA, out);
        else memset(tv->analog, 0, sizeof(tv->analog)), pal_resize(tv, W, outh, PAL_PIX_FORMAT_RGBA, out), tv->hsync = tv->vsync = 0;
        tv->blend = 1;
        tv->scanlines = 1;
        tv->chroma_correction = 1;
        tv_w = W, tv_h = H;
    }

    // this is expensive, so do not go faster than a real TV. see: accelerated loading
    Uint64 now = SDL_GetTicksNS();
    if( resized || (now - last) > SDL_max(15000000, cost * 3 / 2) ) { // drop fields if cpu is too slow
        last = now;

        s.data = pixels;
        s.format = PAL_PIX_FORMAT_RGBA;
        s.w = *w, s.h = *h;
        s.as_color = 1;
        s.xoffset = -4, s.yoffset = YOFF - (PAL_LINES - rows) / 2;
        s.field++;
        pal_bands = paltv_bands;
        pal_modulate(tv, &s);
        pal_demodulate(tv, 4);

        // decoder needs a few pixels to settle
        for( int y = 0; y < outh; ++y ) {
            unsigned *line = (unsigned*)out + y * W;
            for( int x = 0; x < W/48; ++x ) line[x] = line[W/48];
            for( int x = W - 8; x < W; ++x ) line[x] = line[W-9];
        }
        cost = SDL_GetTicksNS() - now;

    }

    *w = W, *h = H;
    return out + top * W * 4;
}

// ----------------------------------------------------------------------------- api

Uint64 video_window_flags(int api) { // flags needed at window creation
    if( api == VIDEO_GL ) return gl_attributes(), SDL_WINDOW_OPENGL;
    return 0;
}

bool video_open(SDL_Window *win, int api) {
    memset(&video, 0, sizeof(video));
    video.win = win;
    video.api = api;
    if( api == VIDEO_GPU  && gpu_open() ) return true;
    if( api == VIDEO_GL   && gl_open() )  return true;
    if( api == VIDEO_SOFT ) return true;
    video.api = VIDEO_NONE;
    return false;
}

bool video_can_capture() {
    return video.api == VIDEO_GL || (video.api == VIDEO_GPU && (video.format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || video.format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM));
}
void video_capture(int w, int h) { // from now on, every picture is also rendered at this size, as seen in the window. 0: stop. layers are up to video.cap_layers
    if( !video_can_capture() ) w = h = 0;
    if( video.cap_tex ) SDL_ReleaseGPUTexture(video.dev, video.cap_tex), video.cap_tex = NULL;
    if( video.cap_download ) SDL_ReleaseGPUTransferBuffer(video.dev, video.cap_download), video.cap_download = NULL;
    free(video.cap), video.cap = w ? calloc(w * h, 4) : NULL;
    video.cap_w = video.cap ? w : 0, video.cap_h = video.cap ? h : 0, video.cap_ready = 0;
}
const byte *video_captured(int *w, int *h) { // last one, RGBA. NULL if there is none yet
    *w = video.cap_w, *h = video.cap_h;
    return video.cap_ready ? video.cap : NULL;
}

void video_close() {
    free(video.cap), video.cap = NULL, video.cap_w = 0;
    if( video.api == VIDEO_GPU ) gpu_close();
    if( video.api == VIDEO_GL ) gl_close();
    video.api = VIDEO_NONE;
}

int video_needs(int fx) { // api required for given effect, or 0 if any will do
    return fx == VIDEO_FX_USER ? VIDEO_GL : 0;
}

bool video_effect(int fx, const char *user_fx) { // returns false on error, then see video.error
    video.fx = VIDEO_FX_PLAIN;
    video.error[0] = 0;
    if( fx == VIDEO_FX_USER ) {
        if( video.api != VIDEO_GL || !user_fx ) return snprintf(video.error, sizeof(video.error), "OpenGL 3.3 is needed"), false;
        unsigned program = gl_program(user_fx);
        if( !program ) return false;
        if( video.gl_programs[fx] ) gl.DeleteProgram(video.gl_programs[fx]);
        video.gl_programs[fx] = program;
    }
    video.fx = fx;
    return true;
}

void video_present(const void *pixels, int w, int h, const int pos[4], struct video_params params) { // pos: left,top,right,bottom in window pixels
    int win_w, win_h;
    if( !SDL_GetWindowSizeInPixels(video.win, &win_w, &win_h) || win_w <= 0 || win_h <= 0 ) return;
    float rect[4] = { pos[0] * 2.f / win_w - 1, 1 - pos[1] * 2.f / win_h, pos[2] * 2.f / win_w - 1, 1 - pos[3] * 2.f / win_h };

    if( video.api == VIDEO_GPU )  gpu_present(pixels, w, h, rect, &params);
    if( video.api == VIDEO_GL )   gl_present(pixels, w, h, rect, &params);
    if( video.api == VIDEO_SOFT && video.fx == VIDEO_FX_PALTV ) pixels = paltv(pixels, &w, &h);
    if( video.api == VIDEO_SOFT ) soft_present(pixels, w, h, rect, &params);
}

static void video_layer(int i, const void *pixels, int w, int h, float left, float top, float right, float bottom) {
    struct video_layer *l = &video.layers[i];
    int win_w, win_h;
    if( !pixels || !video.win || !SDL_GetWindowSizeInPixels(video.win, &win_w, &win_h) || win_w <= 0 || win_h <= 0 ) { l->pixels = NULL; return; }
    if( l->pixels != pixels || l->w != w || l->h != h || i == VIDEO_OVERLAY ) l->dirty = 1;
    l->pixels = pixels, l->w = w, l->h = h;
    l->pos[0] = left  * 2 / win_w - 1, l->pos[1] = 1 - top    * 2 / win_h;
    l->pos[2] = right * 2 / win_w - 1, l->pos[3] = 1 - bottom * 2 / win_h;
}

// see top of this file
void video_overlay(const void *pixels, int w, int h, float left, float top, float right, float bottom) { video_layer(VIDEO_OVERLAY, pixels, w, h, left, top, right, bottom); }
void video_sprite(const void *pixels, int w, int h, float left, float top, float right, float bottom) { video_layer(VIDEO_SPRITE, pixels, w, h, left, top, right, bottom); }

void video_unwarp(float *u, float *v) { // screen position [0..1] to bitmap position [0..1]. undoes distortion of current effect
    if( (video.fx != VIDEO_FX_CRT && video.fx != VIDEO_FX_PALTV) || video.api == VIDEO_SOFT ) return;
    const float CURVATURE = 8.2f; // must match value in shaders/crt.fx
    float x = *u * 2 - 1, y = *v * 2 - 1;
    float offx = y / CURVATURE, offy = x / CURVATURE;
    *u = (x + x * offx * offx) * 0.5f + 0.5f;
    *v = (y + y * offy * offy) * 0.5f + 0.5f;
}
