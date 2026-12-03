# OpenAI server development source

`llama-server-lco.cpp` is a development prototype built against the matching `llama.cpp-omni` checkout. The current downloadable ZIP does not contain it.

To build it in the Omni source tree:

1. Copy `llama-server-lco.cpp` into `llama.cpp-omni/tools/server/server-lco.cpp`.
2. Apply `llama-server-lco-cmake.patch` from the Omni repository root.
3. Configure with `LLAMA_BUILD_SERVER=ON`, then build `llama-server-lco`.

The prototype exposes `/health`, `/v1/models`, and `/v1/chat/completions`, accepts normal non-streaming JSON and complete-response SSE, and maps MiniCPM5 `<function>/<param>` output to OpenAI `tool_calls`. The real-model CPU LES test covered bank 256, cache window 64, predictor enabled, and depth 16. It does not execute tools itself; an API client receives the tool call and decides whether to execute it.

Available startup controls include model path, host/port, context length, batch size, CPU threads, GPU layer count, mmap, default temperature/top-p/token limit, LES slot bank/cache window, and predictor/depth. The checked-in test build was CPU-only, so GPU layer settings were not GPU-validated. SSE currently sends the completed response after generation rather than streaming tokens incrementally.

Before publishing this as a supported server, the remaining work includes a full Continue extension session, incremental SSE, broader sampling/settings coverage, model switching, and inclusion of required runtime DLLs in a portable package.
