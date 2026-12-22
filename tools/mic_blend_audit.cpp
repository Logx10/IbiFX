// Mede a soma de pares de microfones, como o painel "Mic B" do desktop.
//
// Uso:
//   ibifx_mic_blend_audit <pasta do gabinete | a.wav b.wav> [taxa]
//
// Com uma pasta, mede todos os pares de .wav dentro dela. Para cada par,
// imprime a perda da pior banda de terço de oitava na mistura 50/50 sem
// ajuste, a correlação, e o atraso e a polaridade que alinham os dois. Ver
// src/MicBlend.h e docs/dual-mic-cabinet.md.

#include <algorithm>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "MicBlend.h"

namespace fs = std::filesystem;

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "uso: " << argv[0] << " <pasta do gabinete | a.wav b.wav> [taxa]\n";
        return 2;
    }

    std::vector<fs::path> files;
    double rate = 48000.0;
    if (fs::is_directory(argv[1]))
    {
        for (const auto& entry : fs::directory_iterator(argv[1]))
            if (entry.is_regular_file() && entry.path().extension() == ".wav") files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        if (argc >= 3) rate = std::stod(argv[2]);
    }
    else
    {
        if (argc < 3)
        {
            std::cerr << "informe dois arquivos .wav ou uma pasta\n";
            return 2;
        }
        files = {argv[1], argv[2]};
        if (argc >= 4) rate = std::stod(argv[3]);
    }

    std::printf("mic A;mic B;pior banda (dB);em (Hz);correlação;alinhar B (ms);inverter;correlação alinhada;"
                "pior banda alinhada (dB)\n");
    for (std::size_t i = 0; i < files.size(); ++i)
        for (std::size_t j = i + 1; j < files.size(); ++j)
        {
            try
            {
                const auto a = files[i].string(), b = files[j].string();
                const auto plain = micblend::analyzeFiles(a, b, rate, 0.5f, 0.0f, false);
                const auto aligned = micblend::analyzeFiles(a, b, rate, 0.5f, plain.suggestedOffsetMs,
                                                            plain.suggestedInvert);
                std::printf("%s;%s;%.1f;%.0f;%.2f;%+.2f;%s;%.2f;%.1f\n", files[i].stem().string().c_str(),
                            files[j].stem().string().c_str(), plain.worstLossDb, plain.worstLossHz,
                            plain.correlation, plain.suggestedOffsetMs, plain.suggestedInvert ? "sim" : "não",
                            plain.suggestedCorrelation, aligned.worstLossDb);
            }
            catch (const std::exception& error)
            {
                std::cerr << files[i] << " + " << files[j] << ": " << error.what() << '\n';
                return 1;
            }
        }
    return 0;
}
