#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_ROUTES 32
#define MAX_MIDDLEWARES 16
#define RECV_BUF 8192

typedef enum {
    HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_ANY, HTTP_UNKNOWN
} HttpMethod;

typedef struct {
    const char* key;
    const char* value;
} Header;

typedef struct {
    HttpMethod method;
    char path[256];
    char *body;
    size_t body_len;
    Header headers[32];
    int headers_len;
    int client_fd;
} Request;

typedef struct {
    int client_fd;
} Response;

typedef void (*Handler)(Request* req, Response* res);
typedef int  (*Middleware)(Request* req, Response* res);

typedef struct {
    HttpMethod method;
    char path[256];
    Handler handler;
} Route;

typedef struct {
    Route routes[MAX_ROUTES];
    int route_count;
    Middleware middlewares[MAX_MIDDLEWARES];
    int middleware_count;
    Handler not_found_handler;
} App;

// ---------------- Utilidades ----------------
static HttpMethod parse_method(const char* m) {
    if (!m) return HTTP_UNKNOWN;
    if (strcmp(m, "GET") == 0) return HTTP_GET;
    if (strcmp(m, "POST") == 0) return HTTP_POST;
    if (strcmp(m, "PUT") == 0) return HTTP_PUT;
    if (strcmp(m, "PATCH") == 0) return HTTP_PATCH;
    if (strcmp(m, "DELETE") == 0) return HTTP_DELETE;
    return HTTP_UNKNOWN;
}

static const char* method_str(HttpMethod m) {
    switch (m) {
        case HTTP_GET: return "GET";
        case HTTP_POST: return "POST";
        case HTTP_PUT: return "PUT";
        case HTTP_PATCH: return "PATCH";
        case HTTP_DELETE: return "DELETE";
        case HTTP_ANY: return "ANY";
        default: return "UNKNOWN";
    }
}

static void send_raw(int fd, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, 0);
        if (n <= 0) return;
        sent += (size_t)n;
    }
}

static void send_text(Response* res, int status, const char* status_text, const char* content_type, const char* body) {
    char header[512];
    size_t body_len = body ? strlen(body) : 0;
    int n = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n",
        status, status_text, content_type ? content_type : "text/plain; charset=UTF-8", body_len);
    send_raw(res->client_fd, header, (size_t)n);
    if (body_len) send_raw(res->client_fd, body, body_len);
}

static void send_404(Response* res) {
    send_text(res, 404, "Not Found", "text/plain; charset=UTF-8", "Ruta no encontrada");
}

static void send_405(Response* res, const char* allow) {
    char header[512];
    int n = snprintf(header, sizeof(header),
        "HTTP/1.1 405 Method Not Allowed\r\n"
        "Allow: %s\r\n"
        "Content-Type: text/plain; charset=UTF-8\r\n"
        "Content-Length: 23\r\n"
        "Connection: close\r\n"
        "\r\n"
        "Metodo no permitido",
        allow ? allow : "");
    send_raw(res->client_fd, header, (size_t)n);
}

// ---------------- App API ----------------
App express() {
    App app;
    app.route_count = 0;
    app.middleware_count = 0;
    app.not_found_handler = NULL;
    return app;
}

static void add_route(App* app, HttpMethod m, const char* path, Handler h) {
    if (app->route_count >= MAX_ROUTES) {
        fprintf(stderr, "Maximo de rutas alcanzado\n");
        return;
    }
    app->routes[app->route_count].method = m;
    strncpy(app->routes[app->route_count].path, path, sizeof(app->routes[app->route_count].path) - 1);
    app->routes[app->route_count].path[sizeof(app->routes[app->route_count].path) - 1] = '\0';
    app->routes[app->route_count].handler = h;
    app->route_count++;
}

void app_get(App* app, const char* path, Handler h)   { add_route(app, HTTP_GET, path, h); }
void app_post(App* app, const char* path, Handler h)  { add_route(app, HTTP_POST, path, h); }
void app_put(App* app, const char* path, Handler h)   { add_route(app, HTTP_PUT, path, h); }
void app_patch(App* app, const char* path, Handler h) { add_route(app, HTTP_PATCH, path, h); }
void app_delete(App* app, const char* path, Handler h){ add_route(app, HTTP_DELETE, path, h); }
void app_all(App* app, const char* path, Handler h)   { add_route(app, HTTP_ANY, path, h); }

void app_use(App* app, Middleware mw) {
    if (app->middleware_count >= MAX_MIDDLEWARES) {
        fprintf(stderr, "Maximo de middlewares alcanzado\n");
        return;
    }
    app->middlewares[app->middleware_count++] = mw;
}

void app_set_not_found(App* app, Handler h) {
    app->not_found_handler = h;
}

// ---------------- Parser HTTP ----------------
static int parse_request_line(char* req_buf, HttpMethod* method, char* path_out, size_t path_cap) {
    char *method_tok = strtok(req_buf, " ");
    char *path_tok   = strtok(NULL, " ");
    if (!method_tok || !path_tok) return -1;
    *method = parse_method(method_tok);
    strncpy(path_out, path_tok, path_cap - 1);
    path_out[path_cap - 1] = '\0';
    return 0;
}

static size_t get_content_length(const char* headers) {
    const char* p = headers;
    while (p && *p) {
        const char* line_end = strstr(p, "\r\n");
        size_t len = line_end ? (size_t)(line_end - p) : strlen(p);
        if (len >= 15 && strncasecmp(p, "Content-Length:", 15) == 0) {
            const char* num = p + 15;
            while (*num == ' ' || *num == '\t') num++;
            return (size_t)strtoul(num, NULL, 10);
        }
        if (!line_end) break;
        p = line_end + 2;
    }
    return 0;
}

static void add_header(Request* req, const char* key, const char* val) {
    if (req->headers_len >= 32) return;
    req->headers[req->headers_len].key = key;
    req->headers[req->headers_len].value = val;
    req->headers_len++;
}

static void parse_headers_inplace(Request* req, char* header_block) {
    req->headers_len = 0;
    char* line = strtok(header_block, "\r\n");
    while (line) {
        char* colon = strchr(line, ':');
        if (colon) {
            *colon = '\0';
            char* key = line;
            char* val = colon + 1;
            while (*val == ' ') val++;
            add_header(req, key, val);
        }
        line = strtok(NULL, "\r\n");
    }
}

static int path_equals(const char* a, const char* b) {
    return strcmp(a, b) == 0;
}

static void handle_request(App* app, int client_fd, char* raw, size_t raw_len) {
    Request req;
    Response res;
    memset(&req, 0, sizeof(req));
    res.client_fd = client_fd;
    req.client_fd = client_fd;

    char* header_end = strstr(raw, "\r\n\r\n");
    if (!header_end) {
        send_text(&res, 400, "Bad Request", "text/plain; charset=UTF-8", "Solicitud invalida");
        return;
    }

    size_t head_len = (size_t)(header_end - raw);
    char* head_copy = strndup(raw, head_len);
    if (!head_copy) { send_text(&res, 500, "Internal Server Error", "text/plain; charset=UTF-8", "Error de memoria"); return; }

    char* first_crlf = strstr(head_copy, "\r\n");
    if (!first_crlf) { free(head_copy); send_text(&res, 400, "Bad Request", "text/plain; charset=UTF-8", "Solicitud invalida"); return; }
    *first_crlf = '\0';

    if (parse_request_line(head_copy, &req.method, req.path, sizeof(req.path)) != 0) {
        free(head_copy);
        send_text(&res, 400, "Bad Request", "text/plain; charset=UTF-8", "Solicitud invalida");
        return;
    }

    parse_headers_inplace(&req, first_crlf + 2);

    size_t content_len = get_content_length(raw);
    char* body_start = header_end + 4;
    size_t already = raw_len - (size_t)(body_start - raw);
    req.body_len = content_len;
    if (content_len > 0) {
        req.body = (char*)malloc(content_len + 1);
        if (!req.body) { free(head_copy); send_text(&res, 500, "Internal Server Error", "text/plain; charset=UTF-8", "Error de memoria"); return; }
        size_t to_copy = already < content_len ? already : content_len;
        memcpy(req.body, body_start, to_copy);
        req.body[content_len] = '\0';
    }

    for (int i = 0; i < app->middleware_count; i++) {
        int stop = app->middlewares[i](&req, &res);
        if (stop) { if (req.body) free(req.body); free(head_copy); return; }
    }

    int path_match_found = 0;
    int method_allowed_for_path = 0;
    char allow[128] = {0};

    for (int i = 0; i < app->route_count; i++) {
        Route* r = &app->routes[i];
        if (path_equals(req.path, r->path)) {
            path_match_found = 1;
            if (r->method == HTTP_ANY || r->method == req.method) {
                r->handler(&req, &res);
                if (req.body) free(req.body);
                free(head_copy);
                return;
            } else {
                if (allow[0]) strncat(allow, ", ", sizeof(allow) - strlen(allow) - 1);
                strncat(allow, method_str(r->method), sizeof(allow) - strlen(allow) - 1);
                method_allowed_for_path = 1;
            }
        }
    }

    if (path_match_found && method_allowed_for_path) {
        send_405(&res, allow[0] ? allow : NULL);
    } else if (app->not_found_handler) {
        app->not_found_handler(&req, &res);
    } else {
        send_404(&res);
    }

    if (req.body) free(req.body);
    free(head_copy);
}

// ---------------- Servidor ----------------
void app_listen(App* app, int port, void (*onStart)()) {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); exit(EXIT_FAILURE); }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) {
        perror("bind"); close(server_fd); exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 16) < 0) {
        perror("listen"); close(server_fd); exit(EXIT_FAILURE);
    }

    if (onStart) onStart();

    while (1) {
        socklen_t addrlen = sizeof(address);
        int client_fd = accept(server_fd, (struct sockaddr*)&address, &addrlen);
        if (client_fd < 0) { perror("accept"); continue; }

        char buffer[RECV_BUF];
        ssize_t total = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
        if (total < 0) { perror("recv"); close(client_fd); continue; }
        buffer[total] = '\0';

        handle_request(app, client_fd, buffer, (size_t)total);
        close(client_fd);
    }

    close(server_fd);
}

// ---------------- Handlers de ejemplo ----------------
void root_handler(Request* req, Response* res) {
    (void)req;
    send_text(res, 200, "OK", "text/plain; charset=UTF-8", "Servidor listo 🚀");
}

void usuarios_get(Request* req, Response* res) {
    (void)req;
    const char* body = "[{\"id\":1,\"nombre\":\"Ada\"},{\"id\":2,\"nombre\":\"Alan\"}]";
    send_text(res, 200, "OK", "application/json; charset=UTF-8", body);
}

void usuarios_post(Request* req, Response* res) {
    char msg[256];
    snprintf(msg, sizeof(msg), "Recibido POST de longitud %zu", req->body_len);
    send_text(res, 201, "Created", "text/plain; charset=UTF-8", msg);
}

void usuarios_put(Request* req, Response* res) {
    (void)req;
    send_text(res, 200, "OK", "text/plain; charset=UTF-8", "PUT usuarios");
}

void usuarios_patch(Request* req, Response* res) {
    (void)req;
    send_text(res, 200, "OK", "text/plain; charset=UTF-8", "PATCH usuarios");
}

void usuarios_delete(Request* req, Response* res) {
    (void)req;
    send_text(res, 200, "OK", "text/plain; charset=UTF-8", "DELETE usuarios");
}

int logger_mw(Request* req, Response* res) {
    (void)res;
    printf("%s %s\n", method_str(req->method), req->path);
    return 0;
}

void not_found_handler(Request* req, Response* res) {
    char msg[256];
    snprintf(msg, sizeof(msg), "No hay ruta para %s %s", method_str(req->method), req->path);
    send_text(res, 404, "Not Found", "text/plain; charset=UTF-8", msg);
}

void ping_all_handler(Request* req, Response* res) {
    (void)req;
    send_text(res, 200, "OK", "text/plain; charset=UTF-8", "Pong desde cualquier metodo HTTP");
}

void on_start() {
    printf("Servidor en http://localhost:3000\n");
}

// ---------------- Main ----------------
int main() {
    App app = express();

    app_use(&app, logger_mw);

    app_get(&app, "/", root_handler);
    app_get(&app, "/usuarios", usuarios_get);
    app_post(&app, "/usuarios", usuarios_post);
    app_put(&app, "/usuarios", usuarios_put);
    app_patch(&app, "/usuarios", usuarios_patch);
    app_delete(&app, "/usuarios", usuarios_delete);
    app_all(&app, "/ping", ping_all_handler);

    app_set_not_found(&app, not_found_handler);

    app_listen(&app, 3000, on_start);
    return 0;
}
