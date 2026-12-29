// O plugin CLAP dentro de um DAW de bolso (MiniClapHost.h).
#include "MiniClapHost.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <numbers>
#include <set>
#include <thread>

extern "C" const clap_plugin_entry_t clap_entry;

namespace
{
namespace fs = std::filesystem;
using Json = MiniClapHost::Json;
constexpr const char* kId = "com.ibifx.studio";
int failures = 0;

void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "  ok      " : "  FALHOU  ") << what << "\n";
    if (!ok) ++failures;
}

const clap_plugin_factory_t* factory() { return static_cast<const clap_plugin_factory_t*>(clap_entry.get_factory(CLAP_PLUGIN_FACTORY_ID)); }
std::unique_ptr<MiniClapHost> open() { return std::make_unique<MiniClapHost>(factory(), kId); }

std::vector<float> guitar(double rate, double seconds)
{
    std::vector<float> out(static_cast<std::size_t>(rate * seconds));
    for (std::size_t i = 0; i < out.size(); ++i)
    {
        const double t = static_cast<double>(i) / rate, note = std::fmod(t, 0.25);
        out[i] = static_cast<float>(0.25 * std::exp(-6 * note) * (std::sin(2 * std::numbers::pi * 110 * t) + 0.4 * std::sin(2 * std::numbers::pi * 331 * t)));
    }
    return out;
}

double rms(const std::vector<float>& x, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    double sum = 0;
    to = std::min(to, x.size());
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return std::sqrt(sum / static_cast<double>(to - from));
}

double difference(const std::vector<float>& a, const std::vector<float>& b, std::size_t from = 0, std::size_t to = SIZE_MAX)
{
    double most = 0;
    for (std::size_t i = from; i < std::min({a.size(), b.size(), to}); ++i) most = std::max(most, static_cast<double>(std::abs(a[i] - b[i])));
    return most;
}

Json pedal(const char* id, const char* gear) { return {{"instanceId", id}, {"gearId", gear}, {"values", Json::object()}, {"bypassed", false}}; }

Json withPedal(const Json& rig, const Json& item)
{
    Json next = {{"type", "rebuild"}, {"items", rig.at("items")}, {"controls", rig.at("controls")}, {"outputDb", 0}, {"scenes", Json::array()}, {"name", "Com pedal"}};
    next["items"].insert(next["items"].begin(), item);
    return next;
}

void testFactory()
{
    std::cout << "a lista de plugins\n";
    std::set<std::string> ids;
    for (std::uint32_t i = 0; i < factory()->get_plugin_count(factory()); ++i) ids.insert(factory()->get_plugin_descriptor(factory(), i)->id);
    check(ids == std::set<std::string>{kId, "com.ibifx.guitar.major421", "com.ibifx.guitar.jubilee421", "com.ibifx.guitar.dual421"},
          "o IbiFX completo e os tres timbres antigos");
}

void testSoundAtAnyRateAndBlock()
{
    std::cout << "som em qualquer taxa e bloco\n";
    for (const double rate : {44100.0, 48000.0, 96000.0})
    {
        const auto in = guitar(rate, 0.5);
        auto small = open(), large = open();
        check(small->start(rate, 64) && large->start(rate, 65536), "ativa em " + std::to_string(static_cast<int>(rate)) + " Hz");
        const auto a = small->play(in, 64), b = large->play(in, 65536);
        check(rms(a.left) > 0.005, "ha som");
        check(difference(a.left, b.left) < 1e-4, "bloco de 64 e de 24 mil dao o mesmo som (" + std::to_string(difference(a.left, b.left)) + ")");
    }
}

void testAutomation()
{
    std::cout << "automacao\n";
    const auto in = guitar(48000, 0.5);
    auto plain = open(), moved = open();
    plain->start(48000, 4096);
    moved->start(48000, 4096);
    clap_param_info_t info{};
    clap_id gain = CLAP_INVALID_ID;
    std::set<clap_id> ids;
    for (std::uint32_t i = 0; i < moved->params().count(moved->plugin); ++i)
    {
        moved->params().get_info(moved->plugin, i, &info);
        ids.insert(info.id);
        const double now = moved->value(info.id);
        if (!(now >= info.min_value && now <= info.max_value)) check(false, std::string(info.name) + " fora da faixa");
        if (gain == CLAP_INVALID_ID && info.module[0] && std::strstr(info.name, "aster")) gain = info.id;
    }
    check(ids.size() == moved->params().count(moved->plugin) && ids.size() > 8, "cada botao tem o seu numero");
    check(gain != CLAP_INVALID_ID, "o amp tem Master");
    const auto a = plain->play(in, 4096), b = moved->play(in, 4096, {{10001, gain, 0.0}});
    check(difference(a.left, b.left, 0, 10001) < 1e-6, "antes do ponto o som e o mesmo, dentro do mesmo bloco");
    check(rms(b.left, 14000) < 0.5 * rms(a.left, 14000), "depois dele o volume cai");
    check(moved->value(gain) < 1e-6 && moved->told.empty(), "o host nao recebe de volta o que ele mesmo mandou");
    char text[64];
    check(moved->params().value_to_text(moved->plugin, 1, -12, text, sizeof text) && std::string(text) == "-12.00", "texto do valor");
}

void testPageAndHostStayInStep()
{
    std::cout << "a tela mexe, o host fica sabendo\n";
    auto daw = open();
    daw->start(48000, 512);
    const auto in = guitar(48000, 0.1);
    daw->play(in, 512);
    daw->page({{"type", "control"}, {"id", "output"}, {"value", -3}});
    daw->play(in, 512);
    check(std::abs(daw->told[3] + 3) < 1e-3, "com o som andando");
    std::this_thread::sleep_for(std::chrono::milliseconds(130));
    daw->page({{"type", "bypass"}, {"instanceId", "main-amp"}, {"bypassed", true}});
    check(daw->page({{"type", "state"}})["items"][0]["bypassed"] == true, "com o host parado o ajuste vale na hora");
    daw->flush();
    const auto bypass = daw->find(daw->page({{"type", "rig"}})["items"].empty() ? "" : [&] {
        clap_param_info_t info{};
        daw->params().get_info(daw->plugin, 4, &info);
        return std::string(info.module);
    }(), "Bypass");
    check(daw->told.contains(bypass) && daw->told[bypass] == 1, "e o flush conta");
}

void testStructure()
{
    std::cout << "trocar a cadeia\n";
    auto daw = open();
    daw->start(48000, 512);
    const auto before = daw->params().count(daw->plugin);
    const auto cab = daw->find("", "Cena");
    std::set<clap_id> old;
    clap_param_info_t info{};
    for (std::uint32_t i = 0; i < before; ++i) { daw->params().get_info(daw->plugin, i, &info); old.insert(info.id); }
    daw->page(withPedal(daw->page({{"type", "rig"}}), pedal("p1", "stomp.green-screamer")));
    check(daw->restarts > 0 && daw->rescanAll == 0 && daw->params().count(daw->plugin) == before, "ativo: pede para reiniciar e mantem a lista");
    check(daw->dirty > 0, "o projeto fica por salvar");
    const auto sound = daw->play(guitar(48000, 0.3), 512);
    check(rms(sound.left) > 0.005, "o som volta com o rig novo");
    daw->stop();
    check(daw->rescanAll == 1 && daw->params().count(daw->plugin) > before, "desativado: a lista nova aparece");
    std::set<clap_id> now;
    for (std::uint32_t i = 0; i < daw->params().count(daw->plugin); ++i) { daw->params().get_info(daw->plugin, i, &info); now.insert(info.id); }
    check(std::includes(now.begin(), now.end(), old.begin(), old.end()), "os botoes que ficaram mantem o numero, mesmo fora do lugar");
    check(cab == 4, "a cena tem numero fixo");
    // Um pedal de tom muda a latência.
    daw->start(48000, 512);
    const auto latency = daw->extension<clap_plugin_latency_t>(CLAP_EXT_LATENCY)->get(daw->plugin);
    check(latency > 0, "latencia declarada (" + std::to_string(latency) + ")");
}

void testStateBringsTheRigBack()
{
    std::cout << "o projeto guarda o rig\n";
    const auto in = guitar(48000, 0.3);
    auto first = open();
    first->page(withPedal(first->page({{"type", "rig"}}), pedal("p1", "stomp.green-screamer")));
    first->page({{"type", "control"}, {"id", "gain"}, {"value", -7.5}});
    first->page({{"type", "name"}, {"name", "Solo da ponte"}});
    const auto saved = first->save();
    check(saved.find(fs::path(IBIFX_SOURCE_DIR).string()) == std::string::npos, "sem caminho desta maquina para o que e de fabrica");
    auto second = open();
    check(second->load(saved), "abre");
    const auto rig = second->page({{"type", "rig"}});
    check(rig["name"] == "Solo da ponte" && rig["items"].size() == 3 && std::abs(rig["controls"]["gain"].get<double>() + 7.5) < 1e-3, "nome, cadeia e ajustes");
    check(Json::parse(second->save()) == Json::parse(saved), "salvar de novo da o mesmo projeto");
    first->start(48000, 512);
    second->start(48000, 512);
    const auto a = first->play(in, 512), b = second->play(in, 512);
    // No primeiro, o ganho ainda desliza até o valor; o segundo já abre nele.
    std::cout << "          diferenca no comeco " << difference(a.left, b.left, 0, 4800) << ", depois " << difference(a.left, b.left, 9600) << "\n";
    check(difference(a.left, b.left, 9600) < 1e-4 * rms(a.left), "e o mesmo som");
}

void testStateThatCannotOpen()
{
    std::cout << "um projeto que nao abre\n";
    auto daw = open();
    check(!daw->load("isto nao e um rig") && !daw->logs.empty(), "texto invalido: recusa e avisa");
    auto state = Json::parse(open()->save());
    auto item = pedal("n1", "amp.nam");
    item["filePath"] = "/nao/existe/meu-amp.nam";
    state["rig"]["items"].insert(state["rig"]["items"].begin(), item);
    check(!daw->load(state.dump()), "NAM que sumiu do disco: recusa");
    check(Json::parse(daw->save()) == state, "salvar de novo nao apaga o rig da pessoa");
    check(!daw->page({{"type", "rig"}})["problem"].get<std::string>().empty(), "a tela explica o problema");
    daw->start(48000, 512);
    check(rms(daw->play(guitar(48000, 0.2), 512).left) > 0.001, "o plugin segue tocando");
}

void testScenes()
{
    std::cout << "cenas\n";
    auto daw = open();
    daw->start(48000, 512);
    const auto in = guitar(48000, 0.1);
    daw->play(in, 512);
    daw->page({{"type", "saveScene"}, {"index", 0}, {"transitionMs", 0}});
    daw->page({{"type", "bypass"}, {"instanceId", "main-amp"}, {"bypassed", true}});
    daw->play(in, 512);
    daw->page({{"type", "saveScene"}, {"index", 1}, {"transitionMs", 0}});
    const auto bypassed = [&] { daw->play(in, 512); return daw->page({{"type", "state"}})["items"][0]["bypassed"].get<bool>(); };
    std::vector<float> left(512), right(512);
    daw->block(in.data(), left.data(), right.data(), 512, {}, 0);
    daw->plugin->on_main_thread(daw->plugin);
    check(!bypassed(), "Program Change 0 chama a cena 1");
    daw->play(in, 512, {{0, 4, 2.0}});
    daw->plugin->on_main_thread(daw->plugin);
    check(bypassed(), "automacao de Cena chama a cena 2");
    auto other = open();
    other->load(daw->save());
    other->start(48000, 512);
    check(other->page({{"type", "scenes"}}).size() == 2, "as cenas vao no projeto");
}

// A troca do rig com o áudio correndo em outra thread: sem travar, sem
// estalo e sem corrida (é este o teste que roda no ThreadSanitizer).
void testRebuildWhilePlaying()
{
    std::cout << "trocar o rig com o host tocando\n";
    auto daw = open();
    daw->start(48000, 256);
    std::vector<float> steady(256);
    std::atomic<bool> stop{false};
    std::atomic<int> errors{0};
    std::atomic<bool> swapping{false};
    float jump = 0, calm = 0, last = 0;
    std::thread audio([&] {
        std::vector<float> left(256), right(256);
        double phase = 0;
        while (!stop)
        {
            for (auto& x : steady) { x = static_cast<float>(0.05 * std::sin(phase)); phase += 2 * std::numbers::pi * 110 / 48000; }
            if (daw->block(steady.data(), left.data(), right.data(), 256, {{100, 3, -6.0}}) == CLAP_PROCESS_ERROR) ++errors;
            auto& most = swapping ? jump : calm;
            for (float x : left) { most = std::max(most, std::abs(x - last)); last = x; }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto rig = daw->page({{"type", "rig"}});
    double longest = 0;
    swapping = true;
    for (int i = 0; i < 6; ++i)
    {
        const auto began = std::chrono::steady_clock::now();
        if (i % 2 == 0) daw->page(withPedal(rig, pedal("p1", "stomp.green-screamer")));
        else daw->page({{"type", "rebuild"}, {"items", rig["items"]}, {"controls", rig["controls"]}, {"outputDb", 0}, {"scenes", Json::array()}});
        longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        for (int k = 0; k < 10; ++k)
        {
            daw->page({{"type", "control"}, {"id", "lowCut"}, {"value", 80 + 5 * k}});
            daw->page({{"type", "meters"}});
            daw->page({{"type", "state"}});
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    stop = true;
    audio.join();
    check(errors == 0, "nenhum bloco falhou");
    // O pedal deixa o som mais áspero: a régua é o maior dos dois rigs parados.
    auto still = open();
    still->page(withPedal(rig, pedal("p1", "stomp.green-screamer")));
    still->start(48000, 256);
    std::vector<float> in(48000);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(0.05 * std::sin(2 * std::numbers::pi * 110 * static_cast<double>(i) / 48000));
    const auto sound = still->play(in, 256).left;
    for (std::size_t i = 24000; i < sound.size(); ++i) calm = std::max(calm, std::abs(sound[i] - sound[i - 1]));
    check(jump < 1.5f * calm, "sem estalo (maior salto " + std::to_string(jump) + ", o som normal tem " + std::to_string(calm) + ")");
    std::cout << "          troca mais longa: " << longest << " ms\n";
}
}

int main(int argc, char** argv)
{
    const auto files = fs::temp_directory_path() / "ibifx-teste-plugin";
#if defined(_WIN32)
    _putenv_s("IBIFX_PLUGIN_FILES", files.string().c_str());
#else
    setenv("IBIFX_PLUGIN_FILES", files.c_str(), 1);
#endif
    const auto path = (fs::path(IBIFX_SOURCE_DIR) / "build/teste.clap").string();
    if (!clap_entry.init(path.c_str())) return 1;

    // --serve: a tela de verdade falando com o plugin, por stdin e stdout,
    // com um host tocando do lado. Ver tests/web-plugin.test.mjs.
    if (argc > 1 && std::string(argv[1]) == "--serve")
    {
        auto daw = open();
        daw->start(48000, 512);
        std::atomic<bool> stop{false};
        // O que o host faz por fora da tela: {"type":"host", ...}.
        std::mutex guard;
        std::vector<MiniClapHost::Change> automation;
        std::atomic<int> program{-1};
        std::thread audio([&] {
            const auto in = guitar(48000, 1);
            std::vector<float> left(512), right(512);
            for (std::size_t at = 0; !stop; at = (at + 512) % (in.size() - 512))
            {
                std::vector<MiniClapHost::Change> now;
                { const std::lock_guard lock(guard); now.swap(automation); }
                daw->block(in.data() + at, left.data(), right.data(), 512, now, program.exchange(-1));
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        for (std::string line; std::getline(std::cin, line);)
        {
            daw->plugin->on_main_thread(daw->plugin);
            if (const auto request = Json::parse(line); request.at("type") == "host")
            {
                Json reply = true;
                if (request.contains("param"))
                {
                    const std::lock_guard lock(guard);
                    automation.push_back({0, daw->find(request["module"], request["param"]), request["value"]});
                }
                else if (request.contains("program")) program = request["program"].get<int>();
                else if (request.contains("load")) reply = daw->load(request["load"].get<std::string>());
                else reply = daw->save();
                std::cout << Json{{"result", reply}}.dump() << std::endl;
                continue;
            }
            std::cout << daw->extension<ibifxplugin::PageExtension>(ibifxplugin::kPageExtension)->request(daw->plugin, line.c_str()) << std::endl;
        }
        stop = true;
        audio.join();
        return 0;
    }

    testFactory();
    testSoundAtAnyRateAndBlock();
    testAutomation();
    testPageAndHostStayInStep();
    testStructure();
    testStateBringsTheRigBack();
    testStateThatCannotOpen();
    testScenes();
    testRebuildWhilePlaying();
    clap_entry.deinit();
    std::cout << (failures ? "\nHOUVE FALHAS\n" : "\ntodos os testes passaram\n");
    return failures ? 1 : 0;
}
