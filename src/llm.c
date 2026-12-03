/* llm.c - talks to the chess_coach_llm helper over pipes.
 *
 * Protocol (line based, UTF-8):
 *   helper -> us : "READY" or "UNAVAILABLE <reason>"
 *   us -> helper : instructions text, then a line "<<<END>>>"
 *   then for each request:
 *   us -> helper : prompt text, then "<<<END>>>"
 *   helper -> us : reply text, then "<<<END>>>"   (reply starting "ERROR" = failure)
 */
#include "llm.h"
#include "ollama.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <sys/types.h>

static pid_t child = -1;
static int to_child = -1, from_child = -1;
static bool ready = false;
static char rbuf[16384];
static size_t rlen = 0;
static char saved_path[1024], saved_instr[4096];

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void kill_child(void)
{
    if (to_child >= 0) close(to_child);
    if (from_child >= 0) close(from_child);
    to_child = from_child = -1;
    if (child > 0) {
        kill(child, SIGTERM);
        waitpid(child, NULL, 0);
    }
    child = -1;
    ready = false;
    rlen = 0;
}

/* read until a line equal to `terminator` (or any line if terminator NULL) */
static bool read_until(const char *terminator, char *out, size_t cap, int timeout_ms)
{
    long long deadline = now_ms() + timeout_ms;
    size_t olen = 0;
    if (cap) out[0] = 0;
    for (;;) {
        /* consume complete lines from buffer */
        char *nl;
        while ((nl = memchr(rbuf, '\n', rlen)) != NULL) {
            size_t L = (size_t)(nl - rbuf);
            char line[8192];
            size_t cp = L < sizeof line - 1 ? L : sizeof line - 1;
            memcpy(line, rbuf, cp);
            line[cp] = 0;
            if (cp && line[cp - 1] == '\r') line[cp - 1] = 0;
            memmove(rbuf, nl + 1, rlen - L - 1);
            rlen -= L + 1;
            if (!terminator) {
                snprintf(out, cap, "%s", line);
                return true;
            }
            if (strcmp(line, terminator) == 0) return true;
            if (olen && olen + 1 < cap) out[olen++] = ' ';
            size_t ll = strlen(line);
            if (olen + ll >= cap) ll = cap - olen - 1;
            memcpy(out + olen, line, ll);
            olen += ll;
            out[olen] = 0;
        }
        long long left = deadline - now_ms();
        if (left <= 0) return false;
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(from_child, &fds);
        struct timeval tv = { (time_t)(left / 1000), (suseconds_t)((left % 1000) * 1000) };
        int r = select(from_child + 1, &fds, NULL, NULL, &tv);
        if (r < 0) { if (errno == EINTR) continue; return false; }
        if (r == 0) return false;
        if (rlen >= sizeof rbuf - 1) rlen = 0; /* runaway line; drop */
        ssize_t n = read(from_child, rbuf + rlen, sizeof rbuf - 1 - rlen);
        if (n <= 0) return false;
        rlen += (size_t)n;
    }
}

static bool write_all(const char *s)
{
    size_t L = strlen(s);
    while (L) {
        ssize_t n = write(to_child, s, L);
        if (n < 0) { if (errno == EINTR) continue; return false; }
        s += n;
        L -= (size_t)n;
    }
    return true;
}

static bool send_block(const char *text)
{
    /* the terminator must never appear inside a block */
    char clean[8192];
    snprintf(clean, sizeof clean, "%s", text);
    for (char *p = clean; (p = strstr(p, "<<<END>>>")) != NULL;) memset(p, '-', 9);
    return write_all(clean) && write_all("\n<<<END>>>\n");
}

static bool apple_start(const char *helper_path, const char *instructions, char *status, size_t cap)
{
    signal(SIGPIPE, SIG_IGN);
    kill_child();
    snprintf(saved_path, sizeof saved_path, "%s", helper_path ? helper_path : "");
    snprintf(saved_instr, sizeof saved_instr, "%s", instructions ? instructions : "");
    if (!helper_path || access(helper_path, X_OK) != 0) {
        snprintf(status, cap, "helper not found (build it with 'make llm' on macOS 26+)");
        return false;
    }
    int in_pipe[2], out_pipe[2];
    if (pipe(in_pipe) || pipe(out_pipe)) { snprintf(status, cap, "pipe failed"); return false; }
    pid_t pid = fork();
    if (pid < 0) { snprintf(status, cap, "fork failed"); return false; }
    if (pid == 0) {
        dup2(in_pipe[0], 0);
        dup2(out_pipe[1], 1);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) dup2(devnull, 2);
        close(in_pipe[0]); close(in_pipe[1]); close(out_pipe[0]); close(out_pipe[1]);
        execl(helper_path, helper_path, (char *)NULL);
        _exit(127);
    }
    close(in_pipe[0]);
    close(out_pipe[1]);
    child = pid;
    to_child = in_pipe[1];
    from_child = out_pipe[0];
    char line[512];
    if (!read_until(NULL, line, sizeof line, 15000)) {
        snprintf(status, cap, "helper did not respond");
        kill_child();
        return false;
    }
    if (strncmp(line, "READY", 5) != 0) {
        snprintf(status, cap, "%s", line[0] ? line : "model unavailable");
        kill_child();
        return false;
    }
    if (!send_block(saved_instr)) { snprintf(status, cap, "helper write failed"); kill_child(); return false; }
    ready = true;
    snprintf(status, cap, "Apple on-device model ready");
    return true;
}


static bool apple_ask(const char *prompt, char *out, size_t cap, int timeout_ms)
{
    if (!ready) return false;
    if (!send_block(prompt)) { kill_child(); return false; }
    if (!read_until("<<<END>>>", out, cap, timeout_ms)) {
        /* too slow or died: restart so the protocol can't get out of sync */
        char st[256];
        apple_start(saved_path, saved_instr, st, sizeof st);
        return false;
    }
    if (strncmp(out, "ERROR", 5) == 0 || out[0] == 0) return false;
    return true;
}

/* ---------------- backend selection ---------------- */

static LlmBackend backend = LLM_NONE;
static char label[160] = "";

bool llm_start(const LlmConfig *cfg, char *status, size_t cap)
{
    llm_stop();
    const char *pref = cfg->prefer && *cfg->prefer ? cfg->prefer : "auto";
    char st_apple[256] = "", st_ollama[256] = "";
    if (!strcmp(pref, "off")) { snprintf(status, cap, "off"); return false; }
    if (!strcmp(pref, "auto") || !strcmp(pref, "apple")) {
        if (apple_start(cfg->helper_path, cfg->instructions, st_apple, sizeof st_apple)) {
            backend = LLM_APPLE;
            snprintf(label, sizeof label, "Apple Intelligence (on-device)");
            snprintf(status, cap, "%s", st_apple);
            return true;
        }
    }
    if (!strcmp(pref, "auto") || !strcmp(pref, "ollama")) {
        if (ollama_start(cfg->ollama_model, cfg->instructions, st_ollama, sizeof st_ollama)) {
            backend = LLM_OLLAMA;
            char m[128];
            snprintf(m, sizeof m, "%s", ollama_model());
            char *tag = strstr(m, ":latest");
            if (tag) *tag = 0;
            snprintf(label, sizeof label, "Ollama: %s (local)", m);
            snprintf(status, cap, "%s", st_ollama);
            return true;
        }
    }
    if (st_apple[0] && st_ollama[0]) snprintf(status, cap, "Apple: %s. %s", st_apple, st_ollama);
    else snprintf(status, cap, "%s", st_apple[0] ? st_apple : st_ollama);
    return false;
}

bool llm_available(void)
{
    if (backend == LLM_APPLE) return ready;
    if (backend == LLM_OLLAMA) return ollama_available();
    return false;
}

bool llm_ask(const char *prompt, char *out, size_t cap, int timeout_ms)
{
    if (backend == LLM_APPLE) return apple_ask(prompt, out, cap, timeout_ms);
    if (backend == LLM_OLLAMA) return ollama_ask(prompt, out, cap, timeout_ms);
    return false;
}

LlmBackend llm_backend(void) { return llm_available() ? backend : LLM_NONE; }
const char *llm_label(void)
{
    if (llm_available()) return label;
    if (backend == LLM_OLLAMA) return "built-in quips (Ollama stopped responding)";
    if (backend == LLM_APPLE) return "built-in quips (Apple model stopped responding)";
    return "built-in quips";
}

void llm_stop(void)
{
    kill_child();
    backend = LLM_NONE;
}
