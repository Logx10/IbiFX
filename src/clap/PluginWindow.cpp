#include "PluginWindow.h"

#include "PageFiles.h"

#include "choc/platform/choc_ObjectiveCHelpers.h"

#include <cstdlib>

namespace
{
using namespace pagefiles;
namespace objc = choc::objc;

// Os arquivos do rig, para a página reabrir um NAM ou IR que o projeto usa.
constexpr std::string_view kFiles = "/arquivos-do-rig/";

std::string unescape(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '%' && i + 2 < text.size())
        {
            out += static_cast<char>(std::strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        }
        else out += text[i];
    }
    return out;
}

class WebWindow final : public PluginWindow
{
public:
    explicit WebWindow(Setup setup)
        : m_setup(std::move(setup)), m_web(fs::weakly_canonical(m_setup.web)), m_upload(m_setup.files),
          m_log(std::getenv("IBIFX_STUDIO_LOG") != nullptr)
    {
        choc::ui::WebView::Options options;
        options.acceptsFirstMouseClick = true;
        options.transparentBackground = true;
        options.enableDebugMode = std::getenv("IBIFX_PLUGIN_INSPECTOR") != nullptr;
        options.fetchResource = [this](const std::string& path) { return fetch(path); };
        options.shouldAllowRequest = [](const choc::ui::WebView::Options::Request&) { return false; };
        options.webviewIsReady = [this](choc::ui::WebView& view) {
            // A página reconhece o plugin por esta função.
            view.bind("ibifxPlugin", [](const choc::value::ValueView&) { return choc::value::createBool(true); });
            bind(view, "ibifxNative", [this](const choc::value::ValueView& args) {
                const auto line = argument(args, 0);
                auto reply = m_setup.request(line);
                if (m_log && line.find("\"meters\"") == std::string::npos && line.find("\"state\"") == std::string::npos)
                    std::fprintf(stderr, "%.160s\n  -> %.160s\n", line.c_str(), reply.c_str());
                return reply;
            });
            bind(view, "ibifxStoreFile", [this](const choc::value::ValueView& args) {
                return Json{{"result", m_upload.receive(Json::parse(argument(args, 0)), argument(args, 1))}}.dump();
            });
            bind(view, "ibifxSavePreset", [this](const choc::value::ValueView& args) {
                return Json{{"result", savePreset(m_setup.presets, argument(args, 0), argument(args, 1))}}.dump();
            });
            view.navigate("");
        };
        m_view = std::make_unique<choc::ui::WebView>(options);
        if (!m_view->loadedOK()) throw std::runtime_error("o WebView do sistema não está disponível");
    }

    ~WebWindow() override
    {
        objc::call<void>(handle(), "removeFromSuperview");
    }

    bool attach(void* parent) override
    {
        CHOC_AUTORELEASE_BEGIN
        auto* host = static_cast<id>(parent);
        const auto bounds = objc::call<objc::CGRect>(host, "bounds");
        objc::call<void>(handle(), "setFrame:", bounds);
        // Acompanha a janela do host nas duas direções.
        objc::call<void>(handle(), "setAutoresizingMask:", static_cast<unsigned long>(2 | 16));
        objc::call<void>(host, "addSubview:", handle());
        CHOC_AUTORELEASE_END
        return true;
    }

    void resize(std::uint32_t width, std::uint32_t height) override
    {
        objc::call<void>(handle(), "setFrameSize:", objc::CGSize{static_cast<double>(width), static_cast<double>(height)});
    }

    void show(bool visible) override { objc::call<void>(handle(), "setHidden:", static_cast<BOOL>(!visible)); }

    void notify(const char* event, int detail) override
    {
        m_view->evaluateJavascript("window.dispatchEvent(new CustomEvent('" + std::string(event) + "', { detail: "
                                   + std::to_string(detail) + " }))");
    }

private:
    id handle() const { return static_cast<id>(m_view->getViewHandle()); }

    // Uma resposta JSON; o erro vai na resposta, nunca pelo host.
    template<class Work>
    static void bind(choc::ui::WebView& view, const char* name, Work work)
    {
        view.bind(name, [work](const choc::value::ValueView& args) {
            std::string reply;
            try { reply = work(args); }
            catch (const std::exception& error) { reply = Json{{"error", error.what()}}.dump(-1, ' ', false, Json::error_handler_t::replace); }
            return choc::value::createString(std::move(reply));
        });
    }

    std::optional<choc::ui::WebView::Options::Resource> fetch(const std::string& path) const
    {
        if (path.starts_with(kFiles))
        {
            // Só o nome: nada fora da pasta de arquivos do plugin.
            const auto name = fs::path(unescape(path.substr(kFiles.size()))).filename();
            if (auto bytes = readFile(m_setup.files / name))
            {
                choc::ui::WebView::Options::Resource resource;
                resource.data = std::move(*bytes);
                resource.mimeType = "application/octet-stream";
                return resource;
            }
            return std::nullopt;
        }
        if (!fs::is_regular_file(m_web / "index.html"))
            return choc::ui::WebView::Options::Resource(
                "<!doctype html><meta charset=\"utf-8\"><body style=\"font:16px system-ui;padding:40px;background:#16130f;color:#eee\">"
                "<h1>Interface não encontrada</h1><p>Rode <code>npm run build</code> em <code>apps/web</code> e compile o plugin de novo. "
                "O som e a automação funcionam sem ela.</p></body>", "text/html");
        return serve(m_web, path);
    }

    Setup m_setup;
    fs::path m_web;
    Upload m_upload;
    bool m_log;
    std::unique_ptr<choc::ui::WebView> m_view;
};
}

std::unique_ptr<PluginWindow> PluginWindow::open(Setup setup)
{
    return std::make_unique<WebWindow>(std::move(setup));
}
