// http downloads.
// - servers get to know who we are, and they can tell us to stop. see: gallery/zx_fetch.h
// - every step has a time limit, so nobody waits forever for a server that does not answer.

#define DOWNLOAD_AGENT "Spectral/2.0 (+https://github.com/r-lyeh/Spectral)"

enum { DOWNLOAD_CONNECT_SECS = 8, DOWNLOAD_READ_SECS = 15, DOWNLOAD_TOTAL_SECS = 90 };

#ifdef _WIN32
#include <wininet.h>
#pragma comment(lib,"wininet")

char* download_status( const char *url, int *len, int *status ) { // must free() after use. status: http code, or 0 if there was no answer
    char *ptr = 0; int cap = 0, ok = 0;
    *status = 0;

    if( DEV ) printf("queue down %s\n", url);

    char escaped[1024], *q = escaped;
    for( const char *p = url; *p && q < escaped + sizeof(escaped) - 4; ++p ) {
        if( *p == '+' ) *q++ = '%', *q++ = '2', *q++ = 'B';
        else *q++ = *p;
    }
    *q = '\0';

    char buffer[4096];
    DWORD bufsz = sizeof(buffer);
    if( !InternetCanonicalizeUrlA(escaped, buffer, &bufsz, 0) ) return NULL;

    HINTERNET session = InternetOpenA(DOWNLOAD_AGENT, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if( !session ) return NULL;
    DWORD connect_ms = DOWNLOAD_CONNECT_SECS * 1000, read_ms = DOWNLOAD_READ_SECS * 1000, retries = 1, conns = 8;
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_TIMEOUT, &connect_ms, sizeof(DWORD));
    InternetSetOptionA(session, INTERNET_OPTION_SEND_TIMEOUT, &read_ms, sizeof(DWORD));
    InternetSetOptionA(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &read_ms, sizeof(DWORD));
    InternetSetOptionA(session, INTERNET_OPTION_CONNECT_RETRIES, &retries, sizeof(DWORD));
    // there are 2 connections per server by default: a couple of slow ones would block all the others
    InternetSetOptionA(NULL, 73/*INTERNET_OPTION_MAX_CONNS_PER_SERVER*/, &conns, sizeof(DWORD));
    InternetSetOptionA(NULL, 74/*INTERNET_OPTION_MAX_CONNS_PER_1_0_SERVER*/, &conns, sizeof(DWORD));

    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI | (strncmp(buffer, "https", 5) ? 0 : INTERNET_FLAG_SECURE);
    HINTERNET request = InternetOpenUrlA(session, buffer, NULL, 0, flags, 0);
    if( request ) {
        DWORD code = 0, size = sizeof(code), index = 0, count = 0;
        if( HttpQueryInfoA(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &size, &index) ) *status = code;
        ULONGLONG until = time_ns() + DOWNLOAD_TOTAL_SECS * 1000000000ull;
        if( code == 200 )
        while( (ok = !!InternetReadFile(request, buffer, sizeof(buffer), &count)) && count > 0 ) {
            if( time_ns() > until ) { ok = 0; break; }
            ptr = realloc(ptr, cap + count);
            memcpy(ptr + cap, buffer, count), cap += count;
        }
        if( code == 200 && !ok ) *status = 0; // interrupted
        InternetCloseHandle(request);
    }
    InternetCloseHandle(session);

    if( !ok || !cap ) { free(ptr); return NULL; }
    if( len ) *len = cap;
    return ptr;
}

#elif 1

char* download_status( const char *url, int *len, int *status ) { // must free() after use. status: http code, or 0 if there was no answer
    *status = 0;

    char safe[1024], *q = safe; // it goes between quotes
    for( const char *p = url; *p && q < safe + sizeof(safe) - 4; ++p ) {
        if( *p == '\'' ) *q++ = '%', *q++ = '2', *q++ = '7';
        else *q++ = *p;
    }
    *q = '\0';

    for( int wget = 0; wget < 2; ++wget ) {
        const char *cmd = wget ?
            va("wget -qO- -U '" DOWNLOAD_AGENT "' --tries=1 --timeout=%d '%s' 2>/dev/null", DOWNLOAD_READ_SECS, safe) :
            va("curl -sL -A '" DOWNLOAD_AGENT "' --connect-timeout %d --speed-limit 1 --speed-time %d --max-time %d -w '%%{http_code}' '%s' 2>/dev/null", DOWNLOAD_CONNECT_SECS, DOWNLOAD_READ_SECS, DOWNLOAD_TOTAL_SECS, safe);

        FILE *fp = popen(cmd, "r"); if( !fp ) continue;
        char *ptr = 0, buffer[4096]; int cap = 0;
        for( int count; (count = fread(buffer, 1, sizeof(buffer), fp)) > 0; ) {
            ptr = realloc(ptr, cap + count);
            memcpy(ptr + cap, buffer, count), cap += count;
        }
        int rc = pclose(fp);

        if( !wget ) {
            if( cap < 3 ) { free(ptr); continue; } // there is no curl in here
            *status = (ptr[cap-3]-'0') * 100 + (ptr[cap-2]-'0') * 10 + (ptr[cap-1]-'0'), cap -= 3; // http code comes last
            if( *status == 200 && rc ) *status = 0; // interrupted
        }
        else *status = !rc && cap ? 200 : rc != -1 && WEXITSTATUS(rc) == 8 ? 404 : 0;

        if( *status != 200 || !cap ) { free(ptr); return NULL; }
        if( len ) *len = cap;
        return ptr;
    }
    return NULL;
}

#else

#define HTTPS_IMPLEMENTATION
#define copy copy2
#include "3rd_https.h"
#undef I
#undef R

int download_file( FILE *out, const char *url ) {
    int ok = false;
    if( out ) for( https_t *h = https_get(url, NULL); h; https_release(h), h = NULL ) {
        while (https_process(h) == HTTPS_STATUS_PENDING)
#ifdef _WIN32
        	Sleep(1); // 1ms
#else
        	usleep(1000); // 1ms
#endif
        printf("fetch status L%d, %d %s\n\n%.*s\n", https_process(h), h->status_code, h->content_type, (int)h->response_size, (char*)h->response_data);
        if(https_process(h) == HTTPS_STATUS_COMPLETED)
        ok = fwrite(h->response_data, h->response_size, 1, out) == 1;
    }
    return ok;
}

#endif

char* download( const char *url, int *len ) { int status; return download_status(url, len, &status); } // must free() after use

void visit(const char *url) {
#ifdef _WIN32
    ShellExecute(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
    return;
#endif
    FILE *f = _popen(va("%s %s", ifdef(win32, "start", ifdef(linux, "xdg-open", "open")), url), "rb");
    if( f ) _pclose(f);
}
