# Comni text-GGUF UI integration

This integration reuses the mobile React shell in `OpenBMB/MiniCPM-o-Demo` Comni branch; it does not replace Comni's MiniCPM-o workflows.

## Apply and build

The patch is based on Comni commit `9af4308a93ca889ddf5c7c7bde1bcfbb6ff9b147` and modifies `frontend/mobile/src/App.tsx`, `App.css`, and adds `LcoChatScreen.tsx`.

```powershell
git apply source/comni-lco-ui.patch
cd frontend/mobile
npm install --no-save --package-lock=false
npm run build:static
```

The last command publishes the page to Comni's `static/mobile/` route. The React/TypeScript/Vite production build succeeded in this workspace. The patch passed `git apply --reverse --check` against the modified Comni worktree.

## Connect the local runtime

Start `llama-server-lco.exe` on `127.0.0.1:8080`, then open Comni's `/mobile/` page and choose **GGUF** from the turn screen. The panel connects to `http://127.0.0.1:8080/v1`, queries `/models`, streams text deltas, and exposes temperature, top-k, top-p, min-p, repetition/frequency/presence penalties, output token limit, seed, and stop sequences. The server permits browser CORS only from loopback origins.

The GGUF screen reads `/admin/models` and can switch between `.gguf` files already present directly in the configured models directory using `/admin/model`. It does not upload/import files. The server reloads a model using its current startup settings and restores the prior model if the requested load fails. Context length, CPU/GPU layers, mmap, LES slot bank/window, and predictor settings remain CLI startup settings. Tool calls are exposed by the API but this chat screen does not execute tools. Existing Comni MiniCPM-o pages remain available through the original navigation.

## Verification limits

- Production build: passed (`npm run build` and `npm run build:static`).
- Static route assets: generated under `static/mobile/`.
- API CORS: preflight/GET checked for localhost origins; non-local web origin is not allowed.
- Full Comni gateway/browser interaction: not yet tested because the Comni gateway was not running in this environment.
- Exact-model `/admin/models`, `/v1/models`, `/admin/model` reload, health, and follow-up chat passed on the rebuilt native server with the target LCO GGUF. The model folder contained only that GGUF, so switching between two distinct models remains untested.
- Continue tool calling, runtime context/LES controls, CUDA, and hybrid CPU/GPU remain unverified or incomplete.
