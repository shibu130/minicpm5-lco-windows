# Omni source overlay

This directory contains the full C/C++/header/CMake files changed in the working `tc-mb/llama.cpp-omni` checkout at base commit `7bee43349f06c1ba979b1e36fb2a3e914ae24ab0`. Files preserve their paths under `llama.cpp-omni/` and were copied from the source tree used for native Windows builds.

Use them to inspect the complete implementation, or copy the tree over a clean checkout of that exact base commit to reproduce the current source state. The focused diffs remain available as `../windows-les.patch`, `../llama-server-lco-cmake.patch`, and `../llama-server-lco.cpp`.

## Included files

- `common/arg.cpp`, `common/common.h`: expose the LES lookahead-depth CLI option and common declarations.
- `ggml/include/ggml-backend.h`, `ggml/src/ggml-backend.cpp`: add the CPU alloc-only buffer type used for writable streamed expert slots.
- `src/llama-model.cpp`: creates LES virtual expert tensors with separately allocated slot storage.
- `src/llama-moe-slot.cpp`: native Windows expert-file I/O and validation of packed, host-addressable LES slots.
- `tools/completion/completion.cpp`, `tools/omni/omni.h`: wire lookahead depth through context creation and CLI/API configuration.
- `tools/server/CMakeLists.txt`, `tools/server/server-lco.cpp`: build the focused OpenAI-compatible LCO server.

The current overlay represents the tested CPU LES path and development API server. CUDA/CPU hybrid LES still requires a CUDA host-visible expert-slot implementation and exact-model validation.
