/* llm.h - coach voice backends: Apple's on-device model (via the chess_coach_llm
 * helper, macOS 26+) or a local Ollama server (any macOS) */
#ifndef LLM_H
#define LLM_H
#include <stdbool.h>
#include <stddef.h>

typedef enum { LLM_NONE = 0, LLM_APPLE, LLM_OLLAMA } LlmBackend;

typedef struct {
    const char *prefer;        /* "auto" (Apple, then Ollama), "apple", "ollama", "off" */
    const char *helper_path;   /* chess_coach_llm */
    const char *ollama_model;  /* NULL = env CHESS_COACH_OLLAMA_MODEL or best installed */
    const char *instructions;  /* the coach persona */
} LlmConfig;

/* status receives a human readable explanation either way */
bool        llm_start(const LlmConfig *cfg, char *status, size_t status_cap);
bool        llm_available(void);
bool        llm_ask(const char *prompt, char *out, size_t cap, int timeout_ms);
LlmBackend  llm_backend(void);
const char *llm_label(void);   /* e.g. "Apple Intelligence (on-device)" or "Ollama: llama3.2 (local)" */
void        llm_stop(void);

#endif
