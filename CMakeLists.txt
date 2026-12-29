# Versão mínima do CMake exigida.
# 3.20 é um piso seguro e moderno: garante suporte estável a C++20
# e ao comportamento de "target-based" que usamos abaixo.
cmake_minimum_required(VERSION 3.20)

# Nome, versão e linguagens do projeto.
# LANGUAGES CXX evita que o CMake procure um compilador C sem necessidade.
project(IbiFX
    VERSION 0.0.1
    LANGUAGES CXX
)
# A interface web e o motor nativo comparam esta versão no início da sessão.
add_compile_definitions(IBIFX_VERSION="${PROJECT_VERSION}")

# Padrão da linguagem.
# STANDARD_REQUIRED ON  -> falha o configure se o compilador não suportar C++20
#                          (em vez de silenciosamente cair para C++17).
# EXTENSIONS OFF        -> usa -std=c++20 e não -std=gnu++20, mantendo o
#                          código portável entre compiladores.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Gera compile_commands.json no diretório de build.
# É o arquivo que clangd, VS Code e CLion usam para entender flags de
# compilação e oferecer navegação/diagnóstico corretos.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Um campo ausente num .nam vira exceção, e não abort ou acesso indefinido,
# dentro do nlohmann::json usado pelo core NAM. Vale para todos os alvos,
# para que exista uma única definição das funções inline da biblioteca.
# Veja src/JsonAssert.h.
set(IBIFX_JSON_ASSERT "${CMAKE_CURRENT_SOURCE_DIR}/src/JsonAssert.h")
if(MSVC)
    add_compile_options("/FI${IBIFX_JSON_ASSERT}")
else()
    add_compile_options("SHELL:-include \"${IBIFX_JSON_ASSERT}\"")
endif()

# Geradores single-config (Makefiles, Ninja) não têm build type padrão.
# Sem isto, o build sairia sem otimização e sem símbolos de debug.
# Geradores multi-config (Xcode, Visual Studio) escolhem no momento do build,
# por isso a condição os exclui.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# Flags de warning, guardadas numa variável.
#
# Agora existe mais de um alvo (a biblioteca, o executável e o teste), e os
# três devem ser compilados com o mesmo rigor. Repetir a lista em cada um
# convidaria ao esquecimento.
#
# No MSVC (Visual Studio / clang-cl):
#   /W4         nível de warning equivalente a -Wall -Wextra
#   /utf-8      trata os arquivos-fonte como UTF-8. Sem isto o MSVC usa a
#               codepage do sistema (1252 no Windows brasileiro), emite C4819
#               e pode corromper os acentos dos nossos comentários.
#   /permissive- modo de conformidade com o padrão C++. É o equivalente
#               conceitual do CMAKE_CXX_EXTENSIONS OFF definido acima.
# Biblioteca de threads do sistema.
#
# THREADS_PREFER_PTHREAD_FLAG faz o CMake usar -pthread em vez de -lpthread
# no Linux, que e a forma correta: a flag afeta compilacao e link, nao apenas
# o link. No macOS e no Windows o alvo resolve para nada, porque o suporte a
# threads ja vem embutido no compilador.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

if(MSVC)
    set(IBIFX_WARNINGS /W4 /utf-8 /permissive-)
else()
    set(IBIFX_WARNINGS -Wall -Wextra -Wpedantic)
endif()

# No MinGW, o runtime de C++ (libstdc++-6.dll, libgcc_s_seh-1.dll,
# libwinpthread-1.dll) é resolvido em tempo de execução pelo PATH do
# Windows. Numa máquina com mais de uma instalação de MinGW (Git, MSYS2,
# WinLibs...), cada uma carrega sua PRÓPRIA versão dessas DLLs, incompatíveis
# entre si — dependendo de qual aparece primeiro no PATH no momento de abrir
# o executável (varia entre terminal, ctest e clique duplo no Explorer), o
# Windows pode carregar a DLL de uma toolchain diferente da que compilou o
# binário e travar com "ponto de entrada não encontrado". Link estático do
# runtime elimina essa dependência: cada executável carrega seu runtime
# embutido, e o resultado deixa de depender de qual PATH o lançou.
if(MINGW)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++ -static")
    # O plugin CLAP é carregado dentro do processo do host, que não tem a
    # toolchain no PATH — o mesmo runtime embutido vale para ele.
    set(CMAKE_MODULE_LINKER_FLAGS "${CMAKE_MODULE_LINKER_FLAGS} -static-libgcc -static-libstdc++ -static")
endif()

# Liga o frontend desktop (Dear ImGui + SDL3, ver docs/adr/0001).
#
# Desligado, o configure evita SDL3 e Dear ImGui. O núcleo NAM, usado também
# pelo CLI e pelo render offline, ainda é baixado na primeira configuração.
option(IBIFX_BUILD_DESKTOP "Compilar o frontend desktop (Dear ImGui + SDL3, via FetchContent)" ON)

# NAM é um módulo do núcleo, disponível também no CLI e no render offline.
# O repositório do plugin contém iPlug2 e sua própria UI; só precisamos do
# NeuralAmpModelerCore. Fixar o commit evita trocar o formato/DSP sem revisão.
include(FetchContent)
FetchContent_Declare(
    nam_core
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG d3189ed482ded880c128bf312941266c4fa5ceec
    GIT_SUBMODULES Dependencies/eigen
    GIT_SUBMODULES_RECURSE FALSE
    SOURCE_SUBDIR __ibifx_external_source_only
)
FetchContent_MakeAvailable(nam_core)

file(GLOB NAM_DSP_SOURCES CONFIGURE_DEPENDS
    "${nam_core_SOURCE_DIR}/NAM/*.cpp"
    "${nam_core_SOURCE_DIR}/NAM/wavenet/*.cpp"
)
add_library(ibifx_nam_dsp STATIC ${NAM_DSP_SOURCES})
set_target_properties(ibifx_nam_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(ibifx_nam_dsp PUBLIC NAM_SAMPLE_FLOAT)
if(MSVC)
    target_compile_options(ibifx_nam_dsp PRIVATE /O2)
else()
    target_compile_options(ibifx_nam_dsp PRIVATE -O2)
endif()
target_include_directories(ibifx_nam_dsp SYSTEM PUBLIC
    "${nam_core_SOURCE_DIR}/NAM"
    "${nam_core_SOURCE_DIR}/Dependencies/eigen"
    "${nam_core_SOURCE_DIR}/Dependencies/nlohmann"
)

# miniaudio — a camada de plataforma para falar com o dispositivo de áudio.
#
# Vendorizada como um único header em third_party/, versão 0.11.25, domínio
# público (ou MIT-0, à escolha). Não precisa ser instalada nem baixada no
# build: está no repositório e compila junto.
#
# ALVO SEPARADO, DE PROPÓSITO
# Este é código de terceiros e não segue o nosso padrão. Compilá-lo sob
# -Wall -Wextra -Wpedantic produziria centenas de avisos que não podemos
# corrigir e que esconderiam os nossos. Por isso ele fica num alvo próprio,
# SEM as flags do IbiFX.
#
# O include é PUBLIC para que quem depende deste alvo enxergue o header, e é
# marcado como SYSTEM para que o compilador também silencie os avisos vindos
# de dentro dele.
add_library(ibifx_miniaudio STATIC
    src/platform/miniaudio_impl.cpp
)

target_include_directories(ibifx_miniaudio SYSTEM PUBLIC third_party/miniaudio)

# O miniaudio precisa das bibliotecas de áudio do sistema. No macOS são
# frameworks do CoreAudio; no Linux, dl/pthread/math; no Windows ele resolve
# sozinho pelas bibliotecas padrão.
if(APPLE)
    target_link_libraries(ibifx_miniaudio PUBLIC
        "-framework CoreFoundation"
        "-framework CoreAudio"
        "-framework AudioToolbox"
    )
elseif(UNIX)
    target_link_libraries(ibifx_miniaudio PUBLIC ${CMAKE_DL_LIBS} m Threads::Threads)
endif()

# A biblioteca com o código de verdade do IbiFX.
#
# POR QUE UMA BIBLIOTECA, E NÃO SÓ O EXECUTÁVEL
# Dois programas precisam do GainProcessor: o `ibifx` e o teste. Sem uma
# biblioteca, cada um teria de listar src/GainProcessor.cpp na sua própria
# lista de fontes — e todo arquivo novo teria de ser lembrado em dois
# lugares. Uma vez esquecido, o erro aparece só no linker, longe da causa.
#
# STATIC = o código é copiado para dentro de quem usa, na hora do link.
# Não gera .dll/.so, não há arquivo extra para distribuir. É o padrão
# sensato enquanto tudo é um programa só.
#
# Cada .cpp listado aqui vira um .o próprio; o linker costura depois.
# Headers (.h) NÃO entram: eles não são compilados sozinhos, são colados
# dentro dos .cpp pelo pré-processador, via #include.
add_library(ibifx_core STATIC
    src/GainProcessor.cpp
    src/Clipper.cpp
    src/SoftClipper.cpp
    src/TapeFinish.cpp
    src/ScreamerDrive.cpp
    src/ScreamerTone.cpp
    src/HallReverb.cpp
    src/SpaceReverb.cpp
    src/SpringReverb.cpp
    src/RodentFilter.cpp
    src/RodentDrive.cpp
    src/OrangeTurbo.cpp
    src/YellowDrive.cpp
    src/CleanBoost.cpp
    src/RoundFuzz.cpp
    src/GreenSiberian.cpp
    src/BakersfieldFuzz.cpp
    src/Limiter.cpp
    src/NoiseGate.cpp
    src/Compressor.cpp
    src/OrangeSqueeze.cpp
    src/IronClamp.cpp
    src/AnalogEcho.cpp
    src/Reverb.cpp
    src/AsymmetricClipper.cpp
    src/ToneStack.cpp
    src/AmpToneNetwork.cpp
    src/GraphicEQ.cpp
    src/StudioEQ.cpp
    src/StudioDynamics.cpp
    src/OutputAnalyzer.cpp
    src/PlateReverb.cpp
    src/HarmonicEffects.cpp
    src/ChannelStrip.cpp
    src/ModulationEffects.cpp
    src/FrequencyShifter.cpp
    src/AutoPan.cpp
    src/Preamp.cpp
    src/BlackfacePreamp.cpp
    src/BritPreamp.cpp
    src/JubileePreamp.cpp
    src/ModernPreamp.cpp
    src/IronheartPreamp.cpp
    src/IronheartInputStage.cpp
    src/IronheartTriodeStage.cpp
    src/IronheartChannelNetwork.cpp
    src/IronheartGainStages.cpp
    src/IronheartCathodeFollower.cpp
    src/IronheartToneNetwork.cpp
    src/IronheartOutputStage.cpp
    src/IronheartPowerSection.cpp
    src/IronheartMaster.cpp
    src/PowerAmp.cpp
    src/Tuner.cpp
    src/IRLoader.cpp
    src/Resampler.cpp
    src/Oversampler.cpp
    src/ConvolutionEngine.cpp
    src/Fft.cpp
    src/Cabinet.cpp
    src/MicBlend.cpp
    src/NamModel.cpp
    src/NamFile.cpp
    src/NamDiagnostics.cpp
    src/StreamResampler.cpp
    src/ModuleChain.cpp
    src/ParallelMarker.cpp
    src/DiLooper.cpp
    src/AudioModule.cpp
    src/Parameter.cpp
    src/Delay.cpp
    src/Chorus.cpp
    src/PitchShifter.cpp
    src/StereoEffects.cpp
    src/Rotovibe.cpp
    src/Wah.cpp
    src/Phaser.cpp
    src/Flanger.cpp
    src/SmoothedValue.cpp
    src/WavFile.cpp
    src/offline.cpp
    src/AudioGraph.cpp
    src/CommandQueue.cpp
    src/HighPassFilter.cpp
    src/PickupSimulator.cpp
    src/LowPassFilter.cpp
    src/Scene.cpp
    src/Preset.cpp
    src/Serialization.cpp
    src/PresetManager.cpp
    src/PedalboardChain.cpp
    src/ChainArgs.cpp
    src/MidiMapping.cpp
    src/MasterTransport.cpp
    src/Metronome.cpp
    src/DrumMachine.cpp
    src/BackingTrackPlayer.cpp
    src/TimeStretch.cpp
    src/TempoDetector.cpp
    src/NoteValue.cpp
    src/Recorder.cpp
    src/ReampRecorder.cpp
    src/PracticeSession.cpp
    src/GuitarLane.cpp
    src/GearLibrary.cpp
)
set_target_properties(ibifx_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Compila o mesmo DSP para WebAssembly, executa testes no Node e monta o
# protótipo AudioWorklet. CLI, dispositivo nativo de áudio e plugins ficam
# fora deste build.
if(EMSCRIPTEN)
    target_include_directories(ibifx_core PUBLIC src)
    target_compile_options(ibifx_core PRIVATE ${IBIFX_WARNINGS} -fwasm-exceptions)
    target_compile_options(ibifx_nam_dsp PRIVATE -fwasm-exceptions)
    target_link_libraries(ibifx_core PUBLIC Threads::Threads PRIVATE ibifx_nam_dsp)

    enable_testing()
    function(ibifx_add_wasm_test name)
        add_executable(test_wasm_${name} tests/test_${name}.cpp)
        target_compile_options(test_wasm_${name} PRIVATE -fwasm-exceptions)
        target_link_libraries(test_wasm_${name} PRIVATE ibifx_core)
        target_link_options(test_wasm_${name} PRIVATE -fwasm-exceptions)
        add_test(NAME wasm_${name} COMMAND test_wasm_${name})
    endfunction()

    ibifx_add_wasm_test(gain_processor)
    ibifx_add_wasm_test(wav_file)
    ibifx_add_wasm_test(scenes)
    ibifx_add_wasm_test(bypass)
    ibifx_add_wasm_test(module_chain)
    ibifx_add_wasm_test(fft)
    ibifx_add_wasm_test(cabinet)

    # Fatia vertical do navegador: ABI C, DSP e módulo ES para AudioWorklet.
    add_executable(ibifx_web apps/web/wasm_engine.cpp apps/engine/RigBindings.cpp apps/engine/RigAssembly.cpp
        apps/engine/PresetBridge.cpp)
    target_include_directories(ibifx_web PRIVATE apps/engine)
    target_compile_options(ibifx_web PRIVATE -fwasm-exceptions)
    target_link_libraries(ibifx_web PRIVATE ibifx_core)
    target_include_directories(ibifx_web SYSTEM PRIVATE "${nam_core_SOURCE_DIR}/Dependencies/nlohmann")
    target_link_options(ibifx_web PRIVATE
        -fwasm-exceptions
        --no-entry
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sENVIRONMENT=worklet
        -sSINGLE_FILE=1
        -sALLOW_MEMORY_GROWTH=0
        -sINITIAL_MEMORY=134217728
        -sFORCE_FILESYSTEM=1
        -sEXPORTED_FUNCTIONS=_ibifx_create,_ibifx_catalog_json,_ibifx_build_info,_ibifx_snapshot_json,_ibifx_last_error,_ibifx_destroy,_ibifx_buffer,_ibifx_right_buffer,_ibifx_latency_samples,_ibifx_process,_ibifx_set_parameter,_ibifx_set_bypassed,_ibifx_set_solo,_ibifx_is_solo,_ibifx_set_bypass_policy,_ibifx_set_gain_db,_ibifx_set_low_cut_hz,_ibifx_set_output_db,_ibifx_save_scene,_ibifx_set_scene,_ibifx_scene_mask,_ibifx_scenes_json,_ibifx_master_value,_ibifx_parameter_value,_ibifx_is_bypassed,_ibifx_pending,_ibifx_take_peak,_ibifx_loudness,_ibifx_reset_loudness,_ibifx_spectrum,_ibifx_spectrum_bands,_ibifx_take_reduction
        -sEXPORTED_RUNTIME_METHODS=HEAPF32,FS,UTF8ToString
    )
    set_target_properties(ibifx_web PROPERTIES
        OUTPUT_NAME ibifx-core
        SUFFIX .mjs
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/web"
    )
    # Presets na thread da interface: carregado só ao abrir ou salvar, com
    # memória que cresce sob demanda em vez dos 128 MB fixos do worklet.
    add_executable(ibifx_presets apps/web/wasm_presets.cpp apps/engine/RigAssembly.cpp
        apps/engine/PresetBridge.cpp)
    target_include_directories(ibifx_presets PRIVATE apps/engine)
    target_compile_options(ibifx_presets PRIVATE -fwasm-exceptions)
    target_link_libraries(ibifx_presets PRIVATE ibifx_core)
    target_include_directories(ibifx_presets SYSTEM PRIVATE "${nam_core_SOURCE_DIR}/Dependencies/nlohmann")
    target_link_options(ibifx_presets PRIVATE
        -fwasm-exceptions
        --no-entry
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sENVIRONMENT=web,node
        -sSINGLE_FILE=1
        -sALLOW_MEMORY_GROWTH=1
        -sEXPORTED_FUNCTIONS=_ibifx_preset_to_rig,_ibifx_rig_to_preset,_ibifx_preset_error,_ibifx_nam_report,_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToNewUTF8
    )
    set_target_properties(ibifx_presets PROPERTIES
        OUTPUT_NAME ibifx-presets
        SUFFIX .mjs
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/web"
    )
    # O frontend React é compilado separadamente pelo Vite (apps/web).
    configure_file(apps/web/processor.js "${CMAKE_BINARY_DIR}/web/processor.js" COPYONLY)
    configure_file("irs/Factory/Brit 4x12.wav" "${CMAKE_BINARY_DIR}/web/default-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Open 1x12.wav" "${CMAKE_BINARY_DIR}/web/open-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Brit 4x12 Closed.wav" "${CMAKE_BINARY_DIR}/web/brit-closed-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/V30 4x12.wav" "${CMAKE_BINARY_DIR}/web/v30-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Studio 2x12.wav" "${CMAKE_BINARY_DIR}/web/studio-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Open 1x12 American.wav" "${CMAKE_BINARY_DIR}/web/open-american-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Chime 2x12.wav" "${CMAKE_BINARY_DIR}/web/chime-cabinet.wav" COPYONLY)
    configure_file("irs/Factory/Tweed 4x10.wav" "${CMAKE_BINARY_DIR}/web/tweed-cabinet.wav" COPYONLY)
    return()
endif()

# A camada de plataforma, separada do core.
#
# O princípio 1 do ARCHITECTURE pede que o núcleo não conheça sistema
# operacional nem driver. Manter isto num alvo próprio torna a regra
# verificável: se alguém incluir miniaudio.h dentro do core, o build quebra,
# porque o ibifx_core não enxerga esse diretório.
add_library(ibifx_platform STATIC
    src/platform/AudioDevice.cpp
    src/platform/CallbackMonitor.cpp
    src/platform/LiveEngine.cpp
    src/platform/RigTransition.cpp
    src/platform/Terminal.cpp
    src/platform/TrackReader.cpp
)

target_include_directories(ibifx_platform PUBLIC src/platform)
target_compile_options(ibifx_platform PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_platform PUBLIC ibifx_core PRIVATE ibifx_miniaudio)

# Protocolo do motor nativo para hosts React (NativeHost). O callback
# continua no LiveEngine. Dois transportes usam a mesma biblioteca:
# stdin/stdout (ibifx_native_engine) e o WebView do ibifx_studio.
add_library(ibifx_native_host STATIC apps/engine/NativeHost.cpp apps/engine/GuitarTrack.cpp apps/engine/RigBindings.cpp
    apps/engine/RigAssembly.cpp apps/engine/PresetBridge.cpp)
target_include_directories(ibifx_native_host PUBLIC apps/engine)
target_include_directories(ibifx_native_host SYSTEM PUBLIC "${nam_core_SOURCE_DIR}/Dependencies/nlohmann")
target_compile_options(ibifx_native_host PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_native_host PUBLIC ibifx_platform)
# Também entram no plugin CLAP, que é uma biblioteca dinâmica.
set_target_properties(ibifx_native_host ibifx_platform ibifx_miniaudio PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_executable(ibifx_native_engine apps/engine/native_main.cpp)
target_link_libraries(ibifx_native_engine PRIVATE ibifx_native_host)
target_compile_options(ibifx_native_engine PRIVATE ${IBIFX_WARNINGS})

# IbiFX Studio: a interface React (apps/web/dist) numa janela nativa, com o
# WebView do sistema, e o áudio no NativeHost. Ver docs/studio.md.
# Ligado por padrão só no macOS, o único sistema validado até agora.
if(APPLE)
    set(IBIFX_STUDIO_DEFAULT ON)
else()
    set(IBIFX_STUDIO_DEFAULT OFF)
endif()
option(IBIFX_BUILD_STUDIO "Compilar o IbiFX Studio (React num WebView nativo)" ${IBIFX_STUDIO_DEFAULT})
if(IBIFX_BUILD_STUDIO)
    # choc (ISC): só headers. WebKit no macOS, WebView2 no Windows (sem SDK
    # extra), WebKitGTK no Linux.
    FetchContent_Declare(
        choc
        GIT_REPOSITORY https://github.com/Tracktion/choc.git
        GIT_TAG 80dac825ed75fc0d44dfe5cf79439f7b5344cbb4
        SOURCE_SUBDIR __ibifx_external_source_only
    )
    FetchContent_MakeAvailable(choc)

    add_executable(ibifx_studio WIN32 MACOSX_BUNDLE apps/studio/main.cpp)
    set_target_properties(ibifx_studio PROPERTIES
        OUTPUT_NAME "IbiFX Studio"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/apps/studio/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.ibifx.studio"
        MACOSX_BUNDLE_BUNDLE_NAME "IbiFX Studio"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
    target_include_directories(ibifx_studio SYSTEM PRIVATE "${choc_SOURCE_DIR}")
    target_compile_options(ibifx_studio PRIVATE ${IBIFX_WARNINGS})
    target_link_libraries(ibifx_studio PRIVATE ibifx_native_host)
    if(APPLE)
        target_sources(ibifx_studio PRIVATE src/gui/SceneMidi.cpp)
        target_include_directories(ibifx_studio PRIVATE src/gui)
        target_link_libraries(ibifx_studio PRIVATE "-framework Cocoa" "-framework WebKit" "-framework CoreMIDI"
            "-framework CoreFoundation")
        set(IBIFX_STUDIO_RESOURCES "$<TARGET_BUNDLE_CONTENT_DIR:ibifx_studio>/Resources")
    elseif(UNIX)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(gtk3 REQUIRED IMPORTED_TARGET gtk+-3.0)
        pkg_check_modules(webkit2 REQUIRED IMPORTED_TARGET webkit2gtk-4.1)
        target_link_libraries(ibifx_studio PRIVATE PkgConfig::gtk3 PkgConfig::webkit2)
        set(IBIFX_STUDIO_RESOURCES "$<TARGET_FILE_DIR:ibifx_studio>")
    else()
        set(IBIFX_STUDIO_RESOURCES "$<TARGET_FILE_DIR:ibifx_studio>")
    endif()
    # A interface (web/) e as IRs de fábrica viajam com o programa. Um alvo
    # próprio, sempre executado: a interface muda sem o executável mudar.
    add_custom_target(ibifx_studio_resources
        COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                "-DDESTINATION=${IBIFX_STUDIO_RESOURCES}" -P "${CMAKE_CURRENT_SOURCE_DIR}/apps/studio/CopyResources.cmake"
        VERBATIM)
    add_dependencies(ibifx_studio ibifx_studio_resources)
endif()

# Plugin CLAP: o IbiFX inteiro (com.ibifx.studio) e os três timbres fixos
# NAM + cabinet que projetos antigos já usam. O SDK é só de headers; modelos e
# IRs da pessoa continuam fora do repositório. Ver docs/plugin-clap.md.
FetchContent_Declare(
    clap_sdk
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG a47f6badb49d948fd009998f28309cdab78979c9
    SOURCE_SUBDIR __ibifx_external_source_only
)
FetchContent_MakeAvailable(clap_sdk)

add_library(ibifx_guitar_clap MODULE src/clap/IbiFXGuitarClap.cpp src/clap/IbiFXPlugin.cpp)
target_include_directories(ibifx_guitar_clap SYSTEM PRIVATE "${clap_sdk_SOURCE_DIR}/include")
target_compile_options(ibifx_guitar_clap PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_guitar_clap PRIVATE ibifx_native_host)
if(APPLE)
    # No macOS um .clap é um pacote: leva a interface e as IRs junto.
    set_target_properties(ibifx_guitar_clap PROPERTIES
        BUNDLE ON BUNDLE_EXTENSION clap OUTPUT_NAME "IbiFX"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/clap/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.ibifx.clap"
        MACOSX_BUNDLE_BUNDLE_NAME "IbiFX"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
    if(IBIFX_BUILD_STUDIO)
        target_sources(ibifx_guitar_clap PRIVATE src/clap/PluginWindow.cpp)
        target_include_directories(ibifx_guitar_clap PRIVATE apps/studio)
        target_include_directories(ibifx_guitar_clap SYSTEM PRIVATE "${choc_SOURCE_DIR}")
        target_compile_definitions(ibifx_guitar_clap PRIVATE IBIFX_CLAP_WINDOW)
        target_link_libraries(ibifx_guitar_clap PRIVATE "-framework Cocoa" "-framework WebKit")
        add_custom_target(ibifx_clap_resources
            COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
                    "-DDESTINATION=$<TARGET_BUNDLE_CONTENT_DIR:ibifx_guitar_clap>/Resources"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/apps/studio/CopyResources.cmake"
            VERBATIM)
        add_dependencies(ibifx_guitar_clap ibifx_clap_resources)

        # Abre a tela do plugin sem DAW, para desenvolver.
        add_executable(ibifx_clap_window EXCLUDE_FROM_ALL tools/clap_window.cpp)
        target_include_directories(ibifx_clap_window PRIVATE src/clap tests)
        target_include_directories(ibifx_clap_window SYSTEM PRIVATE "${choc_SOURCE_DIR}" "${clap_sdk_SOURCE_DIR}/include"
            "${nam_core_SOURCE_DIR}/Dependencies/nlohmann")
        target_link_libraries(ibifx_clap_window PRIVATE ibifx_core "-framework Cocoa" "-framework WebKit")
        add_dependencies(ibifx_clap_window ibifx_guitar_clap)
    endif()
else()
    set_target_properties(ibifx_guitar_clap PROPERTIES PREFIX "" SUFFIX ".clap")
endif()

# A ponte de presets fica fora do executável nativo para ser testada sozinha.
add_executable(test_preset_bridge tests/test_preset_bridge.cpp apps/engine/RigBindings.cpp
    apps/engine/RigAssembly.cpp apps/engine/PresetBridge.cpp)
target_include_directories(test_preset_bridge PRIVATE apps/engine tests)
target_include_directories(test_preset_bridge SYSTEM PRIVATE "${nam_core_SOURCE_DIR}/Dependencies/nlohmann")
target_link_libraries(test_preset_bridge PRIVATE ibifx_core)
target_compile_options(test_preset_bridge PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_preset_bridge PRIVATE IBIFX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

add_executable(ibifx_benchmark_chain EXCLUDE_FROM_ALL tools/benchmark_chain.cpp)
target_link_libraries(ibifx_benchmark_chain PRIVATE ibifx_platform)
target_compile_definitions(ibifx_benchmark_chain PRIVATE
    IBIFX_BENCH_PRESETS="${CMAKE_SOURCE_DIR}/presets/factory"
    IBIFX_BENCH_MODEL="${nam_core_SOURCE_DIR}/example_models/wavenet_a1_standard.nam"
    IBIFX_BENCH_IR="${CMAKE_SOURCE_DIR}/irs/Factory/Brit 4x12.wav")
target_compile_options(ibifx_benchmark_chain PRIVATE ${IBIFX_WARNINGS})

# A interface de terminal. É uma CAMADA sobre o engine, como pede o princípio
# 2 do ARCHITECTURE: ela lê estado para desenhar e envia comandos para
# alterar, sem calcular nada de áudio. Apagar este alvo não afetaria o DSP.
add_library(ibifx_tui STATIC
    src/tui/PedalboardUI.cpp
)

target_include_directories(ibifx_tui PUBLIC src/tui)
target_compile_options(ibifx_tui PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_tui PUBLIC ibifx_platform)

# Onde procurar os headers desta biblioteca.
#
# PUBLIC, e não PRIVATE: quem usar a ibifx_core herda este diretório
# automaticamente. É o que permite ao teste escrever #include "GainProcessor.h"
# sem saber em que pasta o arquivo mora.
target_include_directories(ibifx_core PUBLIC src)

# PRIVATE = as flags valem para compilar este alvo e não se propagam
# para quem depende dele. Warnings são assunto de quem escreve o código,
# não de quem o consome.
target_compile_options(ibifx_core PRIVATE ${IBIFX_WARNINGS})

# O Recorder (Fase 17) sobe sua própria thread de disco — PUBLIC para que
# quem ligar ibifx_core (inclusive os testes) herde o link, em vez de cada
# um redescobrir que precisa de Threads::Threads por conta própria.
target_link_libraries(ibifx_core PUBLIC Threads::Threads PRIVATE ibifx_nam_dsp)

# O executável: apenas o ponto de entrada, mais a biblioteca.
add_executable(ibifx
    src/main.cpp
)

target_compile_options(ibifx PRIVATE ${IBIFX_WARNINGS})
# ibifx_platform ja arrasta ibifx_core como dependencia PUBLIC.
target_link_libraries(ibifx PRIVATE ibifx_tui)

# Gera quatro trechos curtos para ouvir o Rotovibe sem instrumento conectado.
add_executable(ibifx_rotovibe_preview tools/rotovibe_preview.cpp)
target_compile_options(ibifx_rotovibe_preview PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_rotovibe_preview PRIVATE ibifx_core)

# Recria os seis presets versionados a partir das receitas da GearLibrary.
add_executable(ibifx_factory_presets tools/generate_factory_presets.cpp)
target_compile_options(ibifx_factory_presets PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_factory_presets PRIVATE ibifx_core)

# Mede todas as receitas com a mesma entrada; não é um benchmark de fidelidade.
add_executable(ibifx_oversampling_audit tools/oversampling_audit.cpp)
target_compile_options(ibifx_oversampling_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_oversampling_audit PRIVATE ibifx_core)

# Mede a soma de pares de IRs de microfone de um gabinete.
add_executable(ibifx_mic_blend_audit tools/mic_blend_audit.cpp)
target_compile_options(ibifx_mic_blend_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_mic_blend_audit PRIVATE ibifx_core)

add_executable(ibifx_amp_audit tools/amp_audit.cpp)
target_compile_options(ibifx_amp_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_amp_audit PRIVATE ibifx_core)

# Mede Drive e Tone no Green Screamer e exporta comparações com nível igualado.
add_executable(ibifx_screamer_audit tools/screamer_audit.cpp)
target_compile_options(ibifx_screamer_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_screamer_audit PRIVATE ibifx_core)

add_executable(ibifx_rodent_audit tools/rodent_audit.cpp)
target_compile_options(ibifx_rodent_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_rodent_audit PRIVATE ibifx_core)

# Mede ataque, recuperação e nivelamento do Orange Squeeze contra a receita anterior.
add_executable(ibifx_squeeze_audit tools/squeeze_audit.cpp)
target_compile_options(ibifx_squeeze_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_squeeze_audit PRIVATE ibifx_core)

# Mede palm mutes, acordes, ataque com Blend e recuperação do Iron Clamp.
add_executable(ibifx_clamp_audit tools/clamp_audit.cpp)
target_compile_options(ibifx_clamp_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_clamp_audit PRIVATE ibifx_core)

# Mede a resposta das bandas do Seven Band EQ e a interação entre elas.
add_executable(ibifx_eq_audit tools/eq_audit.cpp)
target_compile_options(ibifx_eq_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_eq_audit PRIVATE ibifx_core)

# Mede pico, nível e transições do Chrome Wah.
add_executable(ibifx_wah_audit tools/wah_audit.cpp)
target_compile_options(ibifx_wah_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_wah_audit PRIVATE ibifx_core)

# Mede vales, velocidade e Feedback do Orange Swirl.
add_executable(ibifx_phaser_audit tools/phaser_audit.cpp)
target_compile_options(ibifx_phaser_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_phaser_audit PRIVATE ibifx_core)

# Mede atraso, Color e estabilidade do Silver Siren.
add_executable(ibifx_flanger_audit tools/flanger_audit.cpp)
target_compile_options(ibifx_flanger_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_flanger_audit PRIVATE ibifx_core)

# Mede atraso, desafinação e nível do Ensemble e do Blue Chorus.
add_executable(ibifx_chorus_audit tools/chorus_audit.cpp)
target_compile_options(ibifx_chorus_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_chorus_audit PRIVATE ibifx_core)

# Mede vales, velocidade, vibrato e nível do Rotovibe.
add_executable(ibifx_rotovibe_audit tools/rotovibe_audit.cpp)
target_compile_options(ibifx_rotovibe_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_rotovibe_audit PRIVATE ibifx_core)

# Mede repetições e mudança de Time do Analog Echo.
add_executable(ibifx_echo_audit tools/echo_audit.cpp)
target_compile_options(ibifx_echo_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_echo_audit PRIVATE ibifx_core)

# Mede RT60, densidade e atraso por banda do Chapel Reverb e do Spring Room.
add_executable(ibifx_reverb_audit tools/reverb_audit.cpp)
target_compile_options(ibifx_reverb_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_reverb_audit PRIVATE ibifx_core)

# Mede a migração das variantes do Green Screamer para o modelo consolidado.
add_executable(ibifx_screamer_merge_audit tools/screamer_merge_audit.cpp)
target_compile_options(ibifx_screamer_merge_audit PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(ibifx_screamer_merge_audit PRIVATE ibifx_core)

# O frontend desktop (Fase 12, AI_GUIDELINES §36) — Dear ImGui + SDL3, a
# escolha registrada em docs/adr/0001-portabilidade-desktop-e-web.md: é a
# única dupla em que o mesmo código C++ de interface roda numa janela
# desktop e, mais tarde, no navegador via Emscripten.
#
# POR QUE FetchContent, E NÃO VENDORIZAR COMO O MINIAUDIO
# O miniaudio é um header único; SDL3 é uma biblioteca grande, com backend
# por sistema operacional. Vendorizá-la infla o repositório em dezenas de
# MB. FetchContent baixa o código-fonte na hora do configure (cacheado
# depois em build/_deps) e compila junto — o repositório continua leve, e
# o build continua em um comando só, ao custo de precisar de rede na
# primeira configuração.
if(IBIFX_BUILD_DESKTOP)
    include(FetchContent)

    # Builds estático, sem os exemplos/testes do próprio SDL3 — nada disso
    # nos interessa, e ligar isso tudo deixaria o configure bem mais lento.
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.4.16
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(SDL3)

    # Dear ImGui não publica CMakeLists.txt próprio — FetchContent só
    # baixa o fonte, e a lib é montada à mão aqui, no mesmo espírito do
    # ibifx_miniaudio: alvo próprio, sem os warnings do IbiFX aplicados a
    # código de terceiros, includes marcadas SYSTEM para o compilador
    # silenciar os avisos de dentro dele também.
    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.92.7
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(imgui)

    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
    )

    target_include_directories(imgui SYSTEM PUBLIC
        ${imgui_SOURCE_DIR}
        ${imgui_SOURCE_DIR}/backends
    )

    target_link_libraries(imgui PUBLIC SDL3::SDL3)

    # stb_image — leitor de PNG para os assets da janela (logo e imagens
    # dos equipamentos). Vendorizado em third_party/stb, versão 2.30
    # (commit 013ac3b), domínio público ou MIT. Mesmo esquema do
    # ibifx_miniaudio: alvo próprio, sem os warnings do IbiFX, include
    # SYSTEM.
    add_library(ibifx_stb STATIC
        src/gui/stb_image_impl.cpp
    )

    target_include_directories(ibifx_stb SYSTEM PUBLIC third_party/stb)

    # A camada de UI desktop, espelhando como ibifx_tui embrulha a
    # PedalboardUI: um alvo próprio, com o nosso rigor de warnings, que
    # depende de ibifx_platform (LiveEngine/AudioDevice) e do imgui.
    add_library(ibifx_gui STATIC
        src/gui/DesktopUI.cpp
        src/gui/GearSkins.cpp
    )

    target_include_directories(ibifx_gui PUBLIC src/gui)
    target_compile_options(ibifx_gui PRIVATE ${IBIFX_WARNINGS})
    target_link_libraries(ibifx_gui PUBLIC ibifx_platform imgui PRIVATE ibifx_stb)
    if(APPLE)
        target_sources(ibifx_gui PRIVATE src/gui/SceneMidi.cpp)
        target_link_libraries(ibifx_gui PRIVATE "-framework CoreMIDI" "-framework CoreFoundation")
    endif()

    add_executable(ibifx_desktop
        apps/desktop/main.cpp
    )

    target_compile_options(ibifx_desktop PRIVATE ${IBIFX_WARNINGS})
    target_link_libraries(ibifx_desktop PRIVATE ibifx_gui)

    # Ícone e "Detalhes" do .exe (ver apps/desktop/ibifx_desktop.rc.in).
    if(WIN32)
        enable_language(RC)
        set(IBIFX_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/brand/ibifx.ico")
        configure_file(apps/desktop/ibifx_desktop.rc.in
                       ${CMAKE_CURRENT_BINARY_DIR}/ibifx_desktop.rc @ONLY)
        target_sources(ibifx_desktop PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ibifx_desktop.rc)
    endif()

    # Build de distribuição: sem a janela preta de console atrás da janela
    # do app (quem baixa e dá duplo clique não espera ver um terminal).
    # Desligado por padrão porque no dia a dia o console mostra avisos úteis;
    # tools/package_windows.sh liga num diretório de build próprio. Os erros
    # fatais também viram uma caixa de mensagem (apps/desktop/main.cpp).
    option(IBIFX_DESKTOP_NO_CONSOLE "Gera ibifx_desktop sem janela de console (Windows)" OFF)
    # Só troca o subsistema; o ponto de entrada continua sendo o main() de
    # sempre (no MSVC, /ENTRY evita que o linker exija um WinMain).
    if(WIN32 AND IBIFX_DESKTOP_NO_CONSOLE)
        if(MINGW)
            target_link_options(ibifx_desktop PRIVATE -mwindows)
        elseif(MSVC)
            target_link_options(ibifx_desktop PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
        endif()
    endif()
endif()

# Liga o CTest, o executor de testes que vem junto com o CMake.
# Precisa vir ANTES do add_subdirectory abaixo, senão os add_test()
# de lá dentro não são registrados.
enable_testing()

# Lê o CMakeLists.txt da pasta tests/.
add_subdirectory(tests)
