# OpenAI server development source

`llama-server-lco.cpp` is a development prototype built against the matching `llama.cpp-omni` checkout. The current downloadable ZIP does not contain it.

To build it in the Omni source tree:

1. Copy `llama-server-lco.cpp` into `llama.cpp-omni/tools/server/server-lco.cpp`.
2. Apply `llama-server-lco-cmake.patch` from the Omni repository root.
3. Configure with `LLAMA_BUILD_SERVER=ON`, then build `llama-server-lco`.

The prototype exposes `/health`, `/v1/models`, and `/v1/chat/completions`, accepts normal non-streaming JSON and complete-response SSE, and maps MiniCPM5 `<function>/<param>` output to OpenAI `tool_calls`. The real-model CPU LES test covered bank 256, cache window 64, predictor enabled, and depth 16. It does not execute tools itself; an API client receives the tool call and decides whether to execute it.

Available startup controls include model path, host/port, context length, batch size, CPU threads, GPU layer count, mmap, default temperature, top-k, top-p, min-p, repetition/frequency/presence penalties, seed, token limit, LES slot bank/cache window, and predictor/depth. Chat requests can override temperature, top-k, top-p, min-p, repetition controls, frequency/presence penalties, seed, and max tokens. The checked-in test build was CPU-only, so GPU layer settings were not GPU-validated. A native Windows MinGW rebuild succeeded with the sampler additions. A real exact-model request using bank 256, window 64, predictor depth 16, and request-level sampler overrides returned a valid OpenAI chat response; generation was capped at 24 tokens and took 16.05 seconds including prefill. LES diagnostics reported nonzero prefetch reads and publishes. SSE currently sends the completed response after generation rather than streaming tokens incrementally.

Before publishing this as a supported server, the remaining work includes a full Continue extension session, incremental SSE, remaining llama.cpp sampler/settings coverage, model switching, GUI integration, and inclusion of required runtime DLLs in a portable package. This milestone is still a development prototype; the CPU-only CLI ZIP is not updated.
