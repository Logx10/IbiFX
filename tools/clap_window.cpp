// Abre a tela do plugin CLAP numa janela, sem DAW: carrega o pacote .clap de
// verdade e o alimenta com silêncio, no ritmo de um host. Só para desenvolver;
// não abre nenhum dispositivo de áudio.
//
//   ibifx_clap_window build/IbiFX.clap [segundos até fechar]
#include "MiniClapHost.h"

#include "choc/gui/choc_DesktopWindow.h"
#include "choc/gui/choc_MessageLoop.h"

#include <chrono>
#include <cstdio>
#include <dlfcn.h>
#include <filesystem>
#include <memory>
#include <thread>

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "uso: ibifx_clap_window <IbiFX.clap> [segundos]\n"); return 1; }
    const auto bundle = std::filesystem::canonical(argv[1]);
    auto* library = dlopen((bundle / "Contents/MacOS/IbiFX").c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) { std::fprintf(stderr, "%s\n", dlerror()); return 1; }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(library, "clap_entry"));
    if (!entry || !entry->init(bundle.c_str())) return 1;

    choc::messageloop::initialise();
    {
        MiniClapHost daw(static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID)), "com.ibifx.studio");
        daw.start(48000, 512);
        std::atomic<bool> stop{false};
        std::thread audio([&] {
            std::vector<float> in(512), left(512), right(512);
            while (!stop)
            {
                daw.block(in.data(), left.data(), right.data(), 512);
                std::this_thread::sleep_for(std::chrono::microseconds(10667));
            }
        });

        const auto& gui = *daw.extension<clap_plugin_gui_t>(CLAP_EXT_GUI);
        std::uint32_t width = 0, height = 0;
        bool ok = gui.is_api_supported(daw.plugin, CLAP_WINDOW_API_COCOA, false)
            && gui.create(daw.plugin, CLAP_WINDOW_API_COCOA, false) && gui.get_size(daw.plugin, &width, &height);
        choc::ui::DesktopWindow window({100, 100, static_cast<int>(width), static_cast<int>(height)});
        window.setWindowTitle("IbiFX (plugin CLAP)");
        window.setResizable(true);
        window.windowClosed = [] { choc::messageloop::stop(); };
        // O que um host entrega é uma NSView; a da janela serve.
        clap_window_t parent{};
        parent.api = CLAP_WINDOW_API_COCOA;
        parent.cocoa = choc::objc::call<id>(static_cast<id>(window.getWindowHandle()), "contentView");
        ok = ok && gui.set_parent(daw.plugin, &parent) && gui.show(daw.plugin);
        std::printf(ok ? "janela aberta\n" : "a janela não abriu\n");
        std::fflush(stdout);
        window.setVisible(true);

        choc::messageloop::Timer pump(15, [&] {
            if (daw.callbacks.exchange(0)) daw.plugin->on_main_thread(daw.plugin);
            return true;
        });
        std::unique_ptr<choc::messageloop::Timer> closing;
        if (argc > 2) closing = std::make_unique<choc::messageloop::Timer>(std::atoi(argv[2]) * 1000, [] { choc::messageloop::stop(); return false; });
        if (ok) choc::messageloop::run();
        gui.destroy(daw.plugin);
        stop = true;
        audio.join();
        for (const auto& line : daw.logs) std::printf("%s\n", line.c_str());
    }
    entry->deinit();
    return 0;
}
