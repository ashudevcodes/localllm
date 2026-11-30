# LocalLLM

A single native Linux executable that prepares Ollama, chooses a supported GPU when one is available, falls back to CPU otherwise, downloads a model, verifies real inference, and optionally starts Libre WebUI. ComfyUI, SearXNG, OpenCode and RTK are available as opt-in components.

Target: Ubuntu 24.04
- tried and tested on server machines, but good enough to run on local machines

Nothing is installed unless you select a component. Running `./localai` with no options prints help.

## Quick start

```bash
./localai --ollama --webui --searxng
# or
./localai --opencode --rtk --humanizer
```

## Options

```text
--ollama             Install Ollama, pull a model, test inference
--webui              Start Libre WebUI with an Ollama server
--comfyui            Install and start ComfyUI
--searxng            Install and start SearXNG
--opencode           Install OpenCode and print a pairing link
--humanizer          Install the humanizer skill
--rtk                Install RTK and register its agent hooks

--model NAME         Ollama model (default: qwen3.5:2b on CPU, GPU model otherwise)
--context TOKENS     Context length (default: 4096)
--cpu-only           Force CPU inference even if a supported GPU is available

--webui-port PORT    Preferred Libre WebUI port (default: 8080)
--comfyui-port PORT  ComfyUI port (default: 8188)
--searxng-port PORT  SearXNG port (default: 8888)

--stop-ollama        Stop only the Ollama server
--stop-webui         Stop only Libre WebUI
--stop-comfyui       Stop only ComfyUI
--stop-searxng       Stop only SearXNG
--stop-all           Stop all managed services

-h, --help           Show help
```

The stop commands stop the matching server processes and keep downloaded models, chat data, and configuration. They do not uninstall Ollama or Libre WebUI.

`--model`, `--context`, and `--cpu-only` require `--ollama`. Each port option requires its matching component. Stop flags cannot be combined with setup flags.

Log output is colored on a terminal. Set `NO_COLOR=1` to turn color off.

This program stores its state, logs, PID files, and persistent JWT secret under `~/.localai/`.

## Build from source

```bash
sudo apt-get update
sudo apt-get install -y build-essential
make
```
## Dependencies

```bash
    ldd localai 
    linux-vdso.so.1 (0x00007fea1f87e000)
    libc.so.6 => /usr/lib/libc.so.6 (0x00007fea1f400000)
    /lib64/ld-linux-x86-64.so.2 => /usr/lib64/ld-linux-x86-64.so.2 (0x00007fea1f880000)
```

- `apt-get` for packages: `curl`, `ca-certificates`, `zstd`, `procps`, `pciutils`, `lshw`.
- Official Ollama installer and `ollama` for model management/inference.
- Node.js 22.22+ / `npx` for Libre WebUI.
- Official OpenCode installer for `--opencode`.
- Official RTK installer (`rtk-ai/rtk`) for `--rtk`; `rtk init` writes the Claude Code hook and OpenCode plugin.
- `curl` for API readiness and inference checks.
