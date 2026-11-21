// webcam. camera is on only between camera_open() and camera_close()
//   camera_open(); each frame: if( camera_frame(&pix, &w, &h) ) ...; camera_close();

int  camera_open(void);  // 0 if there is no camera
int  camera_state(void); // -1 permission denied or no camera, 0 waiting for user approval, 1 ready
int  camera_frame(const rgba **pix, int *w, int *h); // 1 if there is a new picture. it is valid until next call. mirrored
void camera_close(void);

static struct { SDL_Camera *cam; rgba *pix; int w, h; } camera;

int camera_open(void) {
    camera_close();
    if( !SDL_WasInit(SDL_INIT_CAMERA) && !SDL_InitSubSystem(SDL_INIT_CAMERA) ) return 0;
    int n = 0, best = 0; SDL_CameraID *ids = SDL_GetCameras(&n);
    if( ids && n > 0 ) {
        for( int i = 0; i < n; ++i ) if( SDL_GetCameraPosition(ids[i]) == SDL_CAMERA_POSITION_FRONT_FACING ) best = i;
        SDL_CameraSpec want = {0}; want.format = SDL_PIXELFORMAT_RGBA32, want.width = 320, want.height = 240, want.framerate_numerator = 15, want.framerate_denominator = 1;
        camera.cam = SDL_OpenCamera(ids[best], &want); // closest one. SDL converts it for us
    }
    SDL_free(ids);
    return !!camera.cam;
}
int camera_state(void) { return camera.cam ? (int)SDL_GetCameraPermissionState(camera.cam) : -1; }
int camera_frame(const rgba **pix, int *w, int *h) {
    Uint64 ts; SDL_Surface *s = camera.cam ? SDL_AcquireCameraFrame(camera.cam, &ts) : NULL;
    if( !s ) return 0;
    SDL_Surface *c = s->format == SDL_PIXELFORMAT_RGBA32 ? s : SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
    if( c ) {
        camera.pix = realloc(camera.pix, c->w * c->h * 4), camera.w = c->w, camera.h = c->h;
        for( int y = 0; y < c->h; ++y ) for( int x = 0; x < c->w; ++x )
            camera.pix[x + y * c->w] = ((const rgba*)((const char*)c->pixels + y * c->pitch))[c->w - 1 - x];
        if( c != s ) SDL_DestroySurface(c);
    }
    SDL_ReleaseCameraFrame(camera.cam, s);
    *pix = camera.pix, *w = camera.w, *h = camera.h;
    return !!c;
}
void camera_close(void) {
    if( camera.cam ) SDL_CloseCamera(camera.cam);
    free(camera.pix); memset(&camera, 0, sizeof(camera));
    if( SDL_WasInit(SDL_INIT_CAMERA) ) SDL_QuitSubSystem(SDL_INIT_CAMERA);
}
