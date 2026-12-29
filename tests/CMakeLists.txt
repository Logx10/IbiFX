# Um teste é apenas mais um executável.
#
# Não há mágica: ele tem seu próprio main(), é compilado como qualquer
# outro programa e pode ser executado direto no terminal.
#
# UM EXECUTÁVEL POR MÓDULO TESTADO
# Cada bloco abaixo é independente. Os dois .cpp de teste NÃO podem virar
# fontes de um mesmo executável: cada um tem seu próprio main(), sua própria
# variável `failures` e suas próprias check()/checkClose(). Juntá-los faria o
# linker encontrar cada um desses símbolos duas vezes e recusar o link.
#
# Manter separado também é melhor na prática: o CTest passa a reportar
# "gain_processor" e "clipper" como testes distintos, e uma falha aponta
# direto para o módulo culpado.

add_executable(test_gain_processor
    test_gain_processor.cpp
)

target_compile_options(test_gain_processor PRIVATE ${IBIFX_WARNINGS})

# Aqui está o motivo de existir a ibifx_core: o teste precisa do mesmo
# GainProcessor que o executável usa — não de uma cópia dele.
target_link_libraries(test_gain_processor PRIVATE ibifx_core)

add_executable(test_clipper
    test_clipper.cpp
)

target_compile_options(test_clipper PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_clipper PRIVATE ibifx_core)

add_executable(test_soft_clipper
    test_soft_clipper.cpp
)

target_compile_options(test_soft_clipper PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_soft_clipper PRIVATE ibifx_core)

add_executable(test_audio_module
    test_audio_module.cpp
)

target_compile_options(test_audio_module PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_audio_module PRIVATE ibifx_core)

add_executable(test_module_chain
    test_module_chain.cpp
)

target_compile_options(test_module_chain PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_module_chain PRIVATE ibifx_core)

add_executable(test_parameter
    test_parameter.cpp
)

target_compile_options(test_parameter PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_parameter PRIVATE ibifx_core)

add_executable(test_delay
    test_delay.cpp
)

target_compile_options(test_delay PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_delay PRIVATE ibifx_core)

add_executable(test_smoothed_value
    test_smoothed_value.cpp
)

target_compile_options(test_smoothed_value PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_smoothed_value PRIVATE ibifx_core)

add_executable(test_wav_file
    test_wav_file.cpp
)

target_compile_options(test_wav_file PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_wav_file PRIVATE ibifx_core)

add_executable(test_offline
    test_offline.cpp
)

target_compile_options(test_offline PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_offline PRIVATE ibifx_core)

add_executable(test_audio_graph
    test_audio_graph.cpp
)

target_compile_options(test_audio_graph PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_audio_graph PRIVATE ibifx_core)

# Este teste cria threads de verdade, entao precisa da biblioteca de threads
# do sistema. Threads::Threads e o alvo portavel do CMake para isso: resolve
# para -pthread no Linux, e para nada no macOS e no Windows, onde o suporte
# ja vem embutido.
add_executable(test_command_queue
    test_command_queue.cpp
)

target_compile_options(test_command_queue PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_command_queue PRIVATE ibifx_core Threads::Threads)

add_executable(test_scenes test_scenes.cpp)
target_compile_options(test_scenes PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_scenes PRIVATE
    IBIFX_NAM_TEST_MODEL="${nam_core_SOURCE_DIR}/example_models/lstm.nam"
    IBIFX_TEST_CABINET="${CMAKE_SOURCE_DIR}/irs/Factory/Brit 4x12.wav")
target_link_libraries(test_scenes PRIVATE ibifx_core Threads::Threads)
if(APPLE)
    target_sources(test_scenes PRIVATE ../src/gui/SceneMidi.cpp)
    target_link_libraries(test_scenes PRIVATE "-framework CoreMIDI" "-framework CoreFoundation")
endif()

add_executable(test_bypass test_bypass.cpp)
target_compile_options(test_bypass PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_bypass PRIVATE ibifx_core)

# Esses testes de plataforma usam o backend nulo, sem microfone.
add_executable(test_rig_transition test_rig_transition.cpp)
target_compile_options(test_rig_transition PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_rig_transition PRIVATE
    IBIFX_NAM_TEST_MODEL="${nam_core_SOURCE_DIR}/example_models/lstm.nam"
    IBIFX_TEST_CABINET="${CMAKE_SOURCE_DIR}/irs/Factory/Brit 4x12.wav")
target_link_libraries(test_rig_transition PRIVATE ibifx_platform Threads::Threads)

add_executable(test_live_engine
    test_live_engine.cpp
)

target_compile_options(test_live_engine PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_live_engine PRIVATE ibifx_platform Threads::Threads)

add_executable(test_track_reader
    test_track_reader.cpp
)
target_compile_options(test_track_reader PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_track_reader PRIVATE IBIFX_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data")
target_link_libraries(test_track_reader PRIVATE ibifx_platform Threads::Threads)

add_executable(test_high_pass_filter
    test_high_pass_filter.cpp
)

target_compile_options(test_high_pass_filter PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_high_pass_filter PRIVATE ibifx_core)

add_executable(test_pickup_simulator
    test_pickup_simulator.cpp
)

target_compile_options(test_pickup_simulator PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_pickup_simulator PRIVATE ibifx_core)
add_executable(test_low_pass_filter
    test_low_pass_filter.cpp
)

target_compile_options(test_low_pass_filter PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_low_pass_filter PRIVATE ibifx_core)

add_executable(test_limiter
    test_limiter.cpp
)

target_compile_options(test_limiter PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_limiter PRIVATE ibifx_core)

add_executable(test_noise_gate
    test_noise_gate.cpp
)

target_compile_options(test_noise_gate PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_noise_gate PRIVATE ibifx_core)

add_executable(test_compressor
    test_compressor.cpp
)

target_compile_options(test_compressor PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_compressor PRIVATE ibifx_core)

add_executable(test_reverb
    test_reverb.cpp
)

target_compile_options(test_reverb PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_reverb PRIVATE ibifx_core)

add_executable(test_asymmetric_clipper
    test_asymmetric_clipper.cpp
)

target_compile_options(test_asymmetric_clipper PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_asymmetric_clipper PRIVATE ibifx_core)

add_executable(test_tone_stack
    test_tone_stack.cpp
)

target_compile_options(test_tone_stack PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_tone_stack PRIVATE ibifx_core)

add_executable(test_preamp
    test_preamp.cpp
)

target_compile_options(test_preamp PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_preamp PRIVATE ibifx_core)

add_executable(test_brit_preamp
    test_brit_preamp.cpp
)

target_compile_options(test_brit_preamp PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_brit_preamp PRIVATE ibifx_core)

add_executable(test_amp_channels
    test_amp_channels.cpp
)

target_compile_options(test_amp_channels PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_amp_channels PRIVATE ibifx_core)

add_executable(test_jubilee_preamp
    test_jubilee_preamp.cpp
)

target_compile_options(test_jubilee_preamp PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_jubilee_preamp PRIVATE ibifx_core)

# O plugin CLAP inteiro, com um host mínimo no lugar do DAW. As fontes entram
# direto no teste (sem a janela), para os sanitizers verem os dois lados.
add_executable(test_clap_plugin test_clap_plugin.cpp ../src/clap/IbiFXGuitarClap.cpp ../src/clap/IbiFXPlugin.cpp)
target_include_directories(test_clap_plugin PRIVATE ../src/clap)
target_include_directories(test_clap_plugin SYSTEM PRIVATE "${clap_sdk_SOURCE_DIR}/include")
target_compile_options(test_clap_plugin PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_clap_plugin PRIVATE ibifx_native_host)
target_compile_definitions(test_clap_plugin PRIVATE IBIFX_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

add_executable(test_ironheart test_ironheart.cpp)
target_compile_options(test_ironheart PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart PRIVATE ibifx_core)
add_test(NAME ironheart COMMAND test_ironheart)

add_executable(test_ironheart_input_stage test_ironheart_input_stage.cpp)
target_compile_options(test_ironheart_input_stage PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_input_stage PRIVATE ibifx_core)
add_test(NAME ironheart_input_stage COMMAND test_ironheart_input_stage)

add_executable(test_ironheart_triode_stage test_ironheart_triode_stage.cpp)
target_compile_options(test_ironheart_triode_stage PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_triode_stage PRIVATE ibifx_core)
add_test(NAME ironheart_triode_stage COMMAND test_ironheart_triode_stage)

add_executable(test_ironheart_channel_network test_ironheart_channel_network.cpp)
target_compile_options(test_ironheart_channel_network PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_channel_network PRIVATE ibifx_core)
add_test(NAME ironheart_channel_network COMMAND test_ironheart_channel_network)

add_executable(test_ironheart_gain_stages test_ironheart_gain_stages.cpp)
target_compile_options(test_ironheart_gain_stages PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_gain_stages PRIVATE ibifx_core)
add_test(NAME ironheart_gain_stages COMMAND test_ironheart_gain_stages)

add_executable(test_ironheart_tone_section test_ironheart_tone_section.cpp)
target_compile_options(test_ironheart_tone_section PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_tone_section PRIVATE ibifx_core)
add_test(NAME ironheart_tone_section COMMAND test_ironheart_tone_section)

add_executable(test_ironheart_output test_ironheart_output.cpp)
target_compile_options(test_ironheart_output PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ironheart_output PRIVATE ibifx_core)
add_test(NAME ironheart_output COMMAND test_ironheart_output)

add_executable(test_amp_models test_amp_models.cpp)
target_compile_options(test_amp_models PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_amp_models PRIVATE ibifx_core)
add_test(NAME amp_models COMMAND test_amp_models)

add_executable(test_power_amp
    test_power_amp.cpp
)

target_compile_options(test_power_amp PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_power_amp PRIVATE ibifx_core)

add_executable(test_tuner
    test_tuner.cpp
)

target_compile_options(test_tuner PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_tuner PRIVATE ibifx_core)

add_executable(test_convolution_engine
    test_convolution_engine.cpp
)

target_compile_options(test_convolution_engine PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_convolution_engine PRIVATE ibifx_core)

add_executable(test_ir_loader
    test_ir_loader.cpp
)

target_compile_options(test_ir_loader PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_ir_loader PRIVATE ibifx_core)

add_executable(test_stereo_effects
    test_stereo_effects.cpp
)
target_compile_options(test_stereo_effects PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_stereo_effects PRIVATE ibifx_core)

add_executable(test_pitch_shifter
    test_pitch_shifter.cpp
)
target_compile_options(test_pitch_shifter PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_pitch_shifter PRIVATE ibifx_core)

add_executable(test_chorus
    test_chorus.cpp
)

target_compile_options(test_chorus PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_chorus PRIVATE ibifx_core)

add_executable(test_rotovibe
    test_rotovibe.cpp
)

target_compile_options(test_rotovibe PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_rotovibe PRIVATE ibifx_core)

add_executable(test_wah
    test_wah.cpp
)

target_compile_options(test_wah PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_wah PRIVATE ibifx_core)

add_executable(test_phaser
    test_phaser.cpp
)

target_compile_options(test_phaser PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_phaser PRIVATE ibifx_core)

add_executable(test_flanger
    test_flanger.cpp
)

target_compile_options(test_flanger PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_flanger PRIVATE ibifx_core)

add_executable(test_parallel_routing
    test_parallel_routing.cpp
)

target_compile_options(test_parallel_routing PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_parallel_routing PRIVATE ibifx_core)

add_executable(test_di_looper
    test_di_looper.cpp
)

target_compile_options(test_di_looper PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_di_looper PRIVATE ibifx_core)

add_executable(test_fft
    test_fft.cpp
)

target_compile_options(test_fft PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_fft PRIVATE ibifx_core)

add_executable(test_studio_eq
    test_studio_eq.cpp
)
target_compile_options(test_studio_eq PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_studio_eq PRIVATE ibifx_core)

add_executable(test_plate_reverb
    test_plate_reverb.cpp
)
target_compile_options(test_plate_reverb PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_plate_reverb PRIVATE ibifx_core)

add_executable(test_space_reverb
    test_space_reverb.cpp
)
target_compile_options(test_space_reverb PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_space_reverb PRIVATE ibifx_core)

add_executable(test_harmonic_effects
    test_harmonic_effects.cpp
)
target_compile_options(test_harmonic_effects PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_harmonic_effects PRIVATE ibifx_core)

add_executable(test_channel_strip
    test_channel_strip.cpp
)
target_compile_options(test_channel_strip PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_channel_strip PRIVATE ibifx_core)

add_executable(test_creative_effects
    test_creative_effects.cpp
)
target_compile_options(test_creative_effects PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_creative_effects PRIVATE ibifx_core)

add_executable(test_drum_machine
    test_drum_machine.cpp
)
target_compile_options(test_drum_machine PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_drum_machine PRIVATE ibifx_core)

add_executable(test_tempo_detector
    test_tempo_detector.cpp
)
target_compile_options(test_tempo_detector PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_tempo_detector PRIVATE ibifx_core)

add_executable(test_note_value
    test_note_value.cpp
)
target_compile_options(test_note_value PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_note_value PRIVATE ibifx_core)

add_executable(test_studio_dynamics
    test_studio_dynamics.cpp
)
target_compile_options(test_studio_dynamics PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_studio_dynamics PRIVATE ibifx_core)

add_executable(test_graphic_eq
    test_graphic_eq.cpp
)

target_compile_options(test_graphic_eq PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_graphic_eq PRIVATE ibifx_core)

add_executable(test_factory_presets test_factory_presets.cpp)
target_compile_options(test_factory_presets PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_factory_presets PRIVATE IBIFX_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(test_factory_presets PRIVATE ibifx_core)

add_executable(test_latency_alignment
    test_latency_alignment.cpp
)

target_compile_options(test_latency_alignment PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_latency_alignment PRIVATE ibifx_core)

add_executable(test_oversampler
    test_oversampler.cpp
)

target_compile_options(test_oversampler PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_oversampler PRIVATE ibifx_core)

add_executable(test_resampler
    test_resampler.cpp
)

target_compile_options(test_resampler PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_resampler PRIVATE ibifx_core)

add_executable(test_dual_mic_cabinet
    test_dual_mic_cabinet.cpp
    test_helpers.h
)
target_compile_options(test_dual_mic_cabinet PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_dual_mic_cabinet PRIVATE ibifx_core)

add_executable(test_cabinet
    test_cabinet.cpp
)

target_compile_options(test_cabinet PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_cabinet PRIVATE IBIFX_FACTORY_IRS="${CMAKE_SOURCE_DIR}/irs/Factory/")
target_link_libraries(test_cabinet PRIVATE ibifx_core)

add_executable(test_preset
    test_preset.cpp
)

target_compile_options(test_preset PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_preset PRIVATE ibifx_core)

add_executable(test_nam_model test_nam_model.cpp)
target_compile_options(test_nam_model PRIVATE ${IBIFX_WARNINGS})
target_compile_definitions(test_nam_model PRIVATE
    IBIFX_NAM_TEST_MODEL="${nam_core_SOURCE_DIR}/example_models/lstm.nam"
    IBIFX_NAM_EXAMPLES="${nam_core_SOURCE_DIR}/example_models")
# O core NAM direto, para comparar a saída do adaptador com a do core oficial.
target_link_libraries(test_nam_model PRIVATE ibifx_core ibifx_nam_dsp)

add_executable(test_stream_resampler test_stream_resampler.cpp)
target_compile_options(test_stream_resampler PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_stream_resampler PRIVATE ibifx_core)

add_executable(test_midi_mapping
    test_midi_mapping.cpp
)

target_compile_options(test_midi_mapping PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_midi_mapping PRIVATE ibifx_core)

add_executable(test_master_transport
    test_master_transport.cpp
)

target_compile_options(test_master_transport PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_master_transport PRIVATE ibifx_core)

add_executable(test_metronome
    test_metronome.cpp
)

target_compile_options(test_metronome PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_metronome PRIVATE ibifx_core)

add_executable(test_backing_track_player
    test_backing_track_player.cpp
)

target_compile_options(test_backing_track_player PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_backing_track_player PRIVATE ibifx_core)

# Este teste cria uma thread de verdade (produtor concorrente), pelo mesmo
# motivo de test_command_queue.cpp.
add_executable(test_recorder
    test_recorder.cpp
)

target_compile_options(test_recorder PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_recorder PRIVATE ibifx_core Threads::Threads)

add_executable(test_reamp_recorder
    test_reamp_recorder.cpp
)

target_compile_options(test_reamp_recorder PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_reamp_recorder PRIVATE ibifx_core)

add_executable(test_practice_session
    test_practice_session.cpp
)

target_compile_options(test_practice_session PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_practice_session PRIVATE ibifx_core)

add_executable(test_guitar_lane
    test_guitar_lane.cpp
)

target_compile_options(test_guitar_lane PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_guitar_lane PRIVATE ibifx_core Threads::Threads)

add_executable(test_gear_library
    test_gear_library.cpp
)

target_compile_options(test_gear_library PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_gear_library PRIVATE ibifx_core)

add_executable(test_chain_args
    test_chain_args.cpp
)

target_compile_options(test_chain_args PRIVATE ${IBIFX_WARNINGS})
target_link_libraries(test_chain_args PRIVATE ibifx_core)

# Registra cada executável como um teste do CTest.
#
#   NAME     como o teste aparece nos relatórios
#   COMMAND  o que executar
#
# COMO O CTEST SABE SE PASSOU
# Ele não lê a saída do programa. Ele olha o CÓDIGO DE SAÍDA:
#
#   return 0  -> passou
#   return ≠0 -> falhou
#
# É a mesma convenção que o shell usa desde sempre, e é por isso que o
# nosso main() de teste termina com `return failures == 0 ? 0 : 1`.
add_test(NAME gain_processor COMMAND test_gain_processor)
add_test(NAME clipper COMMAND test_clipper)
add_test(NAME soft_clipper COMMAND test_soft_clipper)
add_test(NAME audio_module COMMAND test_audio_module)
add_test(NAME module_chain COMMAND test_module_chain)
add_test(NAME parameter COMMAND test_parameter)
add_test(NAME delay COMMAND test_delay)
add_test(NAME smoothed_value COMMAND test_smoothed_value)
add_test(NAME wav_file COMMAND test_wav_file)
add_test(NAME offline COMMAND test_offline)
add_test(NAME audio_graph COMMAND test_audio_graph)
add_test(NAME command_queue COMMAND test_command_queue)
# O build C++ continua independente de Node. Quando disponível, exercite
# o adaptador TypeScript contra o binário real, com dispositivo nulo.
find_program(IBIFX_NODE node)
if(IBIFX_NODE)
    execute_process(COMMAND "${IBIFX_NODE}" -p "process.versions.node" OUTPUT_VARIABLE IBIFX_NODE_VERSION
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(IBIFX_NODE_VERSION VERSION_GREATER_EQUAL "22.12.0")
        add_test(NAME native_engine_contract COMMAND "${IBIFX_NODE}" --experimental-strip-types --test
                 "${CMAKE_SOURCE_DIR}/tests/engine-contract.test.mjs")
        set_tests_properties(native_engine_contract PROPERTIES ENVIRONMENT
            "IBIFX_NATIVE_ONLY=1;IBIFX_NATIVE_ENGINE=$<TARGET_FILE:ibifx_native_engine>")
    endif()
endif()

add_test(NAME preset_bridge COMMAND test_preset_bridge)
add_test(NAME scenes COMMAND test_scenes)
add_test(NAME bypass COMMAND test_bypass)
add_test(NAME rig_transition COMMAND test_rig_transition)
add_test(NAME live_engine COMMAND test_live_engine)
add_test(NAME track_reader COMMAND test_track_reader)
add_test(NAME high_pass_filter COMMAND test_high_pass_filter)
add_test(NAME pickup_simulator COMMAND test_pickup_simulator)
add_test(NAME low_pass_filter COMMAND test_low_pass_filter)
add_test(NAME limiter COMMAND test_limiter)
add_test(NAME noise_gate COMMAND test_noise_gate)
add_test(NAME compressor COMMAND test_compressor)
add_test(NAME reverb COMMAND test_reverb)
add_test(NAME asymmetric_clipper COMMAND test_asymmetric_clipper)
add_test(NAME tone_stack COMMAND test_tone_stack)
add_test(NAME preamp COMMAND test_preamp)
add_test(NAME brit_preamp COMMAND test_brit_preamp)
add_test(NAME jubilee_preamp COMMAND test_jubilee_preamp)
add_test(NAME amp_channels COMMAND test_amp_channels)
add_test(NAME power_amp COMMAND test_power_amp)
add_test(NAME tuner COMMAND test_tuner)
add_test(NAME convolution_engine COMMAND test_convolution_engine)
add_test(NAME ir_loader COMMAND test_ir_loader)
add_test(NAME chorus COMMAND test_chorus)
add_test(NAME pitch_shifter COMMAND test_pitch_shifter)
add_test(NAME stereo_effects COMMAND test_stereo_effects)
add_test(NAME rotovibe COMMAND test_rotovibe)
add_test(NAME graphic_eq COMMAND test_graphic_eq)
add_test(NAME studio_eq COMMAND test_studio_eq)
add_test(NAME studio_dynamics COMMAND test_studio_dynamics)
add_test(NAME drum_machine COMMAND test_drum_machine)
add_test(NAME tempo_detector COMMAND test_tempo_detector)
add_test(NAME note_value COMMAND test_note_value)
add_test(NAME creative_effects COMMAND test_creative_effects)
add_test(NAME channel_strip COMMAND test_channel_strip)
add_test(NAME harmonic_effects COMMAND test_harmonic_effects)
add_test(NAME plate_reverb COMMAND test_plate_reverb)
add_test(NAME space_reverb COMMAND test_space_reverb)
add_test(NAME fft COMMAND test_fft)
add_test(NAME di_looper COMMAND test_di_looper)
add_test(NAME parallel_routing COMMAND test_parallel_routing)
add_test(NAME flanger COMMAND test_flanger)
add_test(NAME phaser COMMAND test_phaser)
add_test(NAME wah COMMAND test_wah)
add_test(NAME factory_presets COMMAND test_factory_presets)
add_test(NAME oversampler COMMAND test_oversampler)
add_test(NAME latency_alignment COMMAND test_latency_alignment)
add_test(NAME resampler COMMAND test_resampler)
add_test(NAME cabinet COMMAND test_cabinet)
add_test(NAME dual_mic_cabinet COMMAND test_dual_mic_cabinet)
add_test(NAME preset COMMAND test_preset)
add_test(NAME nam_model COMMAND test_nam_model)
add_test(NAME stream_resampler COMMAND test_stream_resampler)
add_test(NAME midi_mapping COMMAND test_midi_mapping)
add_test(NAME master_transport COMMAND test_master_transport)
add_test(NAME metronome COMMAND test_metronome)
add_test(NAME backing_track_player COMMAND test_backing_track_player)
add_test(NAME recorder COMMAND test_recorder)
add_test(NAME reamp_recorder COMMAND test_reamp_recorder)
add_test(NAME practice_session COMMAND test_practice_session)
add_test(NAME guitar_lane COMMAND test_guitar_lane)
add_test(NAME clap_plugin COMMAND test_clap_plugin)
add_test(NAME gear_library COMMAND test_gear_library)
add_test(NAME chain_args COMMAND test_chain_args)
