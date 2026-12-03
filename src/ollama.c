/* ollama.c - local LLM backend via an Ollama server (https://ollama.com).
 *
 * Plain C over POSIX sockets: HTTP/1.0 to localhost, no libraries. Works on
 * any macOS version (and Linux), so the coach can have a generated voice even
 * where Apple's on-device model isn't available.
 *
 *   OLLAMA_HOST          server address (default 127.0.0.1:11434)
 *   CHESS_COACH_OLLAMA_MODEL   model to use (default: the best small model installed)
 */
#include "ollama.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <netdb.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/wait.h>

static char host[256] = "127.0.0.1";
static char port[16] = "11434";
static char model[128] = "";
static char instructions[4096] = "";
static bool ready = false;
static bool warmed = false;
static int failures = 0;

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* ---------------- tiny HTTP client ---------------- */

static void parse_host(void)
{
    const char *h = getenv("OLLAMA_HOST");
    if (!h || !*h) return;
    char buf[256];
    snprintf(buf, sizeof buf, "%s", h);
    char *s = buf;
    if (!strncmp(s, "http://", 7)) s += 7;
    else if (!strncmp(s, "https://", 8)) s += 8; /* TLS not supported; try plain anyway */
    char *slash = strchr(s, '/');
    if (slash) *slash = 0;
    char *colon = strrchr(s, ':');
    if (colon && !strchr(colon, ']')) {
        *colon = 0;
        snprintf(port, sizeof port, "%s", colon + 1);
    }
    if (s[0] == '[') { s++; char *e = strchr(s, ']'); if (e) *e = 0; }
    if (!*s || !strcmp(s, "0.0.0.0")) s = "127.0.0.1";
    if (!strcmp(s, "::")) s = "::1";
    snprintf(host, sizeof host, "%s", s);
}

/* Returns HTTP status (or -1 = couldn't connect, -2 = timeout/IO error).
 * *body is malloc'd (caller frees) and NUL-terminated. */
static int http_request(const char *method, const char *path, const char *json, char **body, int timeout_ms)
{
    *body = NULL;
    long long deadline = now_ms() + timeout_ms;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) != 0 || !res) return -1;

    int fd = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (r < 0 && errno == EINPROGRESS) {
            fd_set wf;
            FD_ZERO(&wf);
            FD_SET(fd, &wf);
            struct timeval tv = { 2, 0 };
            if (select(fd + 1, NULL, &wf, NULL, &tv) == 1) {
                int err = 0;
                socklen_t el = sizeof err;
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el);
                r = err ? -1 : 0;
            } else r = -1;
        }
        if (r == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) return -1;
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif

    size_t blen = json ? strlen(json) : 0;
    char head[512];
    int hl = snprintf(head, sizeof head,
                      "%s %s HTTP/1.0\r\nHost: %s:%s\r\nContent-Type: application/json\r\n"
                      "Content-Length: %zu\r\nConnection: close\r\n\r\n",
                      method, path, host, port, blen);
    /* send header + body */
    const char *parts[2] = { head, json ? json : "" };
    size_t lens[2] = { (size_t)hl, blen };
    for (int k = 0; k < 2; k++) {
        size_t off = 0;
        while (off < lens[k]) {
            ssize_t n = send(fd, parts[k] + off, lens[k] - off, 0);
            if (n > 0) { off += (size_t)n; continue; }
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
                long long left = deadline - now_ms();
                if (left <= 0) { close(fd); return -2; }
                fd_set wf;
                FD_ZERO(&wf);
                FD_SET(fd, &wf);
                struct timeval tv = { (time_t)(left / 1000), (suseconds_t)((left % 1000) * 1000) };
                select(fd + 1, NULL, &wf, NULL, &tv);
                continue;
            }
            close(fd);
            return -2;
        }
    }

    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    for (;;) {
        long long left = deadline - now_ms();
        if (left <= 0) { free(buf); close(fd); return -2; }
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(fd, &rf);
        struct timeval tv = { (time_t)(left / 1000), (suseconds_t)((left % 1000) * 1000) };
        int s = select(fd + 1, &rf, NULL, NULL, &tv);
        if (s < 0 && errno == EINTR) continue;
        if (s <= 0) { free(buf); close(fd); return -2; }
        if (len + 4096 > cap) {
            if (cap >= 8u << 20) { free(buf); close(fd); return -2; }
            cap *= 2;
            buf = realloc(buf, cap);
        }
        ssize_t n = recv(fd, buf + len, cap - len - 1, 0);
        if (n == 0) break;
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            free(buf);
            close(fd);
            return -2;
        }
        len += (size_t)n;
    }
    close(fd);
    buf[len] = 0;
    int status = 0;
    if (sscanf(buf, "HTTP/%*s %d", &status) != 1) { free(buf); return -2; }
    char *b = strstr(buf, "\r\n\r\n");
    b = b ? b + 4 : buf + len;
    *body = strdup(b);
    free(buf);
    return status;
}

/* ---------------- minimal JSON helpers ---------------- */

static void json_escape(const char *s, char *out, size_t cap)
{
    size_t o = 0;
    for (; *s && o + 7 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        switch (c) {
        case '"': out[o++] = '\\'; out[o++] = '"'; break;
        case '\\': out[o++] = '\\'; out[o++] = '\\'; break;
        case '\n': out[o++] = '\\'; out[o++] = 'n'; break;
        case '\r': out[o++] = '\\'; out[o++] = 'r'; break;
        case '\t': out[o++] = '\\'; out[o++] = 't'; break;
        default:
            if (c < 0x20) o += (size_t)snprintf(out + o, cap - o, "\\u%04x", c);
            else out[o++] = (char)c;
        }
    }
    out[o] = 0;
}

static void put_utf8(unsigned cp, char *out, size_t *o, size_t cap)
{
    if (*o + 5 >= cap) return;
    if (cp < 0x80) out[(*o)++] = (char)cp;
    else if (cp < 0x800) { out[(*o)++] = (char)(0xC0 | (cp >> 6)); out[(*o)++] = (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) {
        out[(*o)++] = (char)(0xE0 | (cp >> 12));
        out[(*o)++] = (char)(0x80 | ((cp >> 6) & 63));
        out[(*o)++] = (char)(0x80 | (cp & 63));
    } else {
        out[(*o)++] = (char)(0xF0 | (cp >> 18));
        out[(*o)++] = (char)(0x80 | ((cp >> 12) & 63));
        out[(*o)++] = (char)(0x80 | ((cp >> 6) & 63));
        out[(*o)++] = (char)(0x80 | (cp & 63));
    }
}

/* Parse a JSON string starting at the opening quote. Returns pointer past it. */
static const char *json_read_string(const char *p, char *out, size_t cap)
{
    size_t o = 0;
    if (*p != '"') { if (cap) out[0] = 0; return p; }
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
            case 'n': if (o + 1 < cap) out[o++] = '\n'; break;
            case 't': if (o + 1 < cap) out[o++] = ' '; break;
            case 'r': break;
            case 'b': case 'f': break;
            case 'u': {
                unsigned cp = 0;
                if (sscanf(p + 1, "%4x", &cp) == 1) {
                    p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
                        unsigned lo = 0;
                        if (sscanf(p + 3, "%4x", &lo) == 1 && lo >= 0xDC00 && lo < 0xE000) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            p += 6;
                        }
                    }
                    put_utf8(cp, out, &o, cap);
                }
                break;
            }
            default: if (o + 1 < cap) out[o++] = *p; break;
            }
            p++;
            continue;
        }
        if (o + 1 < cap) out[o++] = *p;
        p++;
    }
    if (cap) out[o < cap ? o : cap - 1] = 0;
    return *p == '"' ? p + 1 : p;
}

/* find "key": "value" (first occurrence after `from`) */
static const char *json_find_string(const char *from, const char *key, char *out, size_t cap)
{
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = from;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        while (isspace((unsigned char)*q)) q++;
        if (*q != ':') { p = q; continue; }
        q++;
        while (isspace((unsigned char)*q)) q++;
        if (*q != '"') { p = q; continue; }
        return json_read_string(q, out, cap);
    }
    if (cap) out[0] = 0;
    return NULL;
}

/* ---------------- model selection ---------------- */

#define MAX_MODELS 64
static char models[MAX_MODELS][128];
static int nmodels;

static int list_models(void)
{
    nmodels = 0;
    char *body;
    int st = http_request("GET", "/api/tags", NULL, &body, 3000);
    if (st < 0) return st;
    if (st != 200) { free(body); return -3; }
    const char *p = body;
    char name[128];
    while (nmodels < MAX_MODELS && (p = json_find_string(p, "name", name, sizeof name)) != NULL) {
        if (name[0]) snprintf(models[nmodels++], sizeof models[0], "%s", name);
    }
    free(body);
    return nmodels;
}

static bool is_installed(const char *want, char *resolved, size_t cap)
{
    for (int i = 0; i < nmodels; i++) {
        if (!strcmp(models[i], want)) { snprintf(resolved, cap, "%s", models[i]); return true; }
        char withtag[160];
        snprintf(withtag, sizeof withtag, "%s:latest", want);
        if (!strcmp(models[i], withtag)) { snprintf(resolved, cap, "%s", models[i]); return true; }
    }
    return false;
}

static bool pick_default_model(char *out, size_t cap)
{
    /* small, chatty instruction models first; anything else as a fallback */
    static const char *pref[] = { "llama3.2", "gemma3", "qwen2.5", "phi4-mini", "gemma2", "phi3", "llama3.1",
                                  "mistral", "qwen3", "llama3", NULL };
    for (int k = 0; pref[k]; k++)
        for (int i = 0; i < nmodels; i++)
            if (!strncmp(models[i], pref[k], strlen(pref[k]))) { snprintf(out, cap, "%s", models[i]); return true; }
    for (int i = 0; i < nmodels; i++)
        if (!strstr(models[i], "embed") && !strstr(models[i], "bge") && !strstr(models[i], "minilm")) {
            snprintf(out, cap, "%s", models[i]);
            return true;
        }
    return false;
}

static bool is_thinking_model(void)
{
    static const char *t[] = { "qwen3", "deepseek-r1", "magistral", "gpt-oss", "phi4-reasoning", NULL };
    for (int k = 0; t[k]; k++) if (strstr(model, t[k])) return true;
    return false;
}

/* load the model in the background so the first quip isn't slow */
static void warm_up_async(void)
{
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        if (fork() == 0) {
            char m[256], body[512];
            json_escape(model, m, sizeof m);
            snprintf(body, sizeof body, "{\"model\":\"%s\",\"keep_alive\":\"30m\"}", m);
            char *resp;
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) { dup2(devnull, 0); dup2(devnull, 1); dup2(devnull, 2); }
            if (http_request("POST", "/api/generate", body, &resp, 180000) >= 0) free(resp);
            _exit(0);
        }
        _exit(0);
    }
    waitpid(pid, NULL, 0);
}

/* ---------------- public API ---------------- */

bool ollama_start(const char *model_pref, const char *instr, char *status, size_t cap)
{
    signal(SIGPIPE, SIG_IGN);
    ready = false;
    warmed = false;
    failures = 0;
    parse_host();
    snprintf(instructions, sizeof instructions, "%s", instr ? instr : "");
    int n = list_models();
    if (n == -1) {
        snprintf(status, cap, "Ollama isn't running (get it from ollama.com, then: ollama pull llama3.2)");
        return false;
    }
    if (n < 0) { snprintf(status, cap, "couldn't talk to Ollama at %s:%s", host, port); return false; }
    const char *want = model_pref && *model_pref ? model_pref : getenv("CHESS_COACH_OLLAMA_MODEL");
    if (want && *want) {
        if (!is_installed(want, model, sizeof model)) {
            snprintf(status, cap, "Ollama model '%s' isn't installed (run: ollama pull %s)", want, want);
            return false;
        }
    } else if (!pick_default_model(model, sizeof model)) {
        snprintf(status, cap, "Ollama is running but has no models (run: ollama pull llama3.2)");
        return false;
    }
    warm_up_async();
    ready = true;
    snprintf(status, cap, "Ollama model %s ready", model);
    return true;
}

bool ollama_available(void) { return ready; }
const char *ollama_model(void) { return model; }

static void strip_thinking(char *s)
{
    char *a;
    while ((a = strstr(s, "<think>")) != NULL) {
        char *b = strstr(a, "</think>");
        if (!b) { *a = 0; break; }
        memmove(a, b + 8, strlen(b + 8) + 1);
    }
    /* trim */
    char *p = s;
    while (isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t L = strlen(s);
    while (L && isspace((unsigned char)s[L - 1])) s[--L] = 0;
}

bool ollama_ask(const char *prompt, char *out, size_t cap, int timeout_ms)
{
    if (!ready) return false;
    if (!warmed && timeout_ms < 25000) timeout_ms = 25000; /* first call may still be loading the model */
    size_t need = strlen(prompt) * 2 + strlen(instructions) * 2 + 1024;
    char *ep = malloc(strlen(prompt) * 6 + 8), *ei = malloc(strlen(instructions) * 6 + 8), *em = malloc(512);
    char *body = malloc(need + strlen(prompt) * 4 + strlen(instructions) * 4);
    json_escape(prompt, ep, strlen(prompt) * 6 + 8);
    json_escape(instructions, ei, strlen(instructions) * 6 + 8);
    json_escape(model, em, 512);
    sprintf(body,
            "{\"model\":\"%s\",\"stream\":false,\"keep_alive\":\"30m\",%s"
            "\"options\":{\"temperature\":0.8,\"num_predict\":160},"
            "\"messages\":[{\"role\":\"system\",\"content\":\"%s\"},{\"role\":\"user\",\"content\":\"%s\"}]}",
            em, is_thinking_model() ? "\"think\":false," : "", ei, ep);
    free(ep);
    free(ei);
    free(em);
    char *resp = NULL;
    int st = http_request("POST", "/api/chat", body, &resp, timeout_ms);
    free(body);
    bool ok = false;
    if (st == 200 && resp) {
        const char *msg = strstr(resp, "\"message\"");
        if (msg && json_find_string(msg, "content", out, cap)) {
            strip_thinking(out);
            ok = out[0] != 0;
        }
    }
    free(resp);
    if (ok) { warmed = true; failures = 0; }
    else if (++failures >= 3) ready = false; /* stop slowing the game down */
    return ok;
}
