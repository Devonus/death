// runtime.c
#include <microhttpd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

// ---- Route registry ----
typedef struct {
    const char *method;
    const char *path;
    void (*handler)(struct MHD_Connection *conn, const char *url);
} DeathRoute;

#define MAX_ROUTES 64
static DeathRoute routes[MAX_ROUTES];
static int route_count = 0;

void death_route(const char *method, const char *path,
                 void (*handler)(struct MHD_Connection *, const char *)) {
    if (route_count < MAX_ROUTES) {
        routes[route_count].method = method;
        routes[route_count].path = path;
        routes[route_count].handler = handler;
        route_count++;
    }
}

// ---- Dynamic asset registry ----
typedef struct {
    const char *url;
    const unsigned char *data;
    size_t len;
    const char *mime;
} Asset;

#define MAX_ASSETS 256
static Asset assets[MAX_ASSETS];
static int asset_count = 0;

void death_asset_register(const char *url, const void *data, size_t len, const char *mime) {
    if (asset_count < MAX_ASSETS) {
        assets[asset_count].url = url;
        assets[asset_count].data = (const unsigned char *)data;
        assets[asset_count].len = len;
        assets[asset_count].mime = mime;
        asset_count++;
    }
}

static enum MHD_Result serve_asset(struct MHD_Connection *conn, const char *url) {
    for (int i = 0; i < asset_count; i++) {
        if (strcmp(url, assets[i].url) == 0) {
            struct MHD_Response *resp = MHD_create_response_from_buffer(
                assets[i].len, (void *)assets[i].data, MHD_RESPMEM_PERSISTENT);
            MHD_add_response_header(resp, "Content-Type", assets[i].mime);
            MHD_add_response_header(resp, "Cache-Control", "public, max-age=31536000, immutable");
            enum MHD_Result ret = MHD_queue_response(conn, MHD_HTTP_OK, resp);
            MHD_destroy_response(resp);
            return ret;
        }
    }
    return MHD_NO;
}

// ---- Per-request arena ----
#define ARENA_SIZE (64 * 1024)

typedef struct {
    char *mem;
    size_t used;
    size_t cap;
} Arena;

static Arena arena_new(void) {
    Arena a;
    a.mem = malloc(ARENA_SIZE);
    a.used = 0;
    a.cap = ARENA_SIZE;
    return a;
}

static char *arena_alloc(Arena *a, size_t n) {
    if (a->used + n > a->cap) return NULL;
    char *p = a->mem + a->used;
    a->used += n;
    return p;
}

static void arena_free(Arena *a) {
    free(a->mem);
    a->mem = NULL;
    a->used = a->cap = 0;
}

// ---- libmicrohttpd callback ----
static enum MHD_Result answer(void *cls, struct MHD_Connection *conn,
                  const char *url, const char *method,
                  const char *version, const char *upload_data,
                  size_t *upload_data_size, void **req_cls) {
    (void)cls; (void)version; (void)upload_data;
    (void)upload_data_size; (void)req_cls;

    if (serve_asset(conn, url) == MHD_YES) return MHD_YES;

    for (int i = 0; i < route_count; i++) {
        if (strcmp(routes[i].method, method) == 0 &&
            strcmp(routes[i].path, url) == 0) {
            routes[i].handler(conn, url);
            return MHD_YES;
        }
    }

    const char *msg = "Not Found";
    struct MHD_Response *resp = MHD_create_response_from_buffer(
        strlen(msg), (void *)msg, MHD_RESPMEM_PERSISTENT);
    enum MHD_Result ret = MHD_queue_response(conn, MHD_HTTP_NOT_FOUND, resp);
    MHD_destroy_response(resp);
    return ret;
}

// ---- Helper: build a response using a request-scoped arena ----
void death_respond(struct MHD_Connection *conn, const char *body) {
    size_t len = strlen(body);

    Arena *a = malloc(sizeof(Arena));
    *a = arena_new();

    char *copy = arena_alloc(a, len + 1);
    if (!copy) {
        struct MHD_Response *resp = MHD_create_response_from_buffer(
            len, (void *)body, MHD_RESPMEM_PERSISTENT);
        MHD_add_response_header(resp, "Content-Type", "text/html; charset=utf-8");
        MHD_queue_response(conn, MHD_HTTP_OK, resp);
        MHD_destroy_response(resp);
        arena_free(a);
        free(a);
        return;
    }

    memcpy(copy, body, len);
    copy[len] = '\0';

    struct MHD_Response *resp = MHD_create_response_from_buffer(
        len, copy, MHD_RESPMEM_MUST_COPY);
    MHD_add_response_header(resp, "Content-Type", "text/html; charset=utf-8");
    MHD_add_response_header(resp, "Cache-Control", "public, max-age=3600");
    MHD_queue_response(conn, MHD_HTTP_OK, resp);
    MHD_destroy_response(resp);

    arena_free(a);
    free(a);
}

// ---- Signal handling for clean shutdown ----
static volatile sig_atomic_t running = 1;

static void handle_signal(int sig) {
    (void)sig;
    running = 0;
}

// ---- Server startup ----
void death_start(int port) {
    struct MHD_Daemon *daemon = MHD_start_daemon(
        MHD_USE_INTERNAL_POLLING_THREAD, port,
        NULL, NULL, &answer, NULL,
        MHD_OPTION_END
    );
    if (!daemon) {
        fprintf(stderr, "DEATH: failed to start server on port %d\n", port);
        exit(1);
    }

    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    printf("DEATH server listening on :%d\n", port);
    while (running) {
        pause();
    }

    MHD_stop_daemon(daemon);
    printf("DEATH server stopped.\n");
}