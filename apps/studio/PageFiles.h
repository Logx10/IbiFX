#pragma once

// O que uma janela nativa oferece à página React: os arquivos da interface,
// a guarda dos NAM e IR escolhidos e a gravação de presets.
//
// Usado pela janela do plugin CLAP. O IbiFX Studio (main.cpp) ainda tem a
// própria cópia: a versão de Windows dele está por juntar, e trocar agora
// só criaria conflito. Depois dela, main.cpp passa a incluir este arquivo.
#include "json.hpp"

#include "choc/gui/choc_WebView.h"
#include "choc/memory/choc_Base64.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace pagefiles
{
namespace fs = std::filesystem;
using Json = nlohmann::json;

inline std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

inline std::string mimeType(const fs::path& path)
{
    const auto extension = lower(path.extension().string());
    if (extension == ".html") return "text/html";
    if (extension == ".js" || extension == ".mjs") return "text/javascript";
    if (extension == ".css") return "text/css";
    if (extension == ".json") return "application/json";
    if (extension == ".wasm") return "application/wasm";
    if (extension == ".png") return "image/png";
    if (extension == ".jpg" || extension == ".jpeg") return "image/jpeg";
    if (extension == ".svg") return "image/svg+xml";
    if (extension == ".wav") return "audio/wav";
    if (extension == ".ttf") return "font/ttf";
    if (extension == ".woff2") return "font/woff2";
    if (extension == ".txt") return "text/plain";
    return "application/octet-stream";
}

inline std::optional<std::vector<std::uint8_t>> readFile(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file), {});
}

// Serve só o que está dentro de web/; qualquer outro caminho é 404.
inline std::optional<choc::ui::WebView::Options::Resource> serve(const fs::path& web, std::string path)
{
    path = path.substr(0, path.find_first_of("?#"));
    if (path.empty() || path == "/") path = "/index.html";
    std::error_code error;
    const auto file = fs::weakly_canonical(web / fs::path(path).relative_path(), error);
    const auto relative = file.lexically_relative(web);
    if (error || relative.empty() || *relative.begin() == "..") return std::nullopt;
    auto bytes = readFile(file);
    if (!bytes) return std::nullopt;
    choc::ui::WebView::Options::Resource resource;
    resource.data = std::move(*bytes);
    resource.mimeType = mimeType(file);
    return resource;
}

// Um arquivo escolhido na tela chega em partes de alguns MB (uma faixa de
// prática pode ter centenas). Ao fim, vira <hash>-<nome> no cache: o mesmo
// arquivo escolhido duas vezes reaproveita a cópia.
class Upload
{
public:
    explicit Upload(fs::path folder) : m_folder(std::move(folder)) {}

    Json receive(const Json& meta, const std::string& base64)
    {
        if (meta.at("first").get<bool>()) begin(meta.at("name").get<std::string>(), meta.at("kind").get<std::string>());
        if (!m_file.is_open()) throw std::logic_error("Envio de arquivo fora de ordem");
        std::vector<std::uint8_t> bytes;
        if (!choc::base64::decodeToContainer(bytes, base64)) return fail("Arquivo ilegível");
        m_size += bytes.size();
        if (m_size > m_limit) return fail("Arquivo grande demais para este uso");
        for (auto byte : bytes) m_hash = (m_hash ^ byte) * 1099511628211ull;
        m_file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!m_file) return fail("Não foi possível guardar o arquivo");
        if (!meta.at("last").get<bool>()) return nullptr;
        m_file.close();
        char hash[17];
        std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(m_hash));
        const auto path = m_part.parent_path() / (std::string(hash) + "-" + m_name);
        std::error_code error;
        if (fs::exists(path)) fs::remove(m_part, error);
        else fs::rename(m_part, path);
        return path.string();
    }

private:
    void begin(const std::string& name, const std::string& kind)
    {
        if (m_file.is_open()) fail("");
        const auto extension = lower(fs::path(name).extension().string());
        const bool nam = kind == "nam", track = kind == "track";
        const bool music = track && (extension == ".mp3" || extension == ".flac");
        if (!(nam ? extension == ".nam" : extension == ".wav" || music) || (!nam && !track && kind != "ir"))
            throw std::invalid_argument(nam ? "Escolha um arquivo .nam"
                                        : track ? "Escolha uma faixa .wav, .mp3 ou .flac" : "Escolha um arquivo .wav");
        m_limit = (nam ? 32ull : track ? 1024ull : 4ull) * 1024 * 1024;
        // Só letras, números e pontuação simples no nome; o resto vira "_".
        m_name.clear();
        for (unsigned char c : fs::path(name).filename().string())
            m_name += std::isalnum(c) || c == '.' || c == '-' || c == ' ' || c == '_' || c >= 0x80 ? static_cast<char>(c) : '_';
        fs::create_directories(m_folder);
        m_part = m_folder / ("envio-" + m_name + ".part");
        m_file.open(m_part, std::ios::binary | std::ios::trunc);
        if (!m_file) throw std::runtime_error("Não foi possível guardar o arquivo");
        m_size = 0;
        m_hash = 1469598103934665603ull;
    }

    Json fail(const std::string& message)
    {
        m_file.close();
        std::error_code error;
        fs::remove(m_part, error);
        if (message.empty()) return nullptr;
        throw std::invalid_argument(message);
    }

    fs::path m_folder;
    std::ofstream m_file;
    fs::path m_part;
    std::string m_name;
    std::uint64_t m_size = 0, m_limit = 0, m_hash = 0;
};

// Grava um preset na pasta do usuário. O nome vem da página: fica só o nome
// do arquivo, com a extensão do IbiFX, sem pastas.
inline Json savePreset(const fs::path& folder, const std::string& fileName, const std::string& text)
{
    auto name = fs::path(fileName).filename().string();
    if (name.empty() || name.front() == '.' || lower(fs::path(name).extension().string()) != ".ibifxpreset"
        || text.size() > 1024 * 1024)
        throw std::invalid_argument("Nome de preset inválido");
    fs::create_directories(folder);
    const auto path = folder / name;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    if (!file) throw std::runtime_error("Não foi possível gravar o preset");
    return path.string();
}

inline std::string argument(const choc::value::ValueView& args, std::uint32_t index)
{
    if (!args.isArray() || args.size() <= index || !args[index].isString())
        throw std::invalid_argument("Pedido inválido");
    return std::string(args[index].getString());
}

}
