#include "PresetManager.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "Serialization.h"

namespace
{
namespace fs = std::filesystem;

// Um arquivo dentro de uma pasta acima do preset é gravado relativo à mais
// próxima delas. load() procura do lado do preset para cima, então o par
// preset + arquivos pode mudar de lugar junto. A raiz não conta: um caminho
// relativo a ela não sobrevive a nenhuma mudança.
std::string portable(const std::string& file, const fs::path& presetPath)
{
    std::error_code error;
    if (file.empty() || !fs::exists(file, error)) return file;
    const fs::path target = fs::weakly_canonical(fs::absolute(file), error);
    if (error) return file;
    for (fs::path directory = fs::weakly_canonical(fs::absolute(presetPath).parent_path(), error);
         !error && !directory.empty() && directory != directory.root_path(); directory = directory.parent_path())
    {
        const fs::path relative = target.lexically_relative(directory);
        if (!relative.empty() && *relative.begin() != "..") return relative.generic_string();
    }
    return file;
}
}

namespace preset
{
void save(const Preset& original, const std::string& path)
{
    Preset p = original;
    for (auto& module : p.modules)
    {
        module.irPath = portable(module.irPath, path);
        module.modelPath = portable(module.modelPath, path);
    }

    // A validação das cenas pode lançar. Preserve o arquivo anterior
    // até termos o preset inteiro pronto para escrever.
    const auto text = serialize(p);
    std::ofstream out(path);

    if (!out)
        throw std::runtime_error("nao foi possivel criar o arquivo de preset: " + path);

    out << text;
    out.close();

    if (!out)
        throw std::runtime_error("falha ao escrever o preset: " + path);
}

Preset load(const std::string& path)
{
    std::ifstream in(path);

    if (!in)
        throw std::runtime_error("nao foi possivel abrir o arquivo de preset: " + path);

    std::ostringstream buffer;
    buffer << in.rdbuf();

    Preset loaded = deserialize(buffer.str());

    // IRs e modelos NAM relativos normalmente partem da raiz do projeto.
    // Ao abrir o preset de outra pasta, procure-os ao lado dele e acima.
    // Caminhos absolutos continuam intactos. Um arquivo que não aparece em
    // lugar nenhum fica como estava; preset::apply decide o que fazer.
    for (auto& module : loaded.modules)
    {
        for (std::string* externalPath : {&module.irPath, &module.modelPath})
        {
            if (externalPath->empty() || fs::path(*externalPath).is_absolute()
                || fs::exists(*externalPath))
                continue;

            for (fs::path directory = fs::absolute(path).parent_path(); !directory.empty();
                 directory = directory.parent_path())
            {
                const fs::path candidate = directory / *externalPath;
                if (fs::exists(candidate))
                {
                    *externalPath = candidate.lexically_normal().string();
                    break;
                }
                if (directory == directory.root_path())
                    break;
            }
        }
    }

    return loaded;
}
}
