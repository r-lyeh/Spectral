// no distortion. parameters2: x(bloom), y(blur)
void fxShader(out vec4 color, in vec2 uv) {
    // blur
    vec2 tex_size = vec2(textureSize(image, 0));
    uv = mix(floor(uv * tex_size) + 0.5, uv * tex_size, vec2(parameters2.y,parameters2.y)) / tex_size;
    // fetch
    color = texture(image, uv);
    // saturation
    color *= parameters2.x;
}
