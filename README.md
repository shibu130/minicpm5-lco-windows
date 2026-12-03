# MiniCPM5 LCO for Windows (experimental)

A native Windows x64 CPU command-line package for the original `openbmb/MiniCPM5-15B-A2.5B-Q3_gud-LCO-GGUF` model, using llama.cpp-omni LES/LCO expert streaming. It was built and exercised on Windows 11, Ryzen 5 5600H, 16 GB RAM. This is an experimental CPU runtime, not an installer or GUI. No model weights are included.

## Download and run

Download `minicpm5-lco-windows-cpu.zip` from the repository, extract it, then open Command Prompt in the extracted folder. Replace the model path below with where you saved the exact LCO GGUF:

```cmd
llama-completion.exe -m "C:\path\to\MiniCPM5-15B-A2_5B-Q3_gud-LCO.gguf" --moe-slot-bank 16 -ngl 0 -c 512 -t 6 --no-warmup -i
```

Wait for `>` and type a message. The no-usable-GPU warning is expected: this binary is CPU-only. Press Ctrl+C to quit. Omitting `--moe-slot-bank 16` uses resident LCO mode, which is faster and uses more RAM.

## What is verified

- The exact 6,819,610,624-byte LCO model was run locally; SHA-256: `eaf2ebe86871055a18785b2dc2ab57879db6da36bf6d01bf0a5742aef5870e17`.
- Streaming LCO ran with actual expert reads and generated answers. On the test machine, short warm-cache CPU benchmarks measured 5.60 tok/s streaming (about 1.23 GiB sampled peak working set) and 22.16 tok/s resident (about 5.26 GiB sampled peak working set). An interactive run measured 2.96 tok/s. Results vary with disk/cache, prompt, and token count.
- These are not GPU results. The downloadable ZIP remains CPU CLI only, with no GUI or server. Development source now builds an OpenAI-compatible `/v1` server and passed exact-model chat/tool-call response checks, including SSE formatting; it is not yet packaged or verified through a Continue session. CUDA/CPU hybrid LES is not implemented.

The model is distributed separately by OpenBMB and is not included here. See `windows-les.patch`, `measurements/`, and the bundled README for build and test details. Upstream source base: `tc-mb/llama.cpp-omni` commit `7bee43349f06c1ba979b1e36fb2a3e914ae24ab0`.

## Project direction and current status

The intended end state is to extend/reuse Comni's existing UI and workflow, not create a separate launcher: add model import/selection for other llama.cpp-supported GGUFs, chat, inference settings, an OpenAI-compatible local API, and agent tool-call support. Preserve Comni's MiniCPM-o path. LCO/LES memory-saver and predictor controls are model-specific and should appear only for a compatible expert layout. MiniCPM5-15B-A2.5B Q3_gud-LCO is the first required acceptance model.

The downloadable artifact remains the experimental CPU CLI package above. Development source for `llama-server-lco` is in `source/llama-server-lco.cpp`; it passed exact-model OpenAI chat/tool-call-format checks, sampler overrides, stop sequences, and incremental plain-text SSE checks. The server is CPU-only, not packaged, and not tested inside Continue. A Comni mobile UI patch is in `source/comni-lco-ui.patch`, with apply/build notes in `source/COMNI-UI.md`; it connects Comni's existing shell to the local API while preserving the MiniCPM-o screens. The UI production build and static publish passed, but full gateway/browser interaction was not tested. `PROGRESS.md` tracks implementation and test evidence.

The checked-in Omni chat page can be embedded into `llama-ui`, but it is not Comni's UI. The Comni patch adds a text-GGUF chat/settings screen; the focused server provides `/health`, `/v1/models`, and `/v1/chat/completions`. Model switching, dynamic context/GPU/LES settings, streamed tool-call deltas, Continue session verification, CUDA/CPU hybrid LES, measurements, and a portable UI/server package remain pending.
