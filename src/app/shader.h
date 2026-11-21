// user shaders (.fx). last one in use is kept in .Spectral/ folder

void app_apply_shader();

char *shader = 0;

int load_shaderbin(const char *data, int size) {
    if( data && size ) {
        if( strstr(data, " fxShader(") ) {
            if( writefile(".Spectral/Spectral.fx", data, size) ) {
                if( shader ) free(shader), shader = NULL;
                shader = malloc(size+1);
                memcpy(shader, data, size), shader[size] = 0;
                return 1;
            }
        }
    }
    return 0;
}

int load_shader(const char *filename) {
    int size; char *data = readfile(filename, &size);
    if( data ) {
        int rc = load_shaderbin(data, size);
        free(data);
        return rc;
    }
    return 0;
}
