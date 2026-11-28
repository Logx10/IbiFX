#include "Serialization.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace
{
std::string trim(const std::string& text)
{
    const std::size_t begin = text.find_first_not_of(" \t\r");

    if (begin == std::string::npos)
        return "";

    const std::size_t end = text.find_last_not_of(" \t\r");
    return text.substr(begin, end - begin + 1);
}
}

namespace preset
{
std::string serialize(const Preset& p)
{
    std::ostringstream out;

    // max_digits10 (9, para float) é o número de dígitos que garante ida e
    // volta exata — menos que isso arriscaria o preset carregar com um
    // parâmetro ligeiramente diferente do que foi salvo.
    out << std::setprecision(9);

    out << "preset " << p.name << '\n';

    // O rig vem antes dos módulos: é um rótulo sobre a cadeia inteira, não
    // sobre um módulo — ver Preset::rig.
    for (const std::string& id : p.rig.stomps)
        out << "rig stomp " << id << '\n';
    if (!p.rig.amp.empty())
        out << "rig amp " << p.rig.amp << '\n';
    if (!p.rig.cabinet.empty())
        out << "rig cab " << p.rig.cabinet << '\n';
    for (const std::string& id : p.rig.rack)
        out << "rig rack " << id << '\n';

    // gearId "-" representa um módulo cru, sem modelo no catálogo. Os
    // grupos do item vão como letras no fim ("item ... 5 AC"); sem grupo,
    // a linha fica igual à de antes dos grupos existirem.
    for (const Preset::ChainItemState& item : p.chainItems)
    {
        out << "item " << (item.gearId.empty() ? "-" : item.gearId) << ' '
            << item.moduleCount;
        if (item.groups != 0)
            out << ' ' << pedal_groups::toLetters(item.groups);
        out << '\n';
    }

    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        if (!p.groupKeys[g].empty())
            out << "groupkey " << pedal_groups::kLetters[g] << ' ' << p.groupKeys[g] << '\n';
    }

    for (const Preset::ModuleState& state : p.modules)
    {
        out << "module " << state.type << ' ' << (state.bypassed ? 1 : 0) << '\n';

        if (!state.irPath.empty())
            out << "ir " << state.irPath << '\n';
        if (!state.modelPath.empty())
            out << "model " << state.modelPath << '\n';

        for (const auto& [id, value] : state.parameters)
            out << "param " << id << ' ' << value << '\n';
    }

    return out.str();
}

Preset deserialize(const std::string& text)
{
    Preset result;
    std::istringstream in(text);
    std::string line;

    // Aponta para o último módulo acrescentado em result.modules, para que
    // as linhas "param"/"ir" seguintes saibam a quem pertencem. Só é lido
    // logo após um push_back, nunca atravessando um — por isso continua
    // válido mesmo com o vector realocando por baixo.
    Preset::ModuleState* current = nullptr;

    while (std::getline(in, line))
    {
        const std::string trimmed = trim(line);

        if (trimmed.empty() || trimmed[0] == '#')
            continue;

        std::istringstream lineStream(trimmed);
        std::string keyword;
        lineStream >> keyword;

        if (keyword == "preset")
        {
            std::string rest;
            std::getline(lineStream, rest);
            result.name = trim(rest);
        }
        else if (keyword == "rig")
        {
            std::string slot;
            std::string id;

            if (!(lineStream >> slot >> id))
                throw std::runtime_error("preset malformado: 'rig' precisa de posicao e id");

            if (slot == "stomp")
                result.rig.stomps.push_back(id);
            else if (slot == "amp")
                result.rig.amp = id;
            else if (slot == "cab")
                result.rig.cabinet = id;
            else if (slot == "rack")
                result.rig.rack.push_back(id);
            else
                throw std::runtime_error("preset malformado: posicao de rig desconhecida '" + slot + "'");
        }
        else if (keyword == "module")
        {
            std::string type;
            int bypassed = 0;

            if (!(lineStream >> type >> bypassed))
                throw std::runtime_error("preset malformado: 'module' precisa de tipo e bypass (0/1)");

            Preset::ModuleState state;
            state.type = type;
            state.bypassed = (bypassed != 0);
            result.modules.push_back(std::move(state));
            current = &result.modules.back();
        }
        else if (keyword == "item")
        {
            std::string gearId;
            std::size_t moduleCount = 0;

            if (!(lineStream >> gearId >> moduleCount) || moduleCount == 0)
                throw std::runtime_error("preset malformado: 'item' precisa de id e quantidade positiva");

            Preset::ChainItemState item;
            item.gearId = gearId == "-" ? std::string{} : gearId;
            item.moduleCount = moduleCount;

            // Opcional: as letras dos grupos. Presets antigos não têm.
            std::string letters;
            if ((lineStream >> letters) && !pedal_groups::fromLetters(letters, item.groups))
                throw std::runtime_error("preset malformado: grupo desconhecido '" + letters + "' em 'item'");

            result.chainItems.push_back(std::move(item));
        }
        else if (keyword == "groupkey")
        {
            std::string letter;
            std::string key;

            if (!(lineStream >> letter >> key) || letter.size() != 1
                || pedal_groups::indexOf(letter[0]) == pedal_groups::kCount)
                throw std::runtime_error("preset malformado: 'groupkey' precisa de grupo (A/B/C) e tecla");

            result.groupKeys[pedal_groups::indexOf(letter[0])] = key;
        }
        else if (keyword == "ir")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'ir' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->irPath = trim(rest);
        }
        else if (keyword == "model")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'model' antes de qualquer 'module'");

            std::string rest;
            std::getline(lineStream, rest);
            current->modelPath = trim(rest);
        }
        else if (keyword == "param")
        {
            if (current == nullptr)
                throw std::runtime_error("preset malformado: 'param' antes de qualquer 'module'");

            std::string id;
            float value = 0.0f;

            if (!(lineStream >> id >> value))
                throw std::runtime_error("preset malformado: 'param' precisa de id e valor");

            current->parameters.emplace_back(id, value);
        }
        else
        {
            throw std::runtime_error("preset malformado: linha desconhecida '" + trimmed + "'");
        }
    }

    return result;
}
}
