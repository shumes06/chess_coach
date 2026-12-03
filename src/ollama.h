/* ollama.h - local LLM backend via an Ollama server */
#ifndef OLLAMA_H
#define OLLAMA_H
#include <stdbool.h>
#include <stddef.h>

bool        ollama_start(const char *model_pref, const char *instructions, char *status, size_t cap);
bool        ollama_available(void);
bool        ollama_ask(const char *prompt, char *out, size_t cap, int timeout_ms);
const char *ollama_model(void);

#endif
