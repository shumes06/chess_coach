CC      ?= cc
CFLAGS  ?= -O2 -std=gnu11 -Wall -Wextra
SRC     := $(wildcard src/*.c)
HDR     := $(wildcard src/*.h)
UNAME_S := $(shell uname -s)

all: chess_coach helper

chess_coach: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm

# Optional Apple Intelligence bridge. Needs macOS 26+ and the macOS 26 SDK
# (Xcode 26 or matching Command Line Tools). If it can't be built, chess_coach
# still works and uses its built-in quips.
helper:
ifeq ($(UNAME_S),Darwin)
	@SDKV=$$(xcrun --show-sdk-version 2>/dev/null); MAJ=$${SDKV%%.*}; \
	if ! command -v swiftc >/dev/null 2>&1; then \
	  echo "note: swiftc not found; skipping the Apple Intelligence bridge (Ollama or built-in quips still work)."; \
	elif [ "$${MAJ:-0}" -lt 26 ]; then \
	  echo "note: macOS SDK $$SDKV has no Apple on-device model (needs macOS 26+)."; \
	  echo "      Skipping the Apple bridge. chess_coach will use Ollama if it's running, else built-in quips."; \
	elif swiftc -O -parse-as-library llm/chess_coach_llm.swift -o chess_coach_llm; then \
	  echo "Built chess_coach_llm (Apple Intelligence bridge)"; \
	else \
	  echo "note: couldn't build chess_coach_llm. chess_coach will use Ollama or built-in quips."; \
	fi
else
	@echo "note: not on macOS; skipping the Apple Intelligence bridge."
endif

llm: helper

test: chess_coach
	$(CC) $(CFLAGS) -o tests/perft tests/perft.c src/chess.c && ./tests/perft
	./chess_coach --perft 5

clean:
	rm -f chess_coach chess_coach_llm tests/perft

.PHONY: all helper llm test clean
