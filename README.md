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
- These are not GPU results. CUDA/Vulkan acceleration, a GUI, an OpenAI-compatible server, and tool-call dispatch are not included or verified. The model can generate tool-call text, but this package does not expose or execute tools.

The model is distributed separately by OpenBMB and is not included here. See `windows-les.patch`, `measurements/`, and the bundled README for build and test details. Upstream source base: `tc-mb/llama.cpp-omni` commit `7bee43349f06c1ba979b1e36fb2a3e914ae24ab0`.

## Project direction and current status

The intended end state is a native Windows local-model desktop app with model import/selection, interactive chat, inference settings, an OpenAI-compatible local API, and tool execution for agent clients. Other llama.cpp-supported GGUF models should remain usable. LCO/LES memory-saver and predictor controls are model-specific and should appear only when the model declares a compatible expert layout. MiniCPM5-15B-A2.5B Q3_gud-LCO is the first required acceptance model.

This repository currently contains only the experimental CPU CLI package described above. It does not yet provide the desktop UI, API/tool dispatch, or CUDA/CPU hybrid LES. `PROGRESS.md` tracks implementation and test evidence. `windows-lookahead-cli.patch` contains an unverified follow-up CLI integration for explicit LES lookahead depth; it is source work, not part of the downloadable ZIP.

The checked-in Omni chat page can now be embedded into its `llama-ui` static library using `compat-test/prepare-ui-assets.py`; this does not yet start a chat server or provide API routes. The generic Omni HTTP server remains a separate integration task.
