#include "TrackReader.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

#include "WavFile.h"
#include "miniaudio.h"

namespace
{
std::string extensionOf(const std::filesystem::path& path)
{
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return extension;
}

// Fecha o decodificador em qualquer saída, inclusive por exceção.
struct Decoder
{
    ma_decoder handle{};
    bool open = false;

    explicit Decoder(const std::filesystem::path& path)
    {
        // Zero canais e zero Hz: manter os do arquivo. A conversão de taxa é
        // do BackingTrackPlayer, que guarda a cópia original.
        const ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
#ifdef _WIN32
        open = ma_decoder_init_file_w(path.c_str(), &config, &handle) == MA_SUCCESS;
#else
        open = ma_decoder_init_file(path.c_str(), &config, &handle) == MA_SUCCESS;
#endif
    }

    ~Decoder()
    {
        if (open) ma_decoder_uninit(&handle);
    }

    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;
};

BackingTrackPlayer::Source decode(const std::filesystem::path& path)
{
    Decoder decoder(path);
    if (!decoder.open || decoder.handle.outputChannels == 0 || decoder.handle.outputSampleRate == 0)
        throw std::runtime_error("arquivo de áudio inválido ou corrompido");

    const std::size_t channels = decoder.handle.outputChannels;
    BackingTrackPlayer::Source source;
    source.sampleRate = decoder.handle.outputSampleRate;
    const auto limit = static_cast<std::size_t>(trackreader::kMaxSeconds * source.sampleRate);

    constexpr std::size_t kFrames = 16384;
    std::vector<float> block(kFrames * channels);
    const float scale = 1.0f / static_cast<float>(channels);
    bool wide = false;  // os dois lados são mesmo diferentes?
    for (;;)
    {
        ma_uint64 frames = 0;
        const ma_result result = ma_decoder_read_pcm_frames(&decoder.handle, block.data(), kFrames, &frames);
        for (std::size_t frame = 0; frame < static_cast<std::size_t>(frames); ++frame)
        {
            float sum = 0.0f;
            for (std::size_t channel = 0; channel < channels; ++channel) sum += block[frame * channels + channel];
            source.samples.push_back(sum * scale);
            if (channels == 2)
            {
                source.difference.push_back(block[frame * 2 + 1] - block[frame * 2]);
                wide = wide || source.difference.back() != 0.0f;
            }
        }
        if (source.samples.size() > limit) throw std::runtime_error("a faixa passa de 30 minutos");
        if (result != MA_SUCCESS || frames == 0) break;
    }
    if (!wide) source.difference = {};
    return source;
}
}

namespace trackreader
{
bool isSupported(const std::filesystem::path& path)
{
    const std::string extension = extensionOf(path);
    return extension == ".wav" || extension == ".mp3" || extension == ".flac";
}

BackingTrackPlayer::Source read(const std::filesystem::path& path)
{
    if (!isSupported(path)) throw std::runtime_error("formato não aceito: use .wav, .mp3 ou .flac");
    BackingTrackPlayer::Source source;
    if (extensionOf(path) == ".wav")
    {
        const WavFile file = wav::read(path.string());
        source = {wav::toMono(file), wav::stereoDifference(file), file.sampleRate};
    }
    else
    {
        source = decode(path);
    }
    if (source.samples.empty()) throw std::runtime_error("a faixa está vazia");
    return source;
}
}
