# Windows CPU LCO runtime (experimental)

This package runs locally on 64-bit Windows 11. It was built from tc-mb/llama.cpp-omni commit `7bee43349f06c1ba979b1e36fb2a3e914ae24ab0`, with the included `windows-les.patch`, using GCC 16.2 and CPU-specific optimization for Ryzen 5 5600H. Other processors must support the instructions used by this build (including AVX2, FMA and BMI2). It does not include CUDA or Vulkan acceleration, the model, or an HTTPS downloader.

Place the original `MiniCPM5-15B-A2_5B-Q3_gud-LCO.gguf` elsewhere on disk. From PowerShell, replace the example path:

```powershell
$model = 'C:\path\to\MiniCPM5-15B-A2_5B-Q3_gud-LCO.gguf'
# One-shot LES streaming; -st exits after replying instead of waiting for another chat turn
.\llama-completion.exe -m $model --moe-slot-bank 16 -ngl 0 -c 512 -t 6 --no-warmup -st --simple-io -p 'Explain a solar eclipse.' -n 128
# Packed LCO resident mode; higher RAM use
.\llama-completion.exe -m $model -ngl 0 -c 512 -t 6 --no-warmup -st --simple-io -p 'Explain a solar eclipse.' -n 128
```

Both modes use the same LCO model and the patched runtime. Streaming uses explicit on-demand expert reads; the resident mode maps the packed expert data. Larger contexts and different prompts change memory use and speed. This is an experimental CPU-only build tested on one machine; GPU hybrid support has not been validated. See the project progress record for measured results and their limitations.

The package contains the upstream MIT license, GCC runtime license and exception, and winpthreads license. The corresponding upstream source is <https://github.com/tc-mb/llama.cpp-omni> at the commit above; the local source changes are included as a patch. The three runtime DLLs are from the WinLibs GCC 16.2.0 UCRT build. The model is distributed separately under its own terms.

## Interactive chat

Open PowerShell in this folder, run the command below, wait until the `>` prompt appears, then type a message and press Enter. The first reply can take tens of seconds on CPU with expert streaming. The `no usable GPU` warning is expected for this CPU build; lines marked `I` are informational.

```powershell
$model = 'C:\path\to\MiniCPM5-15B-A2_5B-Q3_gud-LCO.gguf'
.\llama-completion.exe -m $model --moe-slot-bank 16 -ngl 0 -c 512 -t 6 --no-warmup -i
```

