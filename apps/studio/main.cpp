// IbiFX Studio: a interface React numa janela nativa, com o áudio em C++.
//
// A página é o mesmo apps/web/dist do navegador, servida direto da memória
// para o WebView do sistema (WebKit no macOS, WebView2 no Windows), sem
// servidor de rede. Em vez do WASM, a página fala com o NativeHost, o mesmo
// protocolo do ibifx_native_engine, por duas funções JavaScript:
//
//   ibifxNative(linha)          um pedido JSON, uma resposta JSON
//   ibifxStoreFile(nome, b64)   guarda um NAM ou IR escolhido na tela e
//                               devolve o caminho no disco
//
// As duas rodam na thread da janela, que é a thread de controle do motor.
// O callback de áudio continua só no LiveEngine.
#include "NativeHost.h"

#include "choc/gui/choc_DesktopWindow.h"
#include "choc/gui/choc_MessageLoop.h"
#include "choc/gui/choc_WebView.h"
#include "choc/memory/choc_Base64.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include "SceneMidi.h"
#include <mach-o/dyld.h>
#elif defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#endif

namespace
{
namespace fs = std::filesystem;
using Json = NativeHost::Json;

fs::path executablePath(const char* argv0)
{
#if defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string path(size, '\0');
    if (_NSGetExecutablePath(path.data(), &size) == 0) return fs::weakly_canonical(path.c_str());
#elif defined(_WIN32)
    std::wstring path(32768, L'\0');
    const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (length > 0) return fs::path(path.substr(0, length));
#else
    std::error_code error;
    const auto path = fs::read_symlink("/proc/self/exe", error);
    if (!error) return path;
#endif
    return fs::absolute(argv0);
}

// Pastas instaladas: dentro do .app no macOS, ao lado do executável nos
// outros sistemas. O instalador copia web/ (o dist) e irs/Factory.
fs::path resourceFolder(const fs::path& executable)
{
    const auto folder = executable.parent_path();
#if defined(__APPLE__)
    if (fs::exists(folder / "../Resources/web")) return fs::weakly_canonical(folder / "../Resources");
#endif
    return folder;
}

// Arquivos escolhidos na tela ficam no cache do usuário, nunca no pacote.
fs::path cacheFolder()
{
#if defined(_WIN32)
    if (const char* local = std::getenv("LOCALAPPDATA")) return fs::path(local) / "IbiFX" / "arquivos";
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME")) return fs::path(home) / "Library/Caches/IbiFX/arquivos";
#else
    if (const char* cache = std::getenv("XDG_CACHE_HOME")) return fs::path(cache) / "IbiFX" / "arquivos";
    if (const char* home = std::getenv("HOME")) return fs::path(home) / ".cache/IbiFX/arquivos";
#endif
    return fs::temp_directory_path() / "IbiFX" / "arquivos";
}

std::string lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string mimeType(const fs::path& path)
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

std::optional<std::vector<std::uint8_t>> readFile(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file), {});
}

// Serve só o que está dentro de web/; qualquer outro caminho é 404.
std::optional<choc::ui::WebView::Options::Resource> serve(const fs::path& web, std::string path)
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

// Gravações ficam na pasta de música do usuário, à vista.
fs::path recordingsFolder()
{
#if defined(_WIN32)
    if (const char* home = std::getenv("USERPROFILE")) return fs::path(home) / "Music" / "IbiFX";
#else
    if (const char* home = std::getenv("HOME")) return fs::path(home) / "Music" / "IbiFX";
#endif
    return fs::temp_directory_path() / "IbiFX";
}

// Um arquivo escolhido na tela chega em partes de alguns MB (uma faixa de
// prática pode ter centenas). Ao fim, vira <hash>-<nome> no cache: o mesmo
// arquivo escolhido duas vezes reaproveita a cópia.
class Upload
{
public:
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
        const auto folder = cacheFolder();
        fs::create_directories(folder);
        m_part = folder / ("envio-" + m_name + ".part");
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

    std::ofstream m_file;
    fs::path m_part;
    std::string m_name;
    std::uint64_t m_size = 0, m_limit = 0, m_hash = 0;
};

// Grava um preset na pasta do usuário. O nome vem da página: fica só o nome
// do arquivo, com a extensão do IbiFX, sem pastas.
Json savePreset(const fs::path& folder, const std::string& fileName, const std::string& text)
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

// Mostra uma gravação no Finder ou no Explorer. Só caminhos da pasta de
// gravações: a página não abre nada fora dela.
bool reveal(const fs::path& folder, const fs::path& target)
{
    std::error_code error;
    const auto path = fs::weakly_canonical(target, error);
    const auto relative = path.lexically_relative(fs::weakly_canonical(folder, error));
    if (error || relative.empty() || *relative.begin() == "..") return false;
#if defined(__APPLE__)
    const auto command = "open -R '" + path.string() + "'";
#elif defined(_WIN32)
    const auto command = "explorer /select,\"" + path.string() + "\"";
#else
    const auto command = "xdg-open '" + path.parent_path().string() + "'";
#endif
    // O caminho veio do próprio host (pasta de gravações) e não tem aspas.
    if (path.string().find_first_of("'\"") != std::string::npos) return false;
    return std::system(command.c_str()) == 0;
}

std::string argument(const choc::value::ValueView& args, std::uint32_t index)
{
    if (!args.isArray() || args.size() <= index || !args[index].isString())
        throw std::invalid_argument("Pedido inválido");
    return std::string(args[index].getString());
}

const char* kMissingPage = R"(<!doctype html><meta charset="utf-8"><body style="font:16px system-ui;padding:40px;background:#16130f;color:#eee">
<h1>Interface não encontrada</h1><p>Compile a interface com <code>npm run build</code> em <code>apps/web</code>
e compile o <code>ibifx_studio</code> de novo, ou passe a pasta com <code>--web</code>.</p></body>)";
}

int main(int argc, char** argv)
{
    const auto executable = executablePath(argv[0]);
    auto resources = resourceFolder(executable);
    auto web = resources / "web";
    bool inspector = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string flag = argv[i];
        if (flag == "--web" && i + 1 < argc) web = fs::absolute(argv[++i]);
        else if (flag == "--resources" && i + 1 < argc) resources = fs::absolute(argv[++i]);
        else if (flag == "--inspector") inspector = true;
    }
    web = fs::weakly_canonical(web);
    const bool log = std::getenv("IBIFX_STUDIO_LOG") != nullptr;

    // Duplex: a guitarra entra pela interface de áudio padrão do sistema.
    const auto recordings = recordingsFolder();
    NativeHost host(AudioDevice::Mode::Duplex, false, resources, recordings);
    Upload upload;

    choc::ui::setWindowsDPIAwareness();
    choc::messageloop::initialise();

    choc::ui::DesktopWindow window({100, 100, 1440, 900});
    window.setWindowTitle("IbiFX");
    window.setResizable(true);
    window.setMinimumSize(1024, 680);
    window.centreWithSize(1440, 900);
    window.windowClosed = [] { choc::messageloop::stop(); };

    const bool hasPage = fs::is_regular_file(web / "index.html");
    choc::ui::WebView::Options options;
    options.enableDebugMode = inspector;
    options.enableDebugInspector = inspector;
    options.acceptsFirstMouseClick = true;
    options.transparentBackground = true;
    options.fetchResource = [&](const std::string& path) -> std::optional<choc::ui::WebView::Options::Resource> {
        if (!hasPage) return choc::ui::WebView::Options::Resource(kMissingPage, "text/html");
        return serve(web, path);
    };
    // A página não navega para fora do pacote.
    options.shouldAllowRequest = [](const choc::ui::WebView::Options::Request&) { return false; };
    // As funções existem antes do primeiro script da página: main.tsx
    // escolhe o motor nativo ao encontrá-las.
    options.webviewIsReady = [&](choc::ui::WebView& view) {
        view.bind("ibifxNative", [&](const choc::value::ValueView& args) -> choc::value::Value {
            const auto request = argument(args, 0);
            auto reply = host.handleLine(request);
            // IBIFX_STUDIO_LOG=1 mostra o diálogo com a página, sem os medidores.
            if (log && request.find("\"meters\"") == std::string::npos)
                std::fprintf(stderr, "%.160s\n  -> %.160s\n", request.c_str(), reply.c_str());
            return choc::value::createString(std::move(reply));
        });
        view.bind("ibifxStoreFile", [&](const choc::value::ValueView& args) -> choc::value::Value {
            Json reply;
            try { reply["result"] = upload.receive(Json::parse(argument(args, 0)), argument(args, 1)); }
            catch (const std::exception& error) { reply = {{"error", error.what()}}; }
            return choc::value::createString(reply.dump());
        });
        view.bind("ibifxSavePreset", [&](const choc::value::ValueView& args) -> choc::value::Value {
            Json reply;
            try { reply["result"] = savePreset(recordings / "Presets", argument(args, 0), argument(args, 1)); }
            catch (const std::exception& error) { reply = {{"error", error.what()}}; }
            return choc::value::createString(reply.dump());
        });
        view.bind("ibifxReveal", [&](const choc::value::ValueView& args) -> choc::value::Value {
            return choc::value::createBool(reveal(recordings, argument(args, 0)));
        });
        view.navigate("");
    };

    choc::ui::WebView view(options);
    if (!view.loadedOK())
    {
        std::fprintf(stderr, "O WebView do sistema não está disponível.\n");
        return 1;
    }
    window.setContent(view.getViewHandle());

#if defined(__APPLE__)
    // Program Change troca a cena, como no desktop. A página só é avisada,
    // para marcar a cena ativa; a troca já aconteceu no motor.
    SceneMidi midi;
    midi.start();
    choc::messageloop::Timer midiTimer(15, [&] {
        const auto message = midi.poll();
        if (message.data1 >= 0)
        {
            const auto reply = Json::parse(host.handleLine(
                Json({{"type", "midi"}, {"program", message.data1}}).dump()));
            if (reply.contains("result") && reply["result"].is_number_integer())
                view.evaluateJavascript("window.dispatchEvent(new CustomEvent('ibifx-scene', { detail: "
                                        + std::to_string(reply["result"].get<int>()) + " }))");
        }
        return true;
    });
#endif
    window.setVisible(true);
    window.toFront();
    choc::messageloop::run();
    return 0;
}
