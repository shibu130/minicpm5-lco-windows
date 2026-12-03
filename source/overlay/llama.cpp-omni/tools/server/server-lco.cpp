#include "llama.h"
#include "common.h"
#include "chat.h"
#include "httplib.h"
#include <nlohmann/json.hpp>

#include <atomic>
#include <algorithm>
#include <cctype>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using json = nlohmann::ordered_json;

static void reply_error(httplib::Response & res, int status, const std::string & message) {
    res.status = status;
    res.set_content(json{{"error", {{"message", message}, {"type", "invalid_request_error"}}}}.dump(), "application/json");
}

static bool is_local_ui_origin(const std::string & origin) {
    const auto host_origin = [&](const std::string & host) {
        return origin == "http://" + host || origin.rfind("http://" + host + ":", 0) == 0 ||
               origin == "https://" + host || origin.rfind("https://" + host + ":", 0) == 0;
    };
    return host_origin("localhost") || host_origin("127.0.0.1") ||
           origin == "http://[::1]" || origin.rfind("http://[::1]:", 0) == 0 ||
           origin == "https://[::1]" || origin.rfind("https://[::1]:", 0) == 0;
}

static bool is_loopback_peer(const httplib::Request & req) {
    return req.remote_addr == "127.0.0.1" || req.remote_addr == "::1" || req.remote_addr == "::ffff:127.0.0.1";
}

static std::string token_piece(const llama_vocab * vocab, llama_token token) {
    char buf[1024];
    int n = llama_token_to_piece(vocab, token, buf, sizeof(buf), 0, true);
    return n > 0 ? std::string(buf, n) : std::string();
}

static std::string xml_unescape(std::string value) {
    const std::pair<const char *, const char *> entities[] = {
        {"&quot;", "\""}, {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"},
    };
    for (const auto & entity : entities) {
        size_t pos = 0;
        while ((pos = value.find(entity.first, pos)) != std::string::npos) {
            value.replace(pos, std::strlen(entity.first), entity.second);
            pos += std::strlen(entity.second);
        }
    }
    return value;
}

static json minicpm_tool_calls(const std::string & text) {
    json calls = json::array();
    size_t cursor = 0;
    while ((cursor = text.find("<function name=\"", cursor)) != std::string::npos) {
        const size_t name_start = cursor + std::strlen("<function name=\"");
        const size_t name_end = text.find("\">", name_start);
        if (name_end == std::string::npos) break;
        const std::string name = text.substr(name_start, name_end - name_start);
        const size_t body_end = text.find("</function>", name_end + 2);
        if (body_end == std::string::npos) break;
        const std::string body = text.substr(name_end + 2, body_end - name_end - 2);
        json args = json::object();
        size_t p = 0;
        while ((p = body.find("<param name=\"", p)) != std::string::npos) {
            const size_t key_start = p + std::strlen("<param name=\"");
            const size_t key_end = body.find("\">", key_start);
            if (key_end == std::string::npos) break;
            const size_t val_end = body.find("</param>", key_end + 2);
            if (val_end == std::string::npos) break;
            const std::string key = body.substr(key_start, key_end - key_start);
            const std::string val = xml_unescape(body.substr(key_end + 2, val_end - key_end - 2));
            try { args[key] = json::parse(val); } catch (...) { args[key] = val; }
            p = val_end + std::strlen("</param>");
        }
        calls.push_back({{"id", "call_" + std::to_string(calls.size() + 1)}, {"type", "function"},
            {"function", {{"name", name}, {"arguments", args.dump()}}}});
        cursor = body_end + std::strlen("</function>");
    }
    return calls;
}

int main(int argc, char ** argv) {
    std::string model_path;
    std::string models_dir;
    std::string host = "127.0.0.1";
    int port = 8080, n_ctx = 2048, n_batch = 512, n_threads = 6, n_gpu_layers = 0;
    int slot_bank = 0, moe_window = 0, lookahead_depth = 16, max_tokens_default = 256;
    int top_k_default = 40, repeat_last_n_default = 64;
    float temperature_default = 0.8f, top_p_default = 0.95f, min_p_default = 0.0f;
    float repeat_penalty_default = 1.0f, frequency_penalty_default = 0.0f, presence_penalty_default = 0.0f;
    uint32_t seed_default = LLAMA_DEFAULT_SEED;
    bool predictor = false, use_mmap = true;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "-m" || a == "--model") model_path = value();
        else if (a == "--models-dir") models_dir = value();
        else if (a == "--host") host = value();
        else if (a == "--port") port = std::stoi(value());
        else if (a == "-c" || a == "--ctx-size") n_ctx = std::stoi(value());
        else if (a == "-b" || a == "--batch-size") n_batch = std::stoi(value());
        else if (a == "-t" || a == "--threads") n_threads = std::stoi(value());
        else if (a == "-ngl" || a == "--gpu-layers") n_gpu_layers = std::stoi(value());
        else if (a == "--moe-slot-bank") slot_bank = std::stoi(value());
        else if (a == "--moe-decode-window") moe_window = std::stoi(value());
        else if (a == "--moe-lookahead-depth") lookahead_depth = std::stoi(value());
        else if (a == "--moe-predictor") predictor = true;
        else if (a == "--temperature") temperature_default = std::stof(value());
        else if (a == "--top-p") top_p_default = std::stof(value());
        else if (a == "--top-k") top_k_default = std::stoi(value());
        else if (a == "--min-p") min_p_default = std::stof(value());
        else if (a == "--repeat-penalty") repeat_penalty_default = std::stof(value());
        else if (a == "--repeat-last-n") repeat_last_n_default = std::stoi(value());
        else if (a == "--frequency-penalty") frequency_penalty_default = std::stof(value());
        else if (a == "--presence-penalty") presence_penalty_default = std::stof(value());
        else if (a == "--seed") seed_default = (uint32_t) std::stoul(value());
        else if (a == "--max-tokens") max_tokens_default = std::stoi(value());
        else if (a == "--no-mmap") use_mmap = false;
        else if (a == "-h" || a == "--help") {
            std::printf("Usage: llama-server-lco -m model.gguf [--models-dir DIR] [--host 127.0.0.1] [--port 8080] [-c 2048] [-b 512] [-t 6] [-ngl 0] [--no-mmap] [--temperature 0.8] [--top-k 40] [--top-p 0.95] [--min-p 0] [--repeat-penalty 1] [--repeat-last-n 64] [--frequency-penalty 0] [--presence-penalty 0] [--seed N] [--max-tokens 256] [--moe-slot-bank N] [--moe-decode-window N] [--moe-predictor --moe-lookahead-depth 16]\n");
            return 0;
        } else { std::fprintf(stderr, "Unknown option: %s\n", a.c_str()); return 2; }
    }
    if (model_path.empty()) { std::fprintf(stderr, "A model is required (-m model.gguf).\n"); return 2; }
    try {
        const auto initial_model = std::filesystem::canonical(model_path);
        model_path = initial_model.string();
        models_dir = std::filesystem::canonical(models_dir.empty() ? initial_model.parent_path() : std::filesystem::path(models_dir)).string();
        if (initial_model.parent_path() != std::filesystem::path(models_dir)) {
            std::fprintf(stderr, "The startup model must be directly inside --models-dir.\n"); return 2;
        }
    } catch (const std::exception & e) {
        std::fprintf(stderr, "Invalid model path or model directory: %s\n", e.what()); return 2;
    }
    if (n_ctx <= 0 || n_batch <= 0 || n_threads <= 0 || slot_bank < 0 || moe_window < 0 || lookahead_depth < 0 || lookahead_depth > 16 || max_tokens_default <= 0 || repeat_last_n_default < -1) {
        std::fprintf(stderr, "Invalid context, batch, thread, LES bank/window, or lookahead setting.\n"); return 2;
    }

    auto set_runtime_env = [](const char * name, const std::string & value) {
#ifdef _WIN32
        _putenv_s(name, value.c_str());
#else
        setenv(name, value.c_str(), 1);
#endif
    };
    ggml_backend_load_all();
    using model_ptr = std::unique_ptr<llama_model, decltype(&llama_model_free)>;
    using context_ptr = std::unique_ptr<llama_context, decltype(&llama_free)>;
    model_ptr model(nullptr, llama_model_free);
    context_ptr ctx(nullptr, llama_free);
    const llama_vocab * vocab = nullptr;
    common_chat_templates_ptr templates;
    auto configure_runtime_env = [&]() {
        set_runtime_env("LLAMA_MOE_DECODE_WINDOW", moe_window > 0 ? std::to_string(moe_window) : "0");
        set_runtime_env("LLAMA_MOE_LOOKAHEAD_PREFETCH", (predictor || lookahead_depth > 0) ? "1" : "0");
        set_runtime_env("LLAMA_MOE_LOOKAHEAD_PREFETCH_DEPTH", std::to_string(lookahead_depth));
    };
    auto load_runtime = [&](const std::string & path) -> bool {
        configure_runtime_env();
        llama_model_params mp = llama_model_default_params();
        mp.n_gpu_layers = n_gpu_layers;
        mp.moe_slot_bank = slot_bank;
        mp.moe_expert_predictor = predictor;
        mp.use_mmap = use_mmap;
        model_ptr next_model(llama_model_load_from_file(path.c_str(), mp), llama_model_free);
        if (!next_model) return false;
        llama_context_params cp = llama_context_default_params();
        cp.n_ctx = n_ctx;
        cp.n_batch = n_batch;
        cp.n_threads = n_threads;
        cp.n_threads_batch = n_threads;
        context_ptr next_ctx(llama_init_from_model(next_model.get(), cp), llama_free);
        if (!next_ctx) return false;
        if (lookahead_depth > 0) llama_set_moe_lookahead_prefetch_depth(next_ctx.get(), lookahead_depth);
        auto next_templates = common_chat_templates_init(next_model.get(), "");
        if (!next_templates) return false;
        vocab = llama_model_get_vocab(next_model.get());
        model = std::move(next_model);
        ctx = std::move(next_ctx);
        templates = std::move(next_templates);
        model_path = path;
        return true;
    };
    auto unload_runtime = [&]() {
        templates.reset();
        ctx.reset();
        model.reset();
        vocab = nullptr;
    };
    if (!load_runtime(model_path)) { std::fprintf(stderr, "Failed to load model or create its context.\n"); return 1; }

    httplib::Server server;
    std::mutex inference_mutex;
    server.set_post_routing_handler([](const httplib::Request & req, httplib::Response & res) {
        const std::string origin = req.get_header_value("Origin");
        if (!is_local_ui_origin(origin)) return;
        res.set_header("Access-Control-Allow-Origin", origin);
        res.set_header("Vary", "Origin");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
    });
    server.Options(".*", [](const httplib::Request &, httplib::Response & res) {
        res.status = 204;
    });
    auto resolve_model_id = [&](const std::string & id, std::filesystem::path & resolved) {
        try {
            const std::filesystem::path requested(id);
            std::string extension = requested.extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return (char) std::tolower(c); });
            if (id.empty() || requested.filename().string() != id || extension != ".gguf") return false;
            const auto root = std::filesystem::canonical(models_dir);
            const auto candidate = std::filesystem::canonical(root / requested);
            if (!std::filesystem::is_regular_file(candidate) || candidate.parent_path() != root) return false;
            resolved = candidate;
            return true;
        } catch (...) {
            return false;
        }
    };
    server.Get("/health", [&](const httplib::Request &, httplib::Response & res) {
        std::lock_guard<std::mutex> lock(inference_mutex);
        if (!model || !ctx) { res.status = 503; res.set_content("{\"status\":\"unavailable\"}", "application/json"); return; }
        res.set_content("{\"status\":\"ok\"}", "application/json");
    });
    server.Get("/v1/models", [&](const httplib::Request &, httplib::Response & res) {
        std::lock_guard<std::mutex> lock(inference_mutex);
        const std::string id = std::filesystem::path(model_path).filename().string();
        res.set_content(json{{"object", "list"}, {"data", json::array({json{{"id", id}, {"object", "model"}, {"owned_by", "local"}, {"path", model_path}}})}}.dump(), "application/json");
    });
    server.Get("/admin/models", [&](const httplib::Request & req, httplib::Response & res) {
        if (!is_loopback_peer(req)) { reply_error(res, 403, "Model management is restricted to loopback clients"); return; }
        try {
            std::lock_guard<std::mutex> lock(inference_mutex);
            const std::string loaded_id = std::filesystem::path(model_path).filename().string();
            json entries = json::array();
            for (const auto & item : std::filesystem::directory_iterator(models_dir)) {
                if (!item.is_regular_file()) continue;
                std::string extension = item.path().extension().string();
                std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return (char) std::tolower(c); });
                if (extension != ".gguf") continue;
                const std::string id = item.path().filename().string();
                entries.push_back({{"id", id}, {"object", "model"}, {"owned_by", "local"},
                    {"bytes", item.file_size()}, {"loaded", id == loaded_id}});
            }
            std::sort(entries.begin(), entries.end(), [](const json & a, const json & b) { return a["id"].get<std::string>() < b["id"].get<std::string>(); });
            res.set_content(json{{"data", entries}, {"loaded_model", loaded_id}, {"models_dir", models_dir}}.dump(), "application/json");
        } catch (const std::exception & e) { reply_error(res, 500, e.what()); }
    });
    server.Post("/admin/model", [&](const httplib::Request & req, httplib::Response & res) {
        if (!is_loopback_peer(req)) { reply_error(res, 403, "Model management is restricted to loopback clients"); return; }
        try {
            const json body = json::parse(req.body);
            if (!body.contains("model") || !body["model"].is_string()) { reply_error(res, 400, "model must be a GGUF filename from /admin/models"); return; }
            std::filesystem::path target;
            if (!resolve_model_id(body["model"].get<std::string>(), target)) { reply_error(res, 404, "GGUF model was not found inside the configured models directory"); return; }
            std::lock_guard<std::mutex> lock(inference_mutex);
            const std::string previous_path = model_path;
            const std::string next_path = target.string();
            unload_runtime();
            if (!load_runtime(next_path)) {
                unload_runtime();
                const bool restored = load_runtime(previous_path);
                res.status = restored ? 500 : 503;
                res.set_content(json{{"error", {{"message", restored ? "Could not load requested model; previous model restored" : "Could not load requested model or restore previous model"}, {"type", "server_error"}}}}.dump(), "application/json");
                return;
            }
            const std::string loaded_id = std::filesystem::path(model_path).filename().string();
            res.set_content(json{{"status", "loaded"}, {"model", loaded_id}, {"path", model_path},
                {"context_length", n_ctx}}.dump(), "application/json");
        } catch (const std::exception & e) { reply_error(res, 400, e.what()); }
    });
    server.Post("/v1/chat/completions", [&](const httplib::Request & req, httplib::Response & res) {
        try {
            const json body = json::parse(req.body);
            if (!body.contains("messages") || !body["messages"].is_array()) { reply_error(res, 400, "messages must be an array"); return; }
            std::vector<common_chat_msg> messages = common_chat_msgs_parse_oaicompat(body["messages"]);
            common_chat_templates_inputs in;
            in.messages = std::move(messages);
            in.use_jinja = true;
            if (body.contains("tools") && body["tools"].is_array()) {
                for (const auto & tool : body["tools"]) {
                    if (!tool.contains("function")) continue;
                    const auto & f = tool["function"];
                    common_chat_tool t;
                    t.name = f.value("name", std::string());
                    t.description = f.value("description", std::string());
                    t.parameters = f.value("parameters", json::object()).dump();
                    in.tools.push_back(std::move(t));
                }
                if (body.contains("tool_choice") && body["tool_choice"].is_string()) {
                    in.tool_choice = common_chat_tool_choice_parse_oaicompat(body["tool_choice"].get<std::string>());
                }
            }
            auto chat = common_chat_templates_apply(templates.get(), in);
            if (chat.prompt.empty()) { reply_error(res, 400, "Could not render model chat template"); return; }
            auto inference_guard = std::make_shared<std::unique_lock<std::mutex>>(inference_mutex);
            llama_memory_clear(llama_get_memory(ctx.get()), true);
            const int n_prompt = -llama_tokenize(vocab, chat.prompt.c_str(), chat.prompt.size(), nullptr, 0, true, true);
            if (n_prompt <= 0 || n_prompt >= n_ctx) { reply_error(res, 400, "Prompt exceeds context or tokenization failed"); return; }
            std::vector<llama_token> tokens((size_t)n_prompt);
            if (llama_tokenize(vocab, chat.prompt.c_str(), chat.prompt.size(), tokens.data(), tokens.size(), true, true) < 0) { reply_error(res, 400, "Tokenization failed"); return; }
            auto batch = llama_batch_get_one(tokens.data(), (int)tokens.size());
            if (llama_decode(ctx.get(), batch) != 0) { reply_error(res, 500, "Prompt evaluation failed"); return; }
            auto * sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
            if (!chat.grammar.empty()) {
                llama_sampler_chain_add(sampler, llama_sampler_init_grammar(vocab, chat.grammar.c_str(), "root"));
            }
            const float temp = body.value("temperature", temperature_default);
            const int top_k = body.value("top_k", top_k_default);
            const float top_p = body.value("top_p", top_p_default);
            const float min_p = body.value("min_p", min_p_default);
            const float repeat_penalty = body.value("repeat_penalty", repeat_penalty_default);
            const int repeat_last_n = body.value("repeat_last_n", repeat_last_n_default);
            const float frequency_penalty = body.value("frequency_penalty", frequency_penalty_default);
            const float presence_penalty = body.value("presence_penalty", presence_penalty_default);
            const uint32_t seed = body.value("seed", seed_default);
            if (temp < 0 || top_k < 0 || top_p < 0 || top_p > 1 || min_p < 0 || min_p > 1 || repeat_penalty <= 0 || repeat_last_n < -1) {
                llama_sampler_free(sampler);
                reply_error(res, 400, "Invalid sampling parameter range");
                return;
            }
            if (repeat_penalty != 1.0f || frequency_penalty != 0.0f || presence_penalty != 0.0f) {
                llama_sampler_chain_add(sampler, llama_sampler_init_penalties(repeat_last_n, repeat_penalty, frequency_penalty, presence_penalty));
            }
            if (temp <= 0.0f) llama_sampler_chain_add(sampler, llama_sampler_init_greedy());
            else {
                if (top_k > 0) llama_sampler_chain_add(sampler, llama_sampler_init_top_k(top_k));
                llama_sampler_chain_add(sampler, llama_sampler_init_top_p(top_p, 1));
                if (min_p > 0.0f) llama_sampler_chain_add(sampler, llama_sampler_init_min_p(min_p, 1));
                llama_sampler_chain_add(sampler, llama_sampler_init_temp(temp));
                llama_sampler_chain_add(sampler, llama_sampler_init_dist(seed));
            }
            const int limit = std::clamp(body.value("max_tokens", max_tokens_default), 1, std::max(1, n_ctx - n_prompt));
            std::vector<std::string> stop_sequences;
            if (body.contains("stop")) {
                const auto & stop = body["stop"];
                if (stop.is_string()) {
                    stop_sequences.push_back(stop.get<std::string>());
                } else if (stop.is_array()) {
                    for (const auto & item : stop) {
                        if (!item.is_string()) {
                            llama_sampler_free(sampler);
                            reply_error(res, 400, "stop must be a string or an array of strings");
                            return;
                        }
                        stop_sequences.push_back(item.get<std::string>());
                    }
                } else {
                    llama_sampler_free(sampler);
                    reply_error(res, 400, "stop must be a string or an array of strings");
                    return;
                }
                stop_sequences.erase(std::remove_if(stop_sequences.begin(), stop_sequences.end(),
                    [](const std::string & s) { return s.empty(); }), stop_sequences.end());
            }
            const bool has_tools = body.contains("tools") && body["tools"].is_array() && !body["tools"].empty();
            if (body.value("stream", false) && !has_tools) {
                struct stream_state {
                    llama_context * ctx = nullptr;
                    const llama_vocab * vocab = nullptr;
                    llama_sampler * sampler = nullptr;
                    std::shared_ptr<std::unique_lock<std::mutex>> inference_guard;
                    std::vector<std::string> stop_sequences;
                    std::string pending;
                    std::string id;
                    std::string model_name;
                    std::time_t created = 0;
                    int limit = 0;
                    int generated = 0;
                    bool started = false;
                    ~stream_state() { if (sampler) llama_sampler_free(sampler); }
                };
                auto state = std::make_shared<stream_state>();
                state->ctx = ctx.get();
                state->vocab = vocab;
                state->sampler = sampler;
                state->inference_guard = inference_guard;
                state->stop_sequences = std::move(stop_sequences);
                state->id = "chatcmpl-local";
                state->model_name = body.value("model", model_path);
                state->created = std::time(nullptr);
                state->limit = limit;
                auto event = [state](json delta, json finish_reason) {
                    return std::string("data: ") + json{{"id", state->id}, {"object", "chat.completion.chunk"},
                        {"created", state->created}, {"model", state->model_name},
                        {"choices", json::array({json{{"index", 0}, {"delta", std::move(delta)}, {"finish_reason", std::move(finish_reason)}}})}}.dump() + "\n\n";
                };
                res.set_header("Cache-Control", "no-cache");
                res.set_header("X-Accel-Buffering", "no");
                res.set_chunked_content_provider("text/event-stream",
                    [state, event](size_t, httplib::DataSink & sink) mutable {
                        auto write = [&](const std::string & data) { return sink.write(data.data(), data.size()); };
                        if (!state->started) {
                            state->started = true;
                            return write(event(json{{"role", "assistant"}}, nullptr));
                        }
                        auto finish = [&](const char * reason) {
                            if (!state->pending.empty()) {
                                if (!write(event(json{{"content", state->pending}}, nullptr))) return false;
                                state->pending.clear();
                            }
                            if (!write(event(json::object(), reason))) return false;
                            if (!write("data: [DONE]\n\n")) return false;
                            sink.done();
                            return true;
                        };
                        for (;;) {
                            if (state->generated >= state->limit) return finish("length");
                            llama_token tok = llama_sampler_sample(state->sampler, state->ctx, -1);
                            if (llama_vocab_is_eog(state->vocab, tok)) return finish("stop");
                            ++state->generated;
                            state->pending += token_piece(state->vocab, tok);
                            size_t stop_at = std::string::npos;
                            for (const auto & sequence : state->stop_sequences) {
                                const size_t pos = state->pending.find(sequence);
                                if (pos != std::string::npos && (stop_at == std::string::npos || pos < stop_at)) {
                                    stop_at = pos;
                                }
                            }
                            if (stop_at != std::string::npos) {
                                const std::string visible = state->pending.substr(0, stop_at);
                                state->pending.clear();
                                if (!visible.empty() && !write(event(json{{"content", visible}}, nullptr))) return false;
                                return finish("stop");
                            }
                            size_t hold = 0;
                            for (const auto & sequence : state->stop_sequences) {
                                const size_t max_prefix = std::min(sequence.size() - 1, state->pending.size());
                                for (size_t n = max_prefix; n > hold; --n) {
                                    if (state->pending.compare(state->pending.size() - n, n, sequence, 0, n) == 0) {
                                        hold = n;
                                        break;
                                    }
                                }
                            }
                            const size_t emit_count = state->pending.size() - hold;
                            if (emit_count > 0) {
                                const std::string visible = state->pending.substr(0, emit_count);
                                state->pending.erase(0, emit_count);
                                if (!write(event(json{{"content", visible}}, nullptr))) return false;
                                auto batch = llama_batch_get_one(&tok, 1);
                                if (llama_decode(state->ctx, batch) != 0) return finish("length");
                                return true;
                            }
                            auto batch = llama_batch_get_one(&tok, 1);
                            if (llama_decode(state->ctx, batch) != 0) return finish("length");
                        }
                    },
                    [state](bool) { state->inference_guard.reset(); });
                return;
            }
            std::string output;
            int generated = 0;
            const char * finish_reason = "length";
            for (int i = 0; i < limit; ++i) {
                llama_token tok = llama_sampler_sample(sampler, ctx.get(), -1);
                if (llama_vocab_is_eog(vocab, tok)) { finish_reason = "stop"; break; }
                ++generated;
                output += token_piece(vocab, tok);
                size_t stop_at = std::string::npos;
                for (const auto & sequence : stop_sequences) {
                    const size_t pos = output.find(sequence);
                    if (pos != std::string::npos && (stop_at == std::string::npos || pos < stop_at)) {
                        stop_at = pos;
                    }
                }
                if (stop_at != std::string::npos) {
                    output.resize(stop_at);
                    finish_reason = "stop";
                    break;
                }
                batch = llama_batch_get_one(&tok, 1);
                if (llama_decode(ctx.get(), batch) != 0) break;
            }
            llama_sampler_free(sampler);
            common_chat_parser_params pp(chat);
            pp.parser.load(chat.parser);
            auto parsed = common_chat_parse(output, false, pp);
            json message = parsed.to_json_oaicompat();
            if (!message.contains("role")) message["role"] = "assistant";
            const json native_tool_calls = minicpm_tool_calls(output);
            if (!native_tool_calls.empty()) {
                message["content"] = nullptr;
                message["tool_calls"] = native_tool_calls;
                finish_reason = "tool_calls";
            }
            const std::string id = "chatcmpl-local";
            const auto created = std::time(nullptr);
            if (body.value("stream", false)) {
                json delta = message;
                delta.erase("role");
                json event = {{"id", id}, {"object", "chat.completion.chunk"}, {"created", created},
                    {"model", body.value("model", model_path)}, {"choices", json::array({json{{"index", 0}, {"delta", delta}, {"finish_reason", nullptr}}})}};
                std::string sse = "data: " + event.dump() + "\n\n";
                event["choices"][0]["delta"] = json::object();
                event["choices"][0]["finish_reason"] = finish_reason;
                sse += "data: " + event.dump() + "\n\n";
                sse += "data: [DONE]\n\n";
                res.set_header("Cache-Control", "no-cache");
                res.set_content(sse, "text/event-stream");
                return;
            }
            res.set_content(json{{"id", id}, {"object", "chat.completion"}, {"created", created},
                {"model", body.value("model", model_path)}, {"choices", json::array({json{{"index", 0}, {"message", message}, {"finish_reason", finish_reason}}})},
                {"usage", {{"prompt_tokens", n_prompt}, {"completion_tokens", generated}, {"total_tokens", n_prompt + generated}}}}.dump(), "application/json");
        } catch (const std::exception & e) { reply_error(res, 400, e.what()); }
    });
    std::printf("OpenAI-compatible server listening at http://%s:%d/v1\n", host.c_str(), port);
    return server.listen(host, port) ? 0 : 1;
}
