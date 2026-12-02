# LocalLLM

A single native Linux executable that prepares Ollama, chooses a supported GPU when one is available, falls back to CPU otherwise, downloads a model, verifies real inference, and optionally starts Libre WebUI. ComfyUI, SearXNG, OpenCode and RTK are available as opt-in components.

Target: [Ubuntu](https://releases.ubuntu.com/24.04/) 24.04
- tried and tested on server machines, but good enough to run on local machines

Nothing is installed unless you select a component. Running `./localllm` with no options prints help.

## Diagnose without installing

`./localllm --doctor` checks the OS, privileges, network, tools, GPU/driver, ports, state files, and installed components. It does not install, start, or stop anything.

```bash
./localllm --doctor
./localllm --doctor --ollama
./localllm --doctor --webui --webui-port 8080
```

## Quick start

```bash
./localllm --ollama --webui --searxng
# or
./localllm --opencode --rtk --humanizer
```

## Options

```text
--ollama             Install Ollama, pull a model, test inference
--webui              Start Libre WebUI with an Ollama server
--comfyui            Install and start ComfyUI
--searxng            Install and start SearXNG
--opencode           Install OpenCode and print a pairing link
--humanizer          Install the humanizer skill
--superpowers        Install the Superpowers plugin + brainstorming skill via Bun
--rtk                Install RTK and register its agent hooks

--doctor             Diagnose the environment without installing anything

--model NAME         Ollama model (default: qwen3:8b on CPU, GPU model otherwise)
--context TOKENS     Context length (default: 4096; CPU profile: 8192)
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

When no GPU is available, LocalLLM creates `<model>-localllm` with `num_ctx=8192`; pass `--context` to override it. Ollama chooses the CPU thread count itself.

The stop commands stop the matching server processes and keep downloaded models, chat data, and configuration. They do not uninstall Ollama or Libre WebUI.

This program stores its state, logs, PID files, and persistent JWT secret under `~/.localllm/`.

## Build from source

```bash
sudo apt-get update
sudo apt-get install -y build-essential
make
```

## Dependencies

- Official [Ollama](https://ollama.com) installer and `ollama` for model management/inference.
- Bun for [Libre WebUI](https://librewebui.org/) and the [humanizer](https://github.com/blader/humanizer) skill. 
- Official [OpenCode](https://opencode.ai/) installer for `--opencode`.
- Official [RTK](https://www.rtk-ai.app/) installer (`rtk-ai/rtk`) for `--rtk`

## License

MIT. See [LICENSE](LICENSE).
