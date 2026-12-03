# OpenAI server development source

`llama-server-lco.cpp` is a development prototype built against the matching `llama.cpp-omni` checkout. The current downloadable ZIP does not contain it.

To build it in the Omni source tree:

1. Copy `llama-server-lco.cpp` into `llama.cpp-omni/tools/server/server-lco.cpp`.
2. Apply `llama-server-lco-cmake.patch` from the Omni repository root.
3. Configure with `LLAMA_BUILD_SERVER=ON`, then build `llama-server-lco`.

The prototype exposes `/health`, `/v1/models`, and `/v1/chat/completions`, supports non-streaming JSON and incremental SSE token deltas for plain-text requests, accepts `stop` as a string or string array, and maps MiniCPM5 `<function>/<param>` output to OpenAI `tool_calls`. Tool-bearing streaming requests retain the buffered parser path so function calls are not misreported as text. The server does not execute tools itself; an API client receives the tool call and decides whether to execute it. CORS is enabled only for HTTP(S) localhost, 127.0.0.1, and ::1 origins, for Comni's browser UI.

Available startup controls include model path, host/port, context length, batch size, CPU threads, GPU layer count, mmap, default temperature, top-k, top-p, min-p, repetition/frequency/presence penalties, seed, token limit, LES slot bank/cache window, and predictor/depth. Chat requests can override temperature, top-k, top-p, min-p, repetition controls, frequency/presence penalties, seed, max tokens, and stop sequences. The checked-in test build was CPU-only, so GPU layer settings were not GPU-validated. A native Windows MinGW rebuild succeeded with incremental SSE. On the exact model, streaming returned 12 content chunks and `[DONE]`; first content arrived 1.51 seconds after request start and the 12-token request completed in 4.67 seconds (includes prompt evaluation; short CPU path check, not a performance benchmark). A deterministic streaming stop request returned `finish_reason: "stop"` without including the matched phrase. HTTP OPTIONS and GET requests with Comni origins `http://localhost:5173` and `https://localhost:8040` received matching CORS headers; a non-local `https://example.com` origin did not.

Before publishing this as a supported server, the remaining work includes a full Continue extension session, streamed tool-call deltas, remaining llama.cpp sampler/settings coverage, model switching, GUI runtime controls for context/GPU/LES, and inclusion of required runtime DLLs in a portable package. The Comni mobile UI integration is staged in `comni-lco-ui.patch`; the UI is not yet runtime-tested against a running Comni gateway. This milestone is still a development prototype; the CPU-only CLI ZIP is not updated.
