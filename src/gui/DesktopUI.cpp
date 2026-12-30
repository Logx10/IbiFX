#include "DesktopUI.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

#include "Cabinet.h"
#include "GearSkins.h"
#include "IronheartPanel.h"
#include "NamModel.h"
#include "Oversampler.h"
#include "Preset.h"
#include "DiLooper.h"
#include "PresetManager.h"
#include "Rotovibe.h"
#include "Wah.h"

namespace
{
// Controles que são um pedal de pé, não um knob: a prancha do Rotovibe e
// o pedal do wah. Ganham um slider vertical, que é como o pé os move.
bool isTreadle(const GearModel& model, const GearControl& control)
{
    return control.parameterId == "position"
        && (model.id == "stomp.rotovibe" || model.id == "stomp.chrome-wah");
}

// Onde os presets salvos pela janela vivem, relativo ao diretório de
// trabalho — mesma convenção de audio/ no CLI.
constexpr const char* kPresetsDir = "presets";

// Onde o seletor de backing track procura .wav (a mesma pasta de áudio de
// teste do CLI) e onde as gravações da janela são escritas.
constexpr const char* kAudioDir = "audio";
constexpr const char* kRecordingsDir = "recordings";

// Hallmark · pre-emit critique: P5 H5 E4 S5 R5 V5 · macrostructure:
// Workbench · tone: technical/austere.

// Desvio, em cents, que ainda conta como "afinado" no afinador — o mesmo
// limiar que afinadores de pedal costumam usar para acender o verde.
constexpr float kInTuneCents = 5.0f;

constexpr int kWindowWidth = 1200;
constexpr int kWindowHeight = 900;

// Dimensões do corpo de um pedal — ver drawPedal() para o layout completo.
constexpr float kPedalWidth = 168.0f;
constexpr float kPedalPadding = 14.0f;
constexpr float kPedalKnobRadius = 17.0f;
constexpr float kPedalHeaderHeight = 30.0f;
constexpr float kPedalKnobRowHeight = 92.0f;
constexpr float kPedalFootswitchAreaHeight = 86.0f;
constexpr float kFootswitchRadius = 20.0f;

// Largura do navegador de equipamentos, à direita.
constexpr float kBrowserWidth = 330.0f;

// Duas linhas de controles (ver drawWorkspaceHeader()). Numa tela de 768px
// de altura, cada pixel daqui sai do editor do equipamento, que é onde se
// mexe nos knobs — por isso o cabeçalho é baixo e denso.
constexpr float kWorkspaceHeaderHeight = 94.0f;
// Tamanhos da signal chain em escala 1. Quando a cadeia não cabe na
// largura, tudo encolhe pelo mesmo fator (até kSignalMinScale) em vez de
// abrir um scroll horizontal.
constexpr float kSignalChainHeight = 136.0f;
constexpr float kSignalCardWidth = 84.0f;
constexpr float kSignalCardHeight = 86.0f;
constexpr float kSignalSlotWidth = 22.0f;
constexpr float kSignalMinScale = 0.35f;
// Espaço vertical entre dois caminhos paralelos empilhados.
constexpr float kSignalLaneGap = 12.0f;
// Altura da barra do loop de DI, entre o editor e a cadeia.
constexpr float kDiLoopStripHeight = 44.0f;

// A miniatura é desenhada numa caixa de 42 x 48 em escala 1.
constexpr float kSignalThumbWidth = 42.0f;
constexpr float kSignalThumbHeight = 48.0f;

// Paleta da identidade visual (docs/identidade-visual.md): Ivory para
// texto, Charcoal para o fundo, Warm Gray para o que é secundário e
// Vintage Gold como único acento.
constexpr ImVec4 kIvory(0.910f, 0.878f, 0.800f, 1.0f);         // #E8E0CC
constexpr ImVec4 kCharcoal(0.067f, 0.075f, 0.082f, 1.0f);      // #111315
constexpr ImVec4 kWarmGray(0.616f, 0.592f, 0.541f, 1.0f);      // #9D978A
constexpr ImVec4 kVintageGold(0.780f, 0.690f, 0.541f, 1.0f);   // #C7B08A

constexpr ImVec4 kAccentColor = kVintageGold;
constexpr ImVec4 kSurfaceRaised(0.118f, 0.122f, 0.125f, 1.0f);
constexpr ImVec4 kSurfaceSelected(0.235f, 0.208f, 0.165f, 1.0f);

constexpr const char* kLogoPath = "assets/brand/ibifx-logo.png";

// Imagens dos equipamentos (GearSkins.h): assets/gear/<id>/ e as peças
// comuns em assets/gear/_shared/.
constexpr const char* kGearAssetsDir = "assets/gear";

// Na imagem do footswitch, o centro da porca fica a 57% da altura: o botão
// aparece em leve perspectiva, subindo acima dela. É a porca que se alinha
// com o furo do corpo.
constexpr float kFootswitchNutCenter = 0.57f;

// O ImGui identifica texturas por ImTextureID; com o backend SDL_Renderer,
// o id é o próprio ponteiro da SDL_Texture.
ImTextureRef textureRef(SDL_Texture* texture)
{
    return ImTextureRef(static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture)));
}

// Unbounded (OFL), sans larga no lugar da Monument Extended da folha da
// marca. Só para rótulos e nomes; o texto corrido segue na fonte padrão.
constexpr const char* kBrandFontPath = "assets/fonts/Unbounded-SemiBold.ttf";
constexpr float kBrandLabelSize = 13.0f;
constexpr ImVec4 kHealthyColor(0.30f, 0.85f, 0.40f, 1.0f);

constexpr const char* kGearDragPayload = "IBIFX_GEAR_ID";
constexpr const char* kChainItemDragPayload = "IBIFX_CHAIN_ITEM";

// O painel de um ampli: uma célula por controle, até oito por fileira.
constexpr float kAmpKnobCellWidth = 86.0f;
constexpr float kAmpKnobRadius = 20.0f;

// Largura do painel grande de um equipamento selecionado.
float gearPanelWidth(const GearModel& model)
{
    if (model.category == GearCategory::Amp)
        return kAmpKnobCellWidth * static_cast<float>(std::min<std::size_t>(8, model.controls.size())) + 2.0f * kPedalPadding;
    return kPedalWidth;
}

enum class SignalCardKind
{
    Stomp,
    Amp,
    Cabinet,
    Rack,
    Module,
    Output
};

SignalCardKind signalCardKind(GearCategory category)
{
    switch (category)
    {
    case GearCategory::Stomp: return SignalCardKind::Stomp;
    case GearCategory::Amp: return SignalCardKind::Amp;
    case GearCategory::Cabinet: return SignalCardKind::Cabinet;
    case GearCategory::Rack: return SignalCardKind::Rack;
    case GearCategory::Equalizer: return SignalCardKind::Rack;
    case GearCategory::Routing: return SignalCardKind::Module;
    }
    return SignalCardKind::Module;
}

ImU32 colorForModuleName(const char* name, bool bypassed);

// Corta o texto com "..." até caber em maxWidth pixels no tamanho dado.
std::string fitLabel(const std::string& value, float fontSize, float maxWidth)
{
    ImFont* font = ImGui::GetFont();
    if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, value.c_str()).x <= maxWidth)
        return value;

    std::string cut = value;
    while (!cut.empty())
    {
        cut.pop_back();
        const std::string candidate = cut + "...";
        if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, candidate.c_str()).x <= maxWidth)
            return candidate;
    }
    return {};
}

// Desenha a miniatura com o canto superior esquerdo em origin, numa caixa
// de kSignalThumbWidth x kSignalThumbHeight multiplicada por scale.
void drawSignalThumbnail(ImDrawList* drawList, ImVec2 origin, float scale, SignalCardKind kind, ImU32 bodyColor)
{
    const ImU32 edge = ImGui::GetColorU32(ImVec4(0.04f, 0.04f, 0.05f, 0.85f));
    const ImU32 control = ImGui::GetColorU32(kIvory);
    const ImU32 dark = ImGui::GetColorU32(kCharcoal);
    const ImU32 led = ImGui::GetColorU32(kAccentColor);

    auto at = [&](float dx, float dy) { return ImVec2(origin.x + dx * scale, origin.y + dy * scale); };
    const float r = scale;

    if (kind == SignalCardKind::Stomp || kind == SignalCardKind::Module)
    {
        drawList->AddRectFilled(at(5.0f, 0.0f), at(35.0f, 48.0f), bodyColor, 4.0f * r);
        drawList->AddRect(at(5.0f, 0.0f), at(35.0f, 48.0f), edge, 4.0f * r);
        drawList->AddCircleFilled(at(14.0f, 12.0f), 3.0f * r, control);
        drawList->AddCircleFilled(at(26.0f, 12.0f), 3.0f * r, control);
        drawList->AddCircleFilled(at(20.0f, 27.0f), 2.5f * r, led);
        drawList->AddCircle(at(20.0f, 39.0f), 5.0f * r, control, 12, 1.5f * r);
        return;
    }

    if (kind == SignalCardKind::Amp)
    {
        drawList->AddRectFilled(at(0.0f, 7.0f), at(42.0f, 39.0f), dark, 4.0f * r);
        drawList->AddRect(at(0.0f, 7.0f), at(42.0f, 39.0f), edge, 4.0f * r);
        drawList->AddRectFilled(at(4.0f, 12.0f), at(38.0f, 25.0f), bodyColor, 2.0f * r);
        for (int knobIndex = 0; knobIndex < 5; ++knobIndex)
            drawList->AddCircleFilled(at(8.0f + static_cast<float>(knobIndex) * 6.5f, 18.5f), 1.6f * r, dark);
        drawList->AddRectFilled(at(7.0f, 30.0f), at(35.0f, 35.0f), bodyColor, 1.0f * r);
        return;
    }

    if (kind == SignalCardKind::Cabinet)
    {
        drawList->AddRectFilled(at(4.0f, 0.0f), at(38.0f, 48.0f), dark, 3.0f * r);
        drawList->AddRect(at(4.0f, 0.0f), at(38.0f, 48.0f), edge, 3.0f * r);
        drawList->AddCircleFilled(at(21.0f, 16.0f), 9.0f * r, bodyColor);
        drawList->AddCircle(at(21.0f, 16.0f), 4.0f * r, edge, 16, 1.0f * r);
        drawList->AddCircleFilled(at(21.0f, 36.0f), 8.0f * r, bodyColor);
        drawList->AddCircle(at(21.0f, 36.0f), 3.5f * r, edge, 16, 1.0f * r);
        return;
    }

    drawList->AddRectFilled(at(0.0f, 10.0f), at(42.0f, 36.0f), dark, 3.0f * r);
    drawList->AddRect(at(0.0f, 10.0f), at(42.0f, 36.0f), edge, 3.0f * r);
    drawList->AddRectFilled(at(5.0f, 15.0f), at(29.0f, 31.0f), bodyColor, 2.0f * r);
    drawList->AddCircleFilled(at(34.0f, 19.0f), 2.0f * r, led);
    drawList->AddCircleFilled(at(34.0f, 27.0f), 2.0f * r, control);
}

// Um item da signal chain: miniatura em cima, nome embaixo. Desenhado na
// posição atual do cursor, já no tamanho multiplicado por scale.
bool signalCard(const char* id, const std::string& title, SignalCardKind kind, ImU32 bodyColor,
                bool selected, float scale, SDL_Texture* thumbnail = nullptr, float thumbnailAspect = 1.0f)
{
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(kSignalCardWidth * scale, kSignalCardHeight * scale);
    ImGui::InvisibleButton(id, size);

    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);

    const ImVec4 fill = selected ? kSurfaceSelected
                                 : (hovered ? ImGui::GetStyleColorVec4(ImGuiCol_FrameBgHovered)
                                            : kSurfaceRaised);
    const ImVec4 border = selected ? kAccentColor : ImGui::GetStyleColorVec4(ImGuiCol_Separator);

    drawList->AddRectFilled(origin, end, ImGui::GetColorU32(fill), 6.0f * scale);
    drawList->AddRect(origin, end, ImGui::GetColorU32(border), 6.0f * scale, 0, selected ? 2.0f : 1.0f);

    const ImVec2 thumbOrigin(origin.x + (size.x - kSignalThumbWidth * scale) * 0.5f, origin.y + 10.0f * scale);
    if (thumbnail != nullptr)
    {
        // A imagem do equipamento, na mesma caixa da miniatura vetorial,
        // mantendo a proporção.
        const float boxHeight = kSignalThumbHeight * scale;
        const float imageWidth = std::min(kSignalThumbWidth * scale, boxHeight * thumbnailAspect);
        const float imageHeight = imageWidth / thumbnailAspect;
        const ImVec2 imageMin(origin.x + (size.x - imageWidth) * 0.5f,
                              thumbOrigin.y + (boxHeight - imageHeight) * 0.5f);
        drawList->AddImage(textureRef(thumbnail), imageMin,
                           ImVec2(imageMin.x + imageWidth, imageMin.y + imageHeight));
    }
    else
    {
        drawSignalThumbnail(drawList, thumbOrigin, scale, kind, bodyColor);
    }

    // A fonte encolhe menos que a miniatura, para o nome continuar legível.
    const float fontSize = ImGui::GetFontSize() * std::clamp(scale, 0.75f, 1.0f);
    const std::string visibleTitle = fitLabel(title, fontSize, size.x - 6.0f);
    const ImVec2 titleSize = ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, visibleTitle.c_str());
    drawList->AddText(ImGui::GetFont(), fontSize,
                      ImVec2(origin.x + (size.x - titleSize.x) * 0.5f, end.y - titleSize.y - 6.0f * scale),
                      ImGui::GetColorU32(ImGuiCol_Text), visibleTitle.c_str());

    if (hovered && visibleTitle != title)
        ImGui::SetTooltip("%s", title.c_str());

    return clicked;
}

// Um knob giratório, no estilo de um pedal de guitarra de verdade — o
// ImGui não tem widget pronto pra isso, só sliders retos. Arrastar
// verticalmente gira o knob: pra cima aumenta, pra baixo diminui, como
// segurar o knob de verdade e girar o pulso.
//
// O ARCO VAI DE 135° A 405° (=45°)
// É a mesma convenção de um knob físico: o batente mínimo fica às 7 horas,
// o máximo às 5 horas, passando por cima (12 horas) no meio do caminho —
// nunca um giro completo, que não teria como indicar "ponta a ponta".
constexpr float kKnobAngleMin = 3.14159265f * 0.75f;
constexpr float kKnobAngleMax = 3.14159265f * 2.25f;

// Com texture, desenha a imagem do knob girada em vez do knob vetorial. A
// imagem tem o ponteiro às 12 horas, que é o meio do curso.
bool knob(const char* id, float* value, float minValue, float maxValue, float radius,
          SDL_Texture* texture = nullptr)
{
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const ImVec2 topLeft = ImGui::GetCursorScreenPos();
    const ImVec2 center(topLeft.x + radius, topLeft.y + radius);

    ImGui::InvisibleButton(id, ImVec2(radius * 2.0f, radius * 2.0f));

    const bool active = ImGui::IsItemActive();
    bool changed = false;

    if (active && io.MouseDelta.y != 0.0f)
    {
        // A faixa inteira do parâmetro cabe em 200 pixels de arraste —
        // rápido o bastante pra não cansar, fino o bastante pra não
        // passar direto pelo valor que se queria.
        const float speed = (maxValue - minValue) / 200.0f;
        *value = std::clamp(*value - io.MouseDelta.y * speed, minValue, maxValue);
        changed = true;
    }

    const float fraction = (maxValue > minValue) ? (*value - minValue) / (maxValue - minValue) : 0.0f;
    const float angle = kKnobAngleMin + fraction * (kKnobAngleMax - kKnobAngleMin);

    if (texture != nullptr)
    {
        const float rotation = angle - 3.14159265f * 1.5f;
        const float cosine = std::cos(rotation);
        const float sine = std::sin(rotation);
        auto corner = [&](float dx, float dy) {
            return ImVec2(center.x + (dx * cosine - dy * sine) * radius,
                          center.y + (dx * sine + dy * cosine) * radius);
        };
        drawList->AddImageQuad(textureRef(texture), corner(-1.0f, -1.0f), corner(1.0f, -1.0f),
                               corner(1.0f, 1.0f), corner(-1.0f, 1.0f));
        return changed;
    }

    const ImU32 body = ImGui::GetColorU32(ImGuiCol_FrameBgHovered);
    const ImU32 track = ImGui::GetColorU32(ImGuiCol_FrameBg);
    const ImU32 fill = ImGui::GetColorU32(
        (active || ImGui::IsItemHovered()) ? ImGuiCol_SliderGrabActive : ImGuiCol_SliderGrab);

    drawList->AddCircleFilled(center, radius, body, 32);

    drawList->PathArcTo(center, radius - 2.0f, kKnobAngleMin, kKnobAngleMax, 32);
    drawList->PathStroke(track, ImDrawFlags_None, 3.0f);

    drawList->PathArcTo(center, radius - 2.0f, kKnobAngleMin, angle, 32);
    drawList->PathStroke(fill, ImDrawFlags_None, 3.0f);

    const ImVec2 pointerStart(center.x + std::cos(angle) * radius * 0.3f,
                               center.y + std::sin(angle) * radius * 0.3f);
    const ImVec2 pointerEnd(center.x + std::cos(angle) * radius * 0.85f,
                             center.y + std::sin(angle) * radius * 0.85f);
    drawList->AddLine(pointerStart, pointerEnd, fill, 2.5f);

    return changed;
}

// Desenha o footswitch de um pedal (o botão redondo e o LED acima dele,
// aceso quando o pedal está ATIVO) centrado em center. Devolve true no
// clique — quem chama decide o que o bypass significa.
bool footswitch(ImVec2 center, bool bypassed)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 borderColor = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f));

    const float ledRadius = 5.0f;
    const ImVec2 ledCenter(center.x, center.y - kFootswitchRadius - 16.0f);

    if (!bypassed)
    {
        // Um halo suave ao redor, pra parecer que o LED emite luz, não só
        // uma bolinha colorida.
        drawList->AddCircleFilled(ledCenter, ledRadius * 2.4f,
                                   ImGui::GetColorU32(ImVec4(1.0f, 0.25f, 0.1f, 0.20f)), 16);
    }

    const ImU32 ledColor = bypassed
        ? ImGui::GetColorU32(ImVec4(0.22f, 0.07f, 0.05f, 1.0f))
        : ImGui::GetColorU32(ImVec4(1.0f, 0.3f, 0.12f, 1.0f));
    drawList->AddCircleFilled(ledCenter, ledRadius, ledColor, 16);

    ImGui::SetCursorScreenPos(ImVec2(center.x - kFootswitchRadius, center.y - kFootswitchRadius));
    ImGui::InvisibleButton("##footswitch", ImVec2(kFootswitchRadius * 2.0f, kFootswitchRadius * 2.0f));

    const bool clicked = ImGui::IsItemClicked();
    const bool hovered = ImGui::IsItemHovered();

    if (hovered)
        ImGui::SetTooltip(bypassed ? "ligar" : "desligar (bypass)");

    const ImU32 color = ImGui::GetColorU32(
        hovered ? ImVec4(0.40f, 0.38f, 0.35f, 1.0f) : ImVec4(0.26f, 0.25f, 0.23f, 1.0f));

    drawList->AddCircleFilled(center, kFootswitchRadius, color, 24);
    drawList->AddCircle(center, kFootswitchRadius, borderColor, 24, 2.0f);
    drawList->AddCircle(center, kFootswitchRadius * 0.55f,
                         ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.5f)), 20, 1.5f);

    return clicked;
}

// Deriva uma cor estável a partir do NOME do módulo (o mesmo texto que
// AudioModule::name() devolve) — não do tipo concreto. A UI continua sem
// saber o que cada módulo FAZ (ver o comentário no topo de DesktopUI.h);
// isto só dá a cada pedal uma identidade visual distinta e permanente,
// igual à cor de um pedal de verdade, sem precisar de uma tabela
// module->cor pra manter atualizada a cada módulo novo.
ImU32 colorForModuleName(const char* name, bool bypassed)
{
    std::uint32_t hash = 2166136261u;   // FNV-1a

    for (const char* c = name; *c != '\0'; ++c)
    {
        hash ^= static_cast<unsigned char>(*c);
        hash *= 16777619u;
    }

    const float hue = static_cast<float>(hash % 360u) / 360.0f;

    // Em bypass, o pedal fica visualmente "apagado" — menos saturado e
    // mais escuro — o que reforça o LED apagado no footswitch.
    const float saturation = bypassed ? 0.12f : 0.50f;
    const float value = bypassed ? 0.22f : 0.48f;

    float r = 0.0f, g = 0.0f, b = 0.0f;
    ImGui::ColorConvertHSVtoRGB(hue, saturation, value, r, g, b);

    return ImGui::GetColorU32(ImVec4(r, g, b, 1.0f));
}

// Mesma formatação de PedalboardUI::formatValue(): frequência em hertz e
// tempo em milissegundos não precisam de casas decimais; o resto precisa.
// O id do parâmetro é o que diz qual é o caso, não o tipo do módulo.
std::string formatValue(const Parameter& parameter, float value)
{
    char buffer[32];

    if (parameter.id() == "frequency")
        std::snprintf(buffer, sizeof(buffer), "%.0f Hz", static_cast<double>(value));
    else if (parameter.id() == "rate")
        std::snprintf(buffer, sizeof(buffer), "%.2f Hz", static_cast<double>(value));
    else if (parameter.id() == "time" || parameter.id() == "release" || parameter.id() == "attack")
        std::snprintf(buffer, sizeof(buffer), "%.0f ms", static_cast<double>(value) * 1000.0);
    else if (parameter.id() == "threshold" && parameter.maxValue() <= 0.3f && parameter.minValue() >= 0.0f)
        std::snprintf(buffer, sizeof(buffer), "%.3f", static_cast<double>(value));
    else
        std::snprintf(buffer, sizeof(buffer), "%.2f", static_cast<double>(value));

    return buffer;
}

// Piso em dB abaixo do qual o sinal já é inaudível na prática — mesmo
// valor e mesmo motivo de PedalboardUI::meter().
constexpr float kFloorDb = -60.0f;

// Converte amplitude linear em decibéis, com o piso acima. O ouvido
// percebe volume de forma logarítmica, não linear — ver o comentário em
// PedalboardUI.h sobre o motivo do medidor ser em dB.
float amplitudeToDb(float peak)
{
    const float db = peak > 0.0f ? 20.0f * std::log10(peak) : kFloorDb;
    return std::max(db, kFloorDb);
}

// Segundos como "mm:ss" — para posição de transporte e tempo de gravação.
std::string formatClock(double seconds)
{
    const int total = std::max(0, static_cast<int>(seconds));
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d", total / 60, total % 60);
    return buffer;
}

// A e B podem estar dentro do mesmo segundo em um trecho curto.
std::string formatClockTenths(double seconds)
{
    const int tenths = std::max(0, static_cast<int>(seconds * 10.0));
    char buffer[20];
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d.%01d",
                  tenths / 600, (tenths / 10) % 60, tenths % 10);
    return buffer;
}

// "20261006-142530": prefixo de arquivo de gravação. Ordena em ordem
// cronológica e nunca repete entre duas gravações separadas por um
// segundo ou mais.
std::string fileTimestamp()
{
    const std::time_t now = std::time(nullptr);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", std::localtime(&now));
    return buffer;
}

double secondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Botão com a cor de "gravando" — vermelho, como o REC de qualquer gravador.
bool recordButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f))
{
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.10f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.70f, 0.16f, 0.13f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.85f, 0.20f, 0.15f, 1.0f));
    const bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

// O ponteiro do afinador: uma régua de -50 a +50 cents com o centro
// marcado e uma agulha na posição do desvio. Verde dentro de kInTuneCents,
// âmbar perto, vermelho longe — a mesma leitura de um afinador de pedal.
void centsMeter(float cents, bool valid)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 22.0f;
    const ImVec2 topLeft = ImGui::GetCursorScreenPos();
    const ImVec2 bottomRight(topLeft.x + width, topLeft.y + height);
    const float centerX = topLeft.x + width * 0.5f;

    drawList->AddRectFilled(topLeft, bottomRight, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f);

    // Marcas a cada 10 cents; a do centro mais alta.
    for (int mark = -50; mark <= 50; mark += 10)
    {
        const float x = centerX + (static_cast<float>(mark) / 50.0f) * (width * 0.5f - 4.0f);
        const float inset = (mark == 0) ? 2.0f : 7.0f;
        drawList->AddLine(ImVec2(x, topLeft.y + inset), ImVec2(x, bottomRight.y - inset),
                          ImGui::GetColorU32(ImGuiCol_TextDisabled), mark == 0 ? 2.0f : 1.0f);
    }

    if (valid)
    {
        const float clamped = std::clamp(cents, -50.0f, 50.0f);
        const float x = centerX + (clamped / 50.0f) * (width * 0.5f - 4.0f);
        const float distance = std::fabs(cents);

        ImVec4 color(0.85f, 0.2f, 0.2f, 1.0f);
        if (distance <= kInTuneCents)
            color = ImVec4(0.3f, 0.85f, 0.4f, 1.0f);
        else if (distance <= 15.0f)
            color = kAccentColor;

        drawList->AddRectFilled(ImVec2(x - 3.0f, topLeft.y + 1.0f), ImVec2(x + 3.0f, bottomRight.y - 1.0f),
                                ImGui::GetColorU32(color), 2.0f);
    }

    ImGui::Dummy(ImVec2(width, height));
}

// Tema da identidade visual: fundo Charcoal, texto Ivory, Warm Gray para
// o secundário e Vintage Gold como acento — o dourado de placa de ampli
// vintage. Botões em pílula, como os rótulos da folha da marca. Chamado
// uma vez, logo após CreateContext().
void applyTheme()
{
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowRounding = 8.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 12.0f;
    style.GrabRounding = 12.0f;
    style.PopupRounding = 8.0f;
    style.ScrollbarRounding = 12.0f;
    style.TabRounding = 12.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;

    // Espaçamento mais folgado que o padrão do ImGui — sliders e checkboxes
    // colados uns nos outros parecem uma lista crua, não uma pedaleira.
    style.WindowPadding = ImVec2(16.0f, 16.0f);
    style.FramePadding = ImVec2(12.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 10.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.IndentSpacing = 20.0f;
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;

    const ImVec4 background = kCharcoal;
    const ImVec4 panel(0.153f, 0.153f, 0.149f, 1.00f);
    const ImVec4 panelHovered(0.212f, 0.204f, 0.188f, 1.00f);
    const ImVec4 panelActive(0.267f, 0.251f, 0.224f, 1.00f);
    const ImVec4 accent = kVintageGold;
    const ImVec4 accentHovered(0.851f, 0.769f, 0.631f, 1.00f);
    const ImVec4 accentActive(0.910f, 0.839f, 0.710f, 1.00f);
    const ImVec4 text = kIvory;
    const ImVec4 textDisabled = kWarmGray;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = text;
    colors[ImGuiCol_TextDisabled] = textDisabled;
    colors[ImGuiCol_WindowBg] = background;
    colors[ImGuiCol_ChildBg] = ImVec4(0.090f, 0.098f, 0.102f, 1.00f);
    colors[ImGuiCol_PopupBg] = panel;
    colors[ImGuiCol_Border] = ImVec4(kWarmGray.x, kWarmGray.y, kWarmGray.z, 0.22f);
    colors[ImGuiCol_FrameBg] = panel;
    colors[ImGuiCol_FrameBgHovered] = panelHovered;
    colors[ImGuiCol_FrameBgActive] = panelActive;
    colors[ImGuiCol_TitleBg] = background;
    colors[ImGuiCol_TitleBgActive] = background;
    colors[ImGuiCol_MenuBarBg] = panel;
    colors[ImGuiCol_ScrollbarBg] = background;
    colors[ImGuiCol_ScrollbarGrab] = panel;
    colors[ImGuiCol_ScrollbarGrabHovered] = panelHovered;
    colors[ImGuiCol_ScrollbarGrabActive] = panelActive;
    colors[ImGuiCol_CheckMark] = accent;
    colors[ImGuiCol_SliderGrab] = accent;
    colors[ImGuiCol_SliderGrabActive] = accentActive;
    colors[ImGuiCol_Button] = panel;
    colors[ImGuiCol_ButtonHovered] = panelHovered;
    colors[ImGuiCol_ButtonActive] = accentActive;
    colors[ImGuiCol_Header] = panel;
    colors[ImGuiCol_HeaderHovered] = panelHovered;
    colors[ImGuiCol_HeaderActive] = panelActive;
    colors[ImGuiCol_Separator] = ImVec4(kWarmGray.x, kWarmGray.y, kWarmGray.z, 0.30f);
    colors[ImGuiCol_SeparatorHovered] = accent;
    colors[ImGuiCol_SeparatorActive] = accentActive;
    // O medidor sobrescreve esta cor por chamada em drawMeter() (verde,
    // amarelo ou vermelho conforme o nível) — isto aqui é só o padrão.
    colors[ImGuiCol_PlotHistogram] = accent;
    colors[ImGuiCol_PlotHistogramHovered] = accentHovered;
    colors[ImGuiCol_Tab] = panel;
    colors[ImGuiCol_TabHovered] = panelHovered;
    colors[ImGuiCol_TabSelected] = panelActive;
    colors[ImGuiCol_DragDropTarget] = accent;
    colors[ImGuiCol_NavCursor] = accent;
    colors[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
}

// Texto em caixa alta com espaçamento largo entre as letras — o estilo dos
// rótulos da marca ("AUDIO TOOLS FOR CREATORS"). Avança o cursor como um
// item normal.
void trackedCaps(const char* label, ImVec4 color, ImFont* font, float tracking = 2.0f,
                 float size = kBrandLabelSize)
{
    // Sem a fonte da marca, a padrão no tamanho atual.
    ImGui::PushFont(font, font != nullptr ? size : 0.0f);

    std::string upper(label);
    for (char& c : upper)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 col = ImGui::GetColorU32(color);
    float x = origin.x;
    for (char c : upper)
    {
        const char glyph[2] = {c, '\0'};
        drawList->AddText(ImVec2(x, origin.y), col, glyph);
        x += ImGui::CalcTextSize(glyph).x + tracking;
    }
    ImGui::Dummy(ImVec2(std::max(0.0f, x - origin.x - tracking), ImGui::GetTextLineHeight()));
    ImGui::PopFont();
}

// O ImGuiKey de um nome de tecla ("1", "F1", "Keypad1"), o mesmo texto que
// ImGui::GetKeyName() devolve. ImGuiKey_None se o nome não for de tecla
// nenhuma (um preset editado à mão, por exemplo). Varre as ~150 teclas
// nomeadas: barato, e evita manter uma tabela própria de nomes.
ImGuiKey keyFromName(const std::string& name)
{
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k)
    {
        const ImGuiKey key = static_cast<ImGuiKey>(k);
        if (name == ImGui::GetKeyName(key))
            return key;
    }
    return ImGuiKey_None;
}

// Quais teclas podem acionar um grupo: as do teclado (de Tab até antes do
// gamepad), menos os modificadores — Ctrl/Shift/Alt sozinhos dispararem um
// grupo seria acidente na certa —, o Espaço, que já toca o loop de DI, e
// o Esc, que cancela a captura.
bool isAssignableKey(ImGuiKey key)
{
    if (key < ImGuiKey_Tab || key >= ImGuiKey_GamepadStart)
        return false;
    if (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper)
        return false;
    return key != ImGuiKey_Space && key != ImGuiKey_Escape;
}

// Os quatro traços inclinados que fecham os detalhes da folha da marca.
void drawBrandStripes(ImDrawList* drawList, ImVec2 origin, float height, ImU32 color)
{
    for (int i = 0; i < 4; ++i)
    {
        const float x = origin.x + static_cast<float>(i) * height * 0.75f;
        drawList->AddQuadFilled(ImVec2(x + height * 0.45f, origin.y), ImVec2(x + height * 0.80f, origin.y),
                                ImVec2(x + height * 0.35f, origin.y + height), ImVec2(x, origin.y + height),
                                color);
    }
}
}

DesktopUI::DesktopUI(LiveEngine& engine, std::string irsDirectory, bool developerMode)
    : m_engine(engine)
    , m_irsDirectory(std::move(irsDirectory))
    , m_developerMode(developerMode)
{
    m_library.scanImpulseResponses(m_irsDirectory);
    m_library.scanNamModels("models");
}

void DesktopUI::adoptRig(const Rig& rig)
{
    Preset current = preset::capture("Rig", m_engine.chain());
    for (const GearModel* model : m_library.rigModels(rig))
        current.chainItems.push_back({model->id, model->modules.size()});

    std::size_t covered = 0;
    for (const Preset::ChainItemState& item : current.chainItems)
        covered += item.moduleCount;
    while (covered < current.modules.size())
    {
        current.chainItems.push_back({"", 1});
        ++covered;
    }

    adoptChainLayout(current);

    // A cadeia não é mais o preset carregado — deixar o nome dele em
    // destaque seria mentir sobre o que está tocando.
    m_currentPresetName.clear();
    m_currentPresetPath.clear();
    m_rigMessage.clear();
}

std::size_t DesktopUI::firstFlatIndexForModule(std::size_t moduleIndex) const
{
    std::size_t flat = 0;
    const ModuleChain& chain = m_engine.chain();

    for (std::size_t i = 0; i < moduleIndex; ++i)
        flat += chain.moduleAt(i).parameterCount();

    return flat;
}

void DesktopUI::captureTargets()
{
    m_targets.clear();

    const ModuleChain& chain = m_engine.chain();

    for (std::size_t i = 0; i < chain.size(); ++i)
    {
        const AudioModule& module = chain.moduleAt(i);

        for (std::size_t p = 0; p < module.parameterCount(); ++p)
            m_targets.push_back(module.parameterAt(p).value());
    }
}

void DesktopUI::reportCommand(bool accepted)
{
    if (!accepted)
        m_rigMessage = "Comando recusado. Confira o controle ou tente novamente quando a fila liberar.";
}

void DesktopUI::requestParameter(std::size_t module, std::size_t parameter,
                                 std::size_t flat, float value)
{
    const bool accepted = m_engine.setParameter(module, parameter, value);
    if (accepted)
        m_targets[flat] = value;
    reportCommand(accepted);
}

bool DesktopUI::initWindow()
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        std::cerr << "erro: SDL_Init falhou: " << SDL_GetError() << "\n";
        return false;
    }

    // O tamanho pedido não pode passar da área útil da tela (a que exclui
    // a barra de tarefas): numa tela menor que 900px de altura, uma janela
    // de 900px nasceria parcialmente fora da área visível.
    //
    // A MARGEM COBRE A DECORAÇÃO DA JANELA
    // SDL_CreateWindow recebe o tamanho da ÁREA DE CONTEÚDO, não da janela
    // inteira — a barra de título e as bordas que o Windows desenha em
    // volta disso ainda somam por cima. Sem desconto, pedir uma altura
    // igual à área útil inteira empurra a barra de título pra cima do
    // topo da tela, de onde os botões de minimizar e fechar ficam
    // inacessíveis (foi exatamente o que aconteceu na primeira versão
    // desta janela).
    int windowWidth = kWindowWidth;
    int windowHeight = kWindowHeight;

    SDL_Rect usableBounds{};
    const bool hasUsableBounds = SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usableBounds);

    if (hasUsableBounds)
    {
        windowWidth = std::min(windowWidth, usableBounds.w - 40);
        windowHeight = std::min(windowHeight, usableBounds.h - 80);
    }

    // RESIZABLE: a cadeia inteira pode não caber na altura pedida — melhor
    // deixar a pessoa redimensionar (ou usar a barra de rolagem, que o
    // ImGui já desenha sozinho) do que travar um tamanho fixo.
    //
    // MAXIMIZED: a pedaleira tem editor, cadeia e biblioteca na mesma tela;
    // numa tela de notebook (1366x768) a janela solta deixava o editor com
    // pouco mais de 150px de altura. Maximizada, ela usa a área útil toda;
    // o tamanho acima vale para quando a pessoa restaura a janela.
    m_window = SDL_CreateWindow("IbiFX", windowWidth, windowHeight,
                                SDL_WINDOW_RESIZABLE | SDL_WINDOW_MAXIMIZED);

    if (m_window == nullptr)
    {
        std::cerr << "erro: SDL_CreateWindow falhou: " << SDL_GetError() << "\n";
        return false;
    }

    // Posiciona explicitamente perto do canto superior esquerdo da área
    // útil, em vez de confiar na centralização automática do SDL — foi
    // justamente ela que colocou a barra de título fora da tela antes.
    if (hasUsableBounds)
        SDL_SetWindowPosition(m_window, usableBounds.x + 20, usableBounds.y + 40);
    SDL_SetWindowMinimumSize(m_window, 960, 600);

    m_renderer = SDL_CreateRenderer(m_window, nullptr);

    if (m_renderer == nullptr)
    {
        std::cerr << "erro: SDL_CreateRenderer falhou: " << SDL_GetError() << "\n";
        return false;
    }

    SDL_SetRenderVSync(m_renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();

    // Sem ibifx.ini: a janela é fixa, nao ha layout de paineis pra lembrar
    // entre execucoes, e gravar um arquivo por engano no diretorio de
    // trabalho seria uma surpresa desagradavel.
    io.IniFilename = nullptr;

    // 13px (o padrao do ImGui) e pensado pra ferramenta de desenvolvedor
    // compacta, nao pra uma pedaleira que vai ser lida a distancia. A
    // fonte embutida e um bitmap rasterizado neste tamanho, entao ela sai
    // nitida — nao e um upscale borrado de algo menor.
    ImFontConfig fontConfig;
    fontConfig.SizePixels = 19.0f;
    io.Fonts->AddFontDefault(&fontConfig);

    // Opcional, como o logo: sem o arquivo, os rótulos usam a padrão.
    std::error_code fontError;
    if (std::filesystem::exists(kBrandFontPath, fontError))
        m_brandFont = io.Fonts->AddFontFromFileTTF(kBrandFontPath, kBrandLabelSize);

    applyTheme();

    // O logo é opcional: sem o arquivo (rodando de outra pasta), o
    // cabeçalho cai para o nome em texto. A textura pertence ao renderer,
    // que a libera em SDL_DestroyRenderer().
    m_logoTexture = loadTexture(kLogoPath, m_logoWidth, m_logoHeight);

    // Peças comuns às skins de equipamento. Sem elas, cada skin ainda
    // desenha corpo e knobs; só faltam LED e footswitch.
    const std::string shared = std::string(kGearAssetsDir) + "/_shared/";
    float ignoredWidth = 0.0f, ignoredHeight = 0.0f;
    m_ledOnTexture = loadTexture(shared + "led-on.png", ignoredWidth, ignoredHeight);
    m_ledOffTexture = loadTexture(shared + "led-off.png", ignoredWidth, ignoredHeight);
    m_footswitchTexture = loadTexture(shared + "footswitch.png", m_footswitchWidth, m_footswitchHeight);

    ImGui_ImplSDL3_InitForSDLRenderer(m_window, m_renderer);
    ImGui_ImplSDLRenderer3_Init(m_renderer);

    return true;
}

void DesktopUI::shutdownWindow()
{
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    if (m_renderer != nullptr)
        SDL_DestroyRenderer(m_renderer);

    if (m_window != nullptr)
        SDL_DestroyWindow(m_window);

    SDL_Quit();
}

bool DesktopUI::startAudio()
{
    try
    {
        if (m_engine.start(m_mode, m_sampleRate, m_blockSize))
        {
            m_audioStartError.clear();
            return true;
        }

        m_audioStartError = m_engine.lastError();
    }
    catch (const std::exception& error)
    {
        m_audioStartError = error.what();
    }

    return false;
}

void DesktopUI::drawMeter(const char* label, float peakLinear, float width) const
{
    const float db = amplitudeToDb(peakLinear);
    const float fraction = std::clamp((db - kFloorDb) / (0.0f - kFloorDb), 0.0f, 1.0f);

    // As mesmas tres faixas da PedalboardUI: verde saudavel, amarelo perto
    // do teto, vermelho onde vai cortar.
    ImVec4 color(0.2f, 0.75f, 0.2f, 1.0f);
    if (db > -3.0f)
        color = ImVec4(0.85f, 0.2f, 0.2f, 1.0f);
    else if (db > -12.0f)
        color = ImVec4(0.85f, 0.75f, 0.1f, 1.0f);

    char overlay[32];
    std::snprintf(overlay, sizeof(overlay), "%.1f dB", db);

    // O rótulo vai à esquerda, e a barra ocupa o resto da largura pedida.
    ImGui::BeginGroup();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(0.0f, 6.0f);
    const float labelWidth = ImGui::CalcTextSize(label).x + 6.0f;
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(fraction, ImVec2(std::max(40.0f, width - labelWidth), 0.0f), overlay);
    ImGui::PopStyleColor();
    ImGui::EndGroup();
}

void DesktopUI::drawPedal(std::size_t moduleIndex, std::size_t firstFlatIndex)
{
    const ModuleChain& chain = m_engine.chain();
    const AudioModule& module = chain.moduleAt(moduleIndex);
    const bool bypassed = chain.isBypassed(moduleIndex);
    const std::size_t paramCount = module.parameterCount();

    // Até 2 knobs por linha — um pedal de 1 ou 2 controles fica numa fileira
    // só; de 3 ou 4, duas fileiras. É o mesmo arranjo de um pedal físico
    // com vários potenciômetros na tampa.
    const int columns = (paramCount <= 1) ? 1 : 2;
    const int rows = (paramCount == 0)
        ? 0
        : static_cast<int>((paramCount + static_cast<std::size_t>(columns) - 1) / static_cast<std::size_t>(columns));

    const float bodyHeight = kPedalHeaderHeight
                            + static_cast<float>(rows) * kPedalKnobRowHeight
                            + kPedalFootswitchAreaHeight;

    // O corpo do pedal é uma CHILD WINDOW, não desenho livre por cima da
    // janela principal. É o jeito robusto de compor vários sub-widgets
    // (nome, knobs, footswitch) posicionados à mão com
    // SetCursorScreenPos(): a child tem seu próprio sistema de
    // coordenadas, então nada que aconteça dentro dela confunde o
    // rastreamento de limites da janela "IbiFX" por fora. Sem isso, o
    // ImGui acusa "Code uses SetCursorPos()/SetCursorScreenPos() to
    // extend window/parent boundaries" — foi exatamente o que a primeira
    // versão desta função, com Dummy() + reposicionamento manual, fazia.
    //
    // Depois do EndChild(), a child inteira vira UM item só pro layout da
    // janela principal — SameLine() funciona normalmente, sem ambiguidade.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);

    ImGui::BeginChild("pedal", ImVec2(kPedalWidth, bodyHeight), ImGuiChildFlags_None,
                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 bodyMax(origin.x + kPedalWidth, origin.y + bodyHeight);

    const ImU32 bodyColor = colorForModuleName(module.name(), bypassed);
    const ImU32 borderColor = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f));

    drawList->AddRectFilled(origin, bodyMax, bodyColor, 10.0f);
    drawList->AddRect(origin, bodyMax, borderColor, 10.0f, 0, 2.0f);

    // Nome do pedal, centralizado no topo — a etiqueta serigrafada.
    const ImVec2 nameSize = ImGui::CalcTextSize(module.name());
    ImGui::SetCursorScreenPos(ImVec2(origin.x + (kPedalWidth - nameSize.x) * 0.5f, origin.y + 8.0f));
    ImGui::TextUnformatted(module.name());

    // reset() descarta o estado do efeito e preserva os parâmetros.
    ImGui::SetCursorScreenPos(ImVec2(bodyMax.x - 30.0f, origin.y + 5.0f));
    if (ImGui::SmallButton("R"))
    {
        reportCommand(m_engine.resetModule(moduleIndex));
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("reset");

    // Os knobs, em grade.
    const float gridTop = origin.y + kPedalHeaderHeight;
    const float cellWidth = kPedalWidth / static_cast<float>(columns);

    for (std::size_t p = 0; p < paramCount; ++p)
    {
        const Parameter& parameter = module.parameterAt(p);
        const std::size_t index = firstFlatIndex + p;

        const int column = static_cast<int>(p) % columns;
        const int row = static_cast<int>(p) / columns;

        const float cellCenterX = origin.x + cellWidth * (static_cast<float>(column) + 0.5f);
        const float cellTop = gridTop + static_cast<float>(row) * kPedalKnobRowHeight;

        ImGui::PushID(static_cast<int>(p));

        const ImVec2 labelSize = ImGui::CalcTextSize(parameter.label().c_str());
        ImGui::SetCursorScreenPos(ImVec2(cellCenterX - labelSize.x * 0.5f, cellTop));
        ImGui::TextUnformatted(parameter.label().c_str());

        const float knobTop = cellTop + ImGui::GetTextLineHeight() + 4.0f;
        ImGui::SetCursorScreenPos(ImVec2(cellCenterX - kPedalKnobRadius, knobTop));

        float value = m_targets[index];

        // Desenha o ALVO local, não o parameter.value() lido agora — ver o
        // comentário de m_targets no header.
        if (knob("##knob", &value, parameter.minValue(), parameter.maxValue(), kPedalKnobRadius))
        {
            requestParameter(moduleIndex, p, index, value);
        }

        const std::string formatted = formatValue(parameter, m_targets[index]);
        const ImVec2 valueSize = ImGui::CalcTextSize(formatted.c_str());
        ImGui::SetCursorScreenPos(
            ImVec2(cellCenterX - valueSize.x * 0.5f, knobTop + kPedalKnobRadius * 2.0f + 4.0f));
        ImGui::TextUnformatted(formatted.c_str());

        ImGui::PopID();
    }

    // O footswitch: um botão redondo grande, apertável com o mouse do
    // mesmo jeito que se aperta com o pé. É o bypass em si — não um botão
    // a mais pra achar escondido num canto.
    if (footswitch(ImVec2(origin.x + kPedalWidth * 0.5f, bodyMax.y - kPedalPadding - kFootswitchRadius), bypassed))
        reportCommand(m_engine.toggleBypass(moduleIndex));

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::refreshPresetList()
{
    m_presetFiles.clear();
    m_presetNames.clear();
    for (const std::filesystem::path& directory : {std::filesystem::path(kPresetsDir),
                                                   std::filesystem::path(kPresetsDir) / "factory"})
    {
        std::error_code error;
        if (!std::filesystem::is_directory(directory, error))
            continue;

        for (const auto& entry : std::filesystem::directory_iterator(directory, error))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".ibifxpreset")
            {
                const std::string path = entry.path().string();
                m_presetFiles.push_back(path);
                try
                {
                    m_presetNames[path] = preset::load(path).name;
                }
                catch (const std::exception&)
                {
                    m_presetNames[path] = entry.path().stem().string();
                }
            }
        }
    }

    std::sort(m_presetFiles.begin(), m_presetFiles.end());
}

void DesktopUI::loadPreset(const std::string& path)
{
    replaceChain({}, {}, path);
}

void DesktopUI::adoptPreset(const Preset& loaded, const std::string& path)
{
    adoptChainLayout(loaded);

    // Tecla vazia = o preset não definiu (preset antigo): fica a que já
    // estava, em vez de o grupo perder a tecla.
    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        if (!loaded.groupKeys[g].empty())
            m_groupKeys[g] = loaded.groupKeys[g];
    }

    m_currentPresetName = loaded.name;
    m_currentPresetPath = path;
    m_presetMessage = "preset carregado: " + loaded.name;
}

void DesktopUI::replaceChain(Preset source, std::function<void()> afterEdit, std::string path)
{
    const bool loading = !path.empty();
    if (m_engine.rigBusy() && (!loading || m_afterEdit))
    {
        m_rigMessage = "Aguarde a troca atual antes de editar a cadeia.";
        return;
    }

    auto& message = loading ? m_presetMessage : m_rigMessage;
    try
    {
        if (m_engine.isRunning())
        {
            m_engine.requestRig({std::move(source), std::move(path), m_fadeMs});
            m_afterEdit = std::move(afterEdit);
            message = loading ? "Preparando preset..." : "Preparando cadeia...";
            return;
        }

        // Recuperação quando não há dispositivo rodando. A primeira
        // partida ainda precisa negociar a taxa antes de tocar.
        if (loading) source = preset::load(path);
        ModuleChain candidate;
        std::vector<std::string> missing;
        preset::apply(source, candidate, &missing);
        m_engine.chain().swapModules(candidate);
        if (!startAudio())
        {
            m_engine.chain().swapModules(candidate);
            message = "erro ao iniciar o motor: " + m_audioStartError;
            return;
        }
        m_afterEdit = std::move(afterEdit);
        finishChange({std::move(source), std::move(path), {}, std::move(missing)});
    }
    catch (const std::exception& error)
    {
        message = std::string("erro: ") + error.what();
    }
}

void DesktopUI::finishChange(RigTransition::Result result)
{
    auto afterEdit = std::exchange(m_afterEdit, {});
    if (!result.error.empty())
    {
        (afterEdit ? m_rigMessage : m_presetMessage) = "erro: " + result.error;
        return;
    }

    ++m_rigGeneration;
    captureTargets();
    if (afterEdit)
    {
        adoptChainLayout(result.preset);
        m_currentPresetName.clear();
        m_currentPresetPath.clear();
        afterEdit();
    }
    else
    {
        adoptPreset(result.preset, result.path);
        if (m_engine.rigBusy()) m_presetMessage = "Preparando proximo preset...";
    }
    // O preset toca sem esses arquivos e continua guardando os caminhos.
    if (!result.missing.empty())
    {
        std::string names;
        for (const auto& file : result.missing)
            names += (names.empty() ? "" : ", ") + std::filesystem::path(file).filename().string();
        (afterEdit ? m_rigMessage : m_presetMessage) += " | arquivos ausentes, em passagem direta: " + names;
    }
}

void DesktopUI::adoptChainLayout(const Preset& source)
{
    m_scenes = source.scenes;
    m_lastScene.reset();
    m_sceneEdit = 0;
    m_chainItems.clear();
    m_expandedSegments.clear();

    auto adoptStates = [&](const std::vector<Preset::ChainItemState>& states) {
        std::size_t firstModule = 0;
        for (const Preset::ChainItemState& state : states)
        {
            // O desktop ainda não desenha o loop de efeitos. Um amp com loop
            // não ocupa módulos contíguos, então a cadeia aparece módulo a
            // módulo, com o som intacto.
            if (state.loopItems > 0) return false;
            if (state.moduleCount == 0 || firstModule + state.moduleCount > source.modules.size())
                return false;
            m_chainItems.push_back({state.gearId, firstModule, state.moduleCount, state.groups});
            firstModule += state.moduleCount;
        }
        return firstModule == source.modules.size();
    };

    if (!source.chainItems.empty() && adoptStates(source.chainItems))
    {
        m_selectedItem = m_chainItems.empty() ? kNoSelection : 0;
        return;
    }

    m_chainItems.clear();

    // Compatibilidade: presets antigos conheciam apenas o Rig fixo. Ele é
    // convertido uma vez para a sequência livre, sem reaplicar receitas.
    Rig legacyRig;
    bool hasLegacyRig = !source.rig.empty() && m_library.matchesRig(source, source.rig);
    if (hasLegacyRig)
        legacyRig = source.rig;
    else
        hasLegacyRig = m_library.inferRig(source, legacyRig);

    std::size_t firstModule = 0;
    if (hasLegacyRig)
    {
        for (const GearModel* model : m_library.rigModels(legacyRig))
        {
            m_chainItems.push_back({model->id, firstModule, model->modules.size()});
            firstModule += model->modules.size();
        }
    }

    while (firstModule < source.modules.size())
    {
        m_chainItems.push_back({"", firstModule, 1});
        ++firstModule;
    }

    m_selectedItem = m_chainItems.empty() ? kNoSelection : 0;
}

Preset DesktopUI::captureCurrentPreset(const std::string& name) const
{
    Preset captured = preset::capture(name, m_engine.chain());
    captured.scenes = m_scenes;

    std::size_t covered = 0;
    for (const ChainItem& item : m_chainItems)
    {
        if (item.moduleCount == 0 || item.firstModule != covered
            || covered + item.moduleCount > captured.modules.size())
        {
            captured.chainItems.clear();
            break;
        }
        captured.chainItems.push_back({.gearId = item.gearId, .moduleCount = item.moduleCount, .groups = item.groups});
        covered += item.moduleCount;
    }

    if (covered != captured.modules.size())
    {
        captured.chainItems.clear();
        for (std::size_t i = 0; i < captured.modules.size(); ++i)
            captured.chainItems.push_back({"", 1});
    }

    captured.groupKeys = m_groupKeys;
    return captured;
}

std::size_t DesktopUI::ParallelSection::laneBegin(std::size_t lane) const
{
    return heads[lane] + 1;
}

std::size_t DesktopUI::ParallelSection::laneEnd(std::size_t lane) const
{
    return lane + 1 < heads.size() ? heads[lane + 1] : merge;
}

std::vector<DesktopUI::ParallelSection> DesktopUI::parallelSections() const
{
    // Um marcador é reconhecido pelo módulo, não pelo id do catálogo: um
    // preset salvo à mão pode ter o Split como módulo cru.
    const ModuleChain& chain = m_engine.chain();
    auto markerName = [&](const ChainItem& item) -> std::string {
        if (item.moduleCount != 1 || item.firstModule >= chain.size())
            return {};
        const std::string name = chain.moduleAt(item.firstModule).name();
        return (name == "Split" || name == "Branch" || name == "Merge") ? name : std::string();
    };

    std::vector<ParallelSection> sections;
    ParallelSection open;
    bool isOpen = false;

    for (std::size_t i = 0; i < m_chainItems.size(); ++i)
    {
        const std::string name = markerName(m_chainItems[i]);
        if (name == "Split")
        {
            // Um Split dentro de outro desfaz o trecho aberto: sem
            // aninhamento.
            open = {};
            open.heads.push_back(i);
            isOpen = true;
        }
        else if (name == "Branch" && isOpen)
        {
            open.heads.push_back(i);
        }
        else if (name == "Merge" && isOpen)
        {
            open.merge = i;
            sections.push_back(open);
            isOpen = false;
        }
    }
    return sections;
}

void DesktopUI::insertGearAt(const std::string& gearId, std::size_t itemIndex)
{
    const GearModel* model = m_library.find(gearId);
    if (model == nullptr || itemIndex > m_chainItems.size())
        return;

    // O trecho paralelo em que o ponto de inserção cai, se cair num:
    // depois do Split e até o Merge (inclusive — inserir NO índice do Merge
    // é inserir no fim do último caminho).
    const std::vector<ParallelSection> sections = parallelSections();
    const ParallelSection* inside = nullptr;
    for (const ParallelSection& section : sections)
    {
        if (itemIndex > section.heads.front() && itemIndex <= section.merge)
            inside = &section;
    }

    // O Split já vem montado com um segundo caminho e o Merge: sozinho ele
    // não faz nada, e montar as três peças à mão seria só trabalho.
    std::vector<const GearModel*> toInsert = {model};
    if (gearId == "route.split")
    {
        if (inside != nullptr)
        {
            m_rigMessage = "nao da para abrir um Split dentro de outro";
            return;
        }
        toInsert = {model, m_library.find("route.branch"), m_library.find("route.merge")};
    }
    else if (gearId == "route.branch")
    {
        if (inside == nullptr)
        {
            m_rigMessage = "um caminho so entra dentro de um Split";
            return;
        }
        if (inside->heads.size() >= kMaxLanes)
        {
            m_rigMessage = "no maximo " + std::to_string(kMaxLanes) + " caminhos em paralelo";
            return;
        }
    }
    else if (gearId == "route.merge")
    {
        m_rigMessage = "o Merge ja vem com o Split";
        return;
    }

    Preset edited = captureCurrentPreset("Cadeia");
    auto firstModuleOf = [&edited](std::size_t item) {
        std::size_t index = 0;
        for (std::size_t i = 0; i < item; ++i)
            index += edited.chainItems[i].moduleCount;
        return index;
    };

    // Um caminho vazio passa o sinal seco, e somar a guitarra crua ao amp
    // soa mal. Por isso o equipamento que entra num caminho vazio e mudo
    // liga o caminho — o caminho novo começa mudo (abaixo) e acende sozinho
    // quando recebe o primeiro amp.
    if (inside != nullptr && gearId != "route.branch")
    {
        for (std::size_t lane = 0; lane < inside->heads.size(); ++lane)
        {
            if (itemIndex >= inside->laneBegin(lane) && itemIndex <= inside->laneEnd(lane)
                && inside->laneBegin(lane) == inside->laneEnd(lane))
            {
                const auto head = firstModuleOf(inside->heads[lane]);
                edited.modules[head].bypassed = false;
                for (auto& scene : edited.scenes)
                    if (scene) scene->slots[head].bypassed = false;
            }
        }
    }

    std::size_t moduleIndex = firstModuleOf(itemIndex);
    for (std::size_t k = 0; k < toInsert.size(); ++k)
    {
        const GearModel* piece = toInsert[k];
        auto added = piece->modules;
        if (piece->id == "route.branch") added.front().bypassed = true;
        edited.insertModules(moduleIndex, added);
        edited.chainItems.insert(edited.chainItems.begin() + static_cast<std::ptrdiff_t>(itemIndex + k),
                                 {piece->id, piece->modules.size()});

        moduleIndex += piece->modules.size();
    }
    edited.rig = {};

    std::string message = model->name + " inserido na cadeia";
    if (gearId == "route.split" || gearId == "route.branch")
        message += ": o caminho novo comeca mudo e liga quando receber um amp";
    replaceChain(std::move(edited), [this, itemIndex, message] {
        m_selectedItem = itemIndex;
        m_rigMessage = message;
    });
}

void DesktopUI::removeChainItem(std::size_t itemIndex)
{
    if (itemIndex >= m_chainItems.size())
        return;

    // Normalmente sai um item só. Marcadores levam junto o que eles
    // estruturam: o Split remove o trecho paralelo inteiro, um Branch
    // remove o caminho dele. Tirar só o marcador deixaria amps que estavam
    // em paralelo ligados em série.
    std::size_t first = itemIndex;
    std::size_t last = itemIndex + 1;
    for (const ParallelSection& section : parallelSections())
    {
        if (itemIndex == section.merge)
        {
            m_rigMessage = "para tirar os caminhos paralelos, remova o Split";
            return;
        }
        if (itemIndex == section.heads.front())
        {
            last = section.merge + 1;
        }
        for (std::size_t lane = 1; lane < section.heads.size(); ++lane)
        {
            if (itemIndex == section.heads[lane])
                last = section.laneEnd(lane);
        }
    }

    Preset edited = captureCurrentPreset("Cadeia");
    std::size_t moduleIndex = 0;
    for (std::size_t i = 0; i < first; ++i)
        moduleIndex += edited.chainItems[i].moduleCount;
    std::size_t count = 0;
    for (std::size_t i = first; i < last; ++i)
        count += edited.chainItems[i].moduleCount;

    edited.eraseModules(moduleIndex, count);
    edited.chainItems.erase(edited.chainItems.begin() + static_cast<std::ptrdiff_t>(first),
                            edited.chainItems.begin() + static_cast<std::ptrdiff_t>(last));
    edited.rig = {};

    replaceChain(std::move(edited), [this, first, last] {
        if (!m_chainItems.empty())
            m_selectedItem = std::min(first, m_chainItems.size() - 1);
        m_rigMessage = last - first > 1 ? "itens removidos da cadeia" : "item removido da cadeia";
    });
}

void DesktopUI::moveChainItem(std::size_t from, std::size_t insertionIndex)
{
    if (from >= m_chainItems.size() || insertionIndex > m_chainItems.size()
        || insertionIndex == from || insertionIndex == from + 1)
        return;

    // Marcadores de caminho não se movem sozinhos: arrastar só o Merge para
    // fora do lugar desmontaria o trecho. A GUI nem oferece o arraste deles
    // (ver drawSignalChain()); isto cobre qualquer outro chamador.
    for (const ParallelSection& section : parallelSections())
    {
        if (from == section.merge
            || std::find(section.heads.begin(), section.heads.end(), from) != section.heads.end())
            return;
    }

    Preset edited = captureCurrentPreset("Cadeia");
    std::size_t moduleFrom = 0;
    for (std::size_t i = 0; i < from; ++i)
        moduleFrom += edited.chainItems[i].moduleCount;

    const Preset::ChainItemState movedItem = edited.chainItems[from];
    edited.chainItems.erase(edited.chainItems.begin() + static_cast<std::ptrdiff_t>(from));

    std::size_t destinationItem = insertionIndex;
    if (from < insertionIndex)
        --destinationItem;

    std::size_t moduleDestination = 0;
    for (std::size_t i = 0; i < destinationItem; ++i)
        moduleDestination += edited.chainItems[i].moduleCount;

    edited.moveModules(moduleFrom, movedItem.moduleCount, moduleDestination);
    edited.chainItems.insert(edited.chainItems.begin() + static_cast<std::ptrdiff_t>(destinationItem), movedItem);
    edited.rig = {};

    replaceChain(std::move(edited), [this, destinationItem] {
        m_selectedItem = destinationItem;
        m_rigMessage = "ordem da cadeia atualizada";
    });
}

void DesktopUI::recallScene(std::size_t index)
{
    if (!m_scenes[index] || m_engine.rigBusy() || !m_engine.isRunning()) return;
    if (!m_engine.chain().pushScene(*m_scenes[index]))
    {
        m_rigMessage = "Cena recusada. Confira a cadeia ou tente de novo quando a fila liberar.";
        return;
    }
    m_sceneEdit = index;
    m_lastScene = index;
    m_rigMessage = "Cena " + std::string(1, static_cast<char>('A' + index)) + " · " + m_scenes[index]->name;
}

void DesktopUI::drawScenes()
{
    auto& chain = m_engine.chain();
    ImGui::TextDisabled("Tocar com as teclas 1 a 4");
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    const float width = (ImGui::GetContentRegionAvail().x + gap) / static_cast<float>(m_scenes.size()) - gap;
    for (std::size_t i = 0; i < m_scenes.size(); ++i)
    {
        if (i) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        auto& snapshot = m_scenes[i];
        const auto rgb = snapshot ? snapshot->color : 0x484848u;
        const ImVec4 color(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(color.x, color.y, color.z, m_lastScene == i ? 0.85f : 0.35f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x, color.y, color.z, 0.65f));
        const char label[] = {static_cast<char>('A' + i), '\0'};
        if (ImGui::Button(label, ImVec2(width, 42)))
        {
            m_sceneEdit = i;
            if (snapshot) recallScene(i);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", snapshot ? snapshot->name.c_str() : "Vazia · selecione para gravar");
        ImGui::PopStyleColor(2);
        ImGui::PopID();
    }

    float db = chain.outputDb();
    ImGui::SetNextItemWidth(-75);
    if (ImGui::SliderFloat("Saída", &db, -60, 12, "%.1f dB", ImGuiSliderFlags_AlwaysClamp))
        reportCommand(chain.pushCommand({Command::Type::SetOutput, 0, 0, db}));

    // O destino de gravação pode ser escolhido sem tocar a cena anterior.
    ImGui::TextUnformatted("Gravar em");
    for (std::size_t i = 0; i < m_scenes.size(); ++i)
    {
        ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        const char label[] = {static_cast<char>('A' + i), '\0'};
        if (ImGui::RadioButton(label, m_sceneEdit == i)) m_sceneEdit = i;
        ImGui::PopID();
    }
    ImGui::PushID(static_cast<int>(m_sceneEdit));
    auto& selected = m_scenes[m_sceneEdit];
    ImGui::BeginDisabled(!m_engine.isRunning() || chain.pendingCommandCount() || chain.pendingMidiCommandCount());
    if (ImGui::Button(selected ? "Atualizar com o som atual" : "Gravar som atual", ImVec2(-1, 0)))
    {
        auto captured = scene::capture(chain);
        if (selected)
        {
            captured.name = selected->name;
            captured.color = selected->color;
            captured.transitionMs = selected->transitionMs;
            captured.midiProgram = selected->midiProgram;
        }
        else
        {
            constexpr std::uint32_t colors[] = {0x56bb9a, 0xd6a354, 0xcf6551, 0x9482d6};
            captured.name = "Cena " + std::string(1, static_cast<char>('A' + m_sceneEdit));
            captured.color = colors[m_sceneEdit % std::size(colors)];
        }
        selected = std::move(captured);
        m_lastScene = m_sceneEdit;
    }
    ImGui::EndDisabled();
    if (selected)
    {
        char name[96];
        std::snprintf(name, sizeof(name), "%s", selected->name.c_str());
        ImGui::SetNextItemWidth(-75);
        if (ImGui::InputText("Nome", name, sizeof(name))) selected->name = name;
        auto& rgb = selected->color;
        float colors[] = {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f};
        if (ImGui::ColorEdit3("Cor", colors, ImGuiColorEditFlags_NoInputs))
        {
            auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(v * 255)); };
            rgb = (byte(colors[0]) << 16) | (byte(colors[1]) << 8) | byte(colors[2]);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-75);
        ImGui::SliderInt("Rampa", &selected->transitionMs, 0, 2000, "%d ms", ImGuiSliderFlags_AlwaysClamp);
        int pc = selected->midiProgram;
        ImGui::SetNextItemWidth(-90);
        if (ImGui::SliderInt("MIDI PC", &pc, -1, 127, pc < 0 ? "Desligado" : "%d", ImGuiSliderFlags_AlwaysClamp))
        {
            if (!scene::program(m_scenes, {MidiMessage::Type::ProgramChange, 0, pc}))
                selected->midiProgram = pc;
            else if (pc != selected->midiProgram)
                m_rigMessage = "Programa MIDI em uso por outra cena.";
        }
        if (ImGui::SmallButton("Remover cena"))
        {
            selected.reset();
            if (m_lastScene == m_sceneEdit) m_lastScene.reset();
        }
    }
    ImGui::PopID();
#ifdef __APPLE__
    bool enabled = m_sceneMidi.active();
    if (ImGui::Checkbox("Receber MIDI", &enabled))
    {
        if (!enabled) m_sceneMidi.stop();
        else if (!m_sceneMidi.start()) m_rigMessage = "Nenhuma entrada MIDI disponível.";
    }
#endif
    ImGui::TextWrapped("Salve o preset para guardar as cenas.");
    ImGui::Spacing();
}

void DesktopUI::drawGearBrowser()
{
    drawSectionHeader("Biblioteca");

    if (ImGui::CollapsingHeader("Presets"))
    {
        ImGui::Indent();
        drawPresetPanel(false);
        ImGui::Unindent();
    }

    ImGui::BeginDisabled(m_engine.rigBusy());
    if (ImGui::CollapsingHeader("Cenas"))
        drawScenes();
    if (ImGui::CollapsingHeader("Cadeia atual"))
    {
        ImGui::Indent();
        drawRigStrip(false);
        ImGui::Unindent();
    }

    constexpr GearCategory kCategories[] = {GearCategory::Stomp, GearCategory::Amp,
                                            GearCategory::Cabinet, GearCategory::Rack,
                                            GearCategory::Equalizer, GearCategory::Routing};
    constexpr const char* kLabels[] = {"Pedais", "Amp", "Cab", "Rack", "EQ", "Rota"};

    // Cada botão com a largura do próprio texto, quebrando a linha quando
    // não cabe: larguras fixas cortavam "Pedais" e a fileira passava da
    // borda do painel.
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, ImGui::GetStyle().FramePadding.y));
    const float rightEdge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < 6; ++i)
    {
        const float buttonWidth = ImGui::CalcTextSize(kLabels[i]).x + 16.0f;
        if (i > 0)
        {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + buttonWidth > rightEdge)
                ImGui::NewLine();
        }
        const bool selected = m_browserCategory == kCategories[i];
        if (selected)
            ImGui::PushStyleColor(ImGuiCol_Button, kSurfaceSelected);
        if (ImGui::Button(kLabels[i], ImVec2(buttonWidth, 0.0f)))
            m_browserCategory = kCategories[i];
        if (selected)
            ImGui::PopStyleColor();
    }
    ImGui::PopStyleVar();

    ImGui::Spacing();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Arraste para um ponto da linha. Duplo clique adiciona no final.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();
    drawGearCategory(m_browserCategory, gearCategoryName(m_browserCategory), true);
    ImGui::EndDisabled();

    if (!m_rigMessage.empty())
    {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", m_rigMessage.c_str());
    }
}

void DesktopUI::drawGearCategory(GearCategory category, const char* label, bool defaultOpen)
{
    ImGui::PushID(label);
    const std::vector<const GearModel*> models = m_library.modelsIn(category);

    if (models.empty() && category == GearCategory::Cabinet)
    {
        ImGui::Spacing();
        ImGui::TextWrapped("Nenhum cabinet encontrado. Clique em \"Importar IR...\" "
                           "(ou arraste um .wav para a janela), ou coloque IRs em "
                           "irs/<gabinete>/<microfone>.wav e clique em \"Reler irs/\".");
    }

    std::vector<std::string> groups;
    for (const GearModel* model : models)
    {
        const std::string group = category == GearCategory::Cabinet ? model->name : model->character;
        if (std::find(groups.begin(), groups.end(), group) == groups.end())
            groups.push_back(group);
    }

    for (std::size_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex)
    {
        const ImGuiTreeNodeFlags flags = defaultOpen && groupIndex == 0
            ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;
        if (!ImGui::CollapsingHeader(groups[groupIndex].c_str(), flags))
            continue;

        ImGui::Indent();
        for (const GearModel* model : models)
        {
            const std::string group = category == GearCategory::Cabinet ? model->name : model->character;
            if (group != groups[groupIndex])
                continue;

            ImGui::PushID(model->id.c_str());
            const ImVec4 swatch = ImGui::ColorConvertU32ToFloat4(
                colorForModuleName(model->name.c_str(), false));
            ImGui::ColorButton("##swatch", swatch, ImGuiColorEditFlags_NoTooltip, ImVec2(16.0f, 16.0f));
            ImGui::SameLine();

            const bool isCabinet = model->category == GearCategory::Cabinet;
            const std::string itemLabel = isCabinet ? model->microphone : model->name;
            const bool inChain = std::any_of(m_chainItems.begin(), m_chainItems.end(),
                [&](const ChainItem& item) { return item.gearId == model->id; });
            const float deleteWidth = isCabinet
                ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0.0f;

            ImGui::Selectable(itemLabel.c_str(), inChain, ImGuiSelectableFlags_AllowDoubleClick,
                              ImVec2(ImGui::GetContentRegionAvail().x - deleteWidth, 0.0f));

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                insertGearAt(model->id, m_chainItems.size());

            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                ImGui::SetDragDropPayload(kGearDragPayload, model->id.c_str(), model->id.size() + 1);
                ImGui::TextUnformatted(model->name.c_str());
                ImGui::TextDisabled("solte entre dois itens da cadeia");
                ImGui::EndDragDropSource();
            }

            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s\n%s\nArraste para inserir; duplo clique adiciona no final.",
                                  model->character.c_str(), model->description.c_str());

            if (isCabinet)
            {
                ImGui::SameLine();

                if (ImGui::SmallButton("x"))
                    m_irPendingDelete = model->id;

                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("excluir esta IR");
            }

            ImGui::PopID();
        }
        ImGui::Unindent();
    }

    // O popup é aberto aqui fora, no mesmo nível de ID do BeginPopupModal
    // abaixo — de dentro do PushID da linha, o ImGui não o acharia.
    if (!m_irPendingDelete.empty() && !ImGui::IsPopupOpen("Excluir IR"))
        ImGui::OpenPopup("Excluir IR");

    if (ImGui::BeginPopupModal("Excluir IR", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        const GearModel* doomed = m_library.find(m_irPendingDelete);

        if (doomed != nullptr)
        {
            ImGui::Text("Excluir \"%s\" (%s)?", doomed->microphone.c_str(), doomed->name.c_str());
            ImGui::TextDisabled("O arquivo .wav sera apagado do disco.");
        }

        ImGui::Spacing();

        if (recordButton("Excluir", ImVec2(110.0f, 0.0f)))
        {
            deleteImpulseResponse(m_irPendingDelete);
            m_irPendingDelete.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancelar", ImVec2(110.0f, 0.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            m_irPendingDelete.clear();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    if (category == GearCategory::Cabinet)
    {
        if (ImGui::Button("Importar IR..."))
            openImpulseResponseDialog();

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("escolhe um .wav de IR (ou arraste o arquivo para a janela)");

        if (ImGui::Button("Reler irs/"))
        {
            const std::size_t found = m_library.scanImpulseResponses(m_irsDirectory);
            m_rigMessage = std::to_string(found) + " cabinet(s) em " + m_irsDirectory;
        }

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("procura cabinets de novo em irs/");
    }
    else if (category == GearCategory::Amp)
    {
        if (ImGui::Button("Reler models/"))
        {
            const std::size_t found = m_library.scanNamModels("models");
            m_rigMessage = std::to_string(found) + " modelo(s) NAM em models/";
        }
    }

    ImGui::PopID();
}

void DesktopUI::drawRigStrip(bool showHeader)
{
    if (showHeader)
        drawSectionHeader("Cadeia atual");

    if (m_chainItems.empty())
        ImGui::TextDisabled("cadeia vazia - arraste qualquer equipamento para a linha");

    std::size_t moveFrom = kNoSelection;
    std::size_t moveTo = kNoSelection;
    std::size_t removeAt = kNoSelection;

    for (std::size_t i = 0; i < m_chainItems.size(); ++i)
    {
        const ChainItem& item = m_chainItems[i];
        const GearModel* model = item.gearId.empty() ? nullptr : m_library.find(item.gearId);
        const std::string name = model != nullptr
            ? model->name
            : (item.firstModule < m_engine.chain().size()
                   ? m_engine.chain().moduleAt(item.firstModule).name() : "Modulo");

        ImGui::PushID(static_cast<int>(i));
        ImGui::TextDisabled("%02d", static_cast<int>(i + 1));
        ImGui::SameLine();
        ImGui::TextUnformatted(name.c_str());

        const float controlsWidth = 3.0f * ImGui::GetFrameHeight()
                                  + 2.0f * ImGui::GetStyle().ItemSpacing.x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - controlsWidth));

        ImGui::BeginDisabled(i == 0);
        if (ImGui::SmallButton("<"))
        {
            moveFrom = i;
            moveTo = i - 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::BeginDisabled(i + 1 >= m_chainItems.size());
        if (ImGui::SmallButton(">"))
        {
            moveFrom = i;
            moveTo = i + 2;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();

        if (ImGui::SmallButton("x"))
            removeAt = i;
        ImGui::PopID();
    }

    if (removeAt != kNoSelection)
        removeChainItem(removeAt);
    else if (moveFrom != kNoSelection)
        moveChainItem(moveFrom, moveTo);

    if (!m_rigMessage.empty())
    {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", m_rigMessage.c_str());
    }
}

bool DesktopUI::flatIndexFor(std::size_t moduleIndex, const std::string& parameterId,
                             std::size_t& parameterIndex, std::size_t& flatIndex) const
{
    const ModuleChain& chain = m_engine.chain();
    if (moduleIndex >= chain.size())
        return false;

    const AudioModule& module = chain.moduleAt(moduleIndex);
    for (std::size_t p = 0; p < module.parameterCount(); ++p)
    {
        if (module.parameterAt(p).id() == parameterId)
        {
            parameterIndex = p;
            flatIndex = firstFlatIndexForModule(moduleIndex) + p;
            return true;
        }
    }
    return false;
}

void DesktopUI::drawGearPanel(std::size_t segmentIndex, const GearModel& model)
{
    const ChainItem& segment = m_chainItems[segmentIndex];
    const ModuleChain& chain = m_engine.chain();

    const bool isAmp = model.category == GearCategory::Amp;
    const bool bypassed = chain.isBypassed(segment.firstModule);
    std::size_t count = model.controls.size();
    // Sem mic B, o cabinet mostra só o Mix, que vem primeiro: os controles
    // do segundo microfone não fariam nada.
    if (model.category == GearCategory::Cabinet && segment.firstModule < chain.size())
    {
        const auto* cabinet = dynamic_cast<const Cabinet*>(&chain.moduleAt(segment.firstModule));
        if (cabinet == nullptr || !cabinet->hasSecondMicrophone())
            count = std::min<std::size_t>(count, 1);
    }

    // Amplis com muitos controles (Ironheart) quebram em várias fileiras.
    // Pedal: grade de 2 colunas, como drawPedal().
    const int columns = isAmp ? static_cast<int>(std::min<std::size_t>(8, count)) : (count <= 1 ? 1 : 2);
    const int rows = static_cast<int>((count + static_cast<std::size_t>(columns) - 1) / static_cast<std::size_t>(columns));
    const float knobRadius = isAmp ? kAmpKnobRadius : kPedalKnobRadius;
    const float cellWidth = isAmp ? kAmpKnobCellWidth : kPedalWidth / static_cast<float>(columns);

    const float headerHeight = isAmp ? 52.0f : (model.microphone.empty() ? kPedalHeaderHeight : kPedalHeaderHeight + 24.0f);
    const float width = gearPanelWidth(model);
    const float knobsHeight = static_cast<float>(rows) * (kPedalKnobRowHeight + (isAmp ? 8.0f : 0.0f));
    const float footerHeight = isAmp ? 44.0f : kPedalFootswitchAreaHeight;
    const float height = headerHeight + knobsHeight + footerHeight;

    // Os botões (Reset e, no modo desenvolvedor, "+") ficam embaixo do
    // corpo, como na skin com imagens — no pedal não cabem ao lado do
    // footswitch.
    const float buttonsHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("gear", ImVec2(width, height + buttonsHeight), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 bodyMax(origin.x + width, origin.y + height);
    const ImU32 borderColor = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.65f));

    // Onde ficam os knobs: no ampli, uma placa dourada sobre o corpo
    // preto (o "tolex"); no pedal, o próprio corpo colorido.
    const ImVec2 plateMin(origin.x + kPedalPadding * 0.5f, origin.y + headerHeight - 6.0f);
    const ImVec2 plateMax(bodyMax.x - kPedalPadding * 0.5f, origin.y + headerHeight + knobsHeight);

    if (isAmp)
    {
        const float dim = bypassed ? 0.45f : 1.0f;
        drawList->AddRectFilled(origin, bodyMax, ImGui::GetColorU32(kCharcoal), 10.0f);
        drawList->AddRectFilled(plateMin, plateMax,
                                ImGui::GetColorU32(ImVec4(kVintageGold.x * dim, kVintageGold.y * dim,
                                                          kVintageGold.z * dim, 1.0f)), 4.0f);
        drawList->AddRect(plateMin, plateMax, borderColor, 4.0f, 0, 1.5f);
    }
    else
    {
        drawList->AddRectFilled(origin, bodyMax, colorForModuleName(model.name.c_str(), bypassed), 10.0f);
    }
    drawList->AddRect(origin, bodyMax, borderColor, 10.0f, 0, 2.0f);

    // O nome serigrafado no topo — maior no ampli, como o logo na grade. O
    // cabinet mostra o microfone embaixo, que é o que diferencia duas IRs
    // do mesmo gabinete.
    if (m_brandFont != nullptr)
        ImGui::PushFont(m_brandFont, isAmp ? 22.0f : 15.0f);
    else
        ImGui::SetWindowFontScale(isAmp ? 1.45f : 1.0f);
    const ImVec2 nameSize = ImGui::CalcTextSize(model.name.c_str());
    ImGui::SetCursorScreenPos(ImVec2(origin.x + (width - nameSize.x) * 0.5f,
                                     origin.y + (isAmp ? 14.0f : 10.0f)));
    ImGui::TextUnformatted(model.name.c_str());
    if (m_brandFont != nullptr)
        ImGui::PopFont();
    else
        ImGui::SetWindowFontScale(1.0f);

    if (!model.microphone.empty())
    {
        const ImVec2 micSize = ImGui::CalcTextSize(model.microphone.c_str());
        ImGui::SetCursorScreenPos(ImVec2(origin.x + (width - micSize.x) * 0.5f, origin.y + kPedalHeaderHeight));
        ImGui::TextDisabled("%s", model.microphone.c_str());
    }

    // Reset (valores de fábrica do equipamento) e, só no modo
    // desenvolvedor, o "+" que abre os módulos da receita.
    ImGui::SetCursorScreenPos(ImVec2(origin.x, bodyMax.y + ImGui::GetStyle().ItemSpacing.y));
    if (ImGui::SmallButton("Reset"))
        resetGearToRecipe(segmentIndex, model);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("voltar aos valores do equipamento");

    if (m_developerMode)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("+"))
            m_expandedSegments.insert(segmentIndex);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("ver os modulos por dentro");
    }

    // Texto escuro sobre a placa dourada do ampli.
    if (isAmp)
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.08f, 0.05f, 1.0f));

    const float gridLeft = isAmp ? origin.x + kPedalPadding : origin.x;

    for (std::size_t c = 0; c < count; ++c)
    {
        const GearControl& control = model.controls[c];
        const std::size_t moduleIndex = segment.firstModule + control.moduleOffset;

        std::size_t parameterIndex = 0, flatIndex = 0;
        if (!flatIndexFor(moduleIndex, control.parameterId, parameterIndex, flatIndex))
            continue;

        const int column = static_cast<int>(c) % columns;
        const int row = static_cast<int>(c) / columns;
        const float cellCenterX = gridLeft + cellWidth * (static_cast<float>(column) + 0.5f);
        const float cellTop = origin.y + headerHeight + static_cast<float>(row) * kPedalKnobRowHeight;

        ImGui::PushID(static_cast<int>(c));

        // Um rótulo mais largo que a coluna ("Sensitivity" num pedal de
        // duas colunas) encolhe até caber, em vez de invadir o vizinho.
        const float fullLabelWidth = ImGui::CalcTextSize(control.label.c_str()).x;
        const float labelScale = std::min(1.0f, (cellWidth - 6.0f) / std::max(fullLabelWidth, 1.0f));
        ImGui::SetWindowFontScale(labelScale);
        const ImVec2 labelSize = ImGui::CalcTextSize(control.label.c_str());
        ImGui::SetCursorScreenPos(ImVec2(cellCenterX - labelSize.x * 0.5f, cellTop));
        ImGui::TextUnformatted(control.label.c_str());
        ImGui::SetWindowFontScale(1.0f);

        const float knobTop = cellTop + ImGui::GetTextLineHeight() + 4.0f;
        float value = std::clamp(m_targets[flatIndex], control.minValue, control.maxValue);
        bool changed = false;
        if (!control.choices.empty())
        {
            const auto position = static_cast<std::size_t>(std::clamp(
                static_cast<int>(std::round(value)), 0, static_cast<int>(control.choices.size()) - 1));
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - 35.0f, knobTop));
            if (ImGui::Button(control.choices[position].c_str(), ImVec2(70.0f, knobRadius * 2.0f)))
            {
                value = static_cast<float>((position + 1) % control.choices.size());
                changed = true;
            }
        }
        else if (isTreadle(model, control))
        {
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - 14.0f, knobTop));
            changed = ImGui::VSliderFloat("##treadle", ImVec2(28.0f, knobRadius * 2.0f),
                                          &value, control.minValue, control.maxValue, "");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(model.id == "stomp.chrome-wah" ? "Pedal: calcanhar grave, ponta aguda"
                                                                 : "Prancha: velocidade do efeito");
        }
        else if (model.id == "stomp.rotovibe" && control.parameterId == "mode")
        {
            const char* mode = value >= 0.5f ? "Vibrato" : "Chorus";
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - 35.0f, knobTop));
            if (ImGui::Button(mode, ImVec2(70.0f, knobRadius * 2.0f)))
            {
                value = value >= 0.5f ? 0.0f : 1.0f;
                changed = true;
            }
        }
        else if (control.parameterId == "invert")
        {
            // Inversão de polaridade: útil para comparar dois amps/cabs.
            const char* phase = value >= 0.5f ? "Ø 180°" : "Ø 0°";
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - 35.0f, knobTop));
            if (ImGui::Button(phase, ImVec2(70.0f, knobRadius * 2.0f)))
            {
                value = value >= 0.5f ? 0.0f : 1.0f;
                changed = true;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Inverte a polaridade deste caminho. Compare com o outro amp em mono para ouvir cancelamentos.");
        }
        else if (control.parameterId == "pan" && model.category == GearCategory::Routing)
        {
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - 42.0f, knobTop + knobRadius * 0.5f));
            ImGui::SetNextItemWidth(84.0f);
            changed = ImGui::SliderFloat("##pan", &value, -1.0f, 1.0f, "", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Posiciona este amp e cabinet no estéreo: esquerda, centro ou direita.");
        }
        else
        {
            ImGui::SetCursorScreenPos(ImVec2(cellCenterX - knobRadius, knobTop));
            changed = knob("##knob", &value, control.minValue, control.maxValue, knobRadius);
        }
        if (changed)
        {
            requestParameter(moduleIndex, parameterIndex, flatIndex, value);
        }

        // Escala de 0 a 10, como a serigrafia de um ampli de verdade — o
        // valor interno (drive 2.8, ganho 0.2...) não diz nada a quem toca.
        char scale[16];
        if (!control.choices.empty())
            std::snprintf(scale, sizeof(scale), "%s", value >= 0.5f ? "1" : "0");
        else if (model.id == "stomp.rotovibe" && control.parameterId == "mode")
            std::snprintf(scale, sizeof(scale), "%s", value >= 0.5f ? "Vib" : "Cho");
        else if (control.parameterId == "invert")
            std::snprintf(scale, sizeof(scale), "%s", value >= 0.5f ? "180" : "0");
        else if (control.parameterId == "pan" && model.category == GearCategory::Routing)
        {
            if (std::fabs(value) < 0.01f)
                std::snprintf(scale, sizeof(scale), "C");
            else
                std::snprintf(scale, sizeof(scale), "%c %.0f", value < 0.0f ? 'L' : 'R',
                              static_cast<double>(std::fabs(value) * 100.0f));
        }
        else if (model.id == "stomp.rotovibe" && control.parameterId == "position")
        {
            std::size_t voiceParameter = 0, voiceIndex = 0;
            const bool measured = flatIndexFor(moduleIndex, "voice", voiceParameter, voiceIndex) && m_targets[voiceIndex] >= 0.5f;
            std::snprintf(scale, sizeof(scale), "%.1f Hz", Rotovibe::rateForPosition(value, measured ? 1 : 0));
        }
        else if (model.id == "stomp.chrome-wah" && control.parameterId == "position")
        {
            // A chave Baixo desce a varredura uma oitava.
            std::size_t rangeParameter = 0, rangeIndex = 0;
            const float range = flatIndexFor(moduleIndex, "range", rangeParameter, rangeIndex) ? m_targets[rangeIndex] : 0.0f;
            std::size_t voiceParameter = 0, voiceIndex = 0;
            const bool measured = flatIndexFor(moduleIndex, "voice", voiceParameter, voiceIndex) && m_targets[voiceIndex] >= 0.5f;
            std::snprintf(scale, sizeof(scale), "%.0f Hz", static_cast<double>(Wah::centerFrequency(value, range, measured ? 1 : 0)));
        }
        else if (model.id == "stomp.gate" && control.parameterId == "release")
            std::snprintf(scale, sizeof(scale), "%.0f ms", static_cast<double>(value) * 1000.0);
        else
            std::snprintf(scale, sizeof(scale), "%.1f",
                          static_cast<double>(10.0f * (value - control.minValue) / (control.maxValue - control.minValue)));
        const ImVec2 scaleSize = ImGui::CalcTextSize(scale);
        ImGui::SetCursorScreenPos(ImVec2(cellCenterX - scaleSize.x * 0.5f, knobTop + knobRadius * 2.0f + 4.0f));
        ImGui::TextUnformatted(scale);

        ImGui::PopID();
    }

    if (isAmp)
        ImGui::PopStyleColor();

    // Liga/desliga o equipamento inteiro: todos os módulos da receita
    // juntos, senão o "pedal" ficaria meio ligado.
    bool toggle = false;
    if (isAmp)
    {
        ImGui::SetCursorScreenPos(ImVec2(bodyMax.x - 74.0f, bodyMax.y - 36.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, bypassed ? ImVec4(0.26f, 0.25f, 0.23f, 1.0f)
                                                        : ImVec4(0.75f, 0.12f, 0.08f, 1.0f));
        toggle = ImGui::Button(bypassed ? "OFF" : "ON", ImVec2(60.0f, 0.0f));
        ImGui::PopStyleColor();

        ImGui::SetCursorScreenPos(ImVec2(origin.x + kPedalPadding, bodyMax.y - 32.0f));
        ImGui::TextDisabled("%s", model.character.c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", model.description.c_str());
    }
    else
    {
        toggle = footswitch(ImVec2(origin.x + width * 0.5f, bodyMax.y - kPedalPadding - kFootswitchRadius), bypassed);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();

    if (toggle)
        toggleGearBypass(segmentIndex);
}

void DesktopUI::drawIronheartPanel(std::size_t segmentIndex, const GearModel& model)
{
    // Hallmark · pre-emit critique: P5 H5 E4 S5 R5 V4.
    // Painel focado no canal ativo, com master e extras no mesmo lugar.
    // A paleta, os knobs e os comandos de audio sao os existentes.
    namespace panel = ironheart_panel;
    const ChainItem& segment = m_chainItems[segmentIndex];
    const bool hasPreamp = model.id != "rack.ironheart-master";
    const bool hasMaster = model.id != "amp.ironheart-preamp";
    const bool bypassed = m_engine.chain().isBypassed(segment.firstModule);
    const auto read = [&](std::size_t offset, const char* id, float fallback = 0.0f) {
        std::size_t parameter = 0, flat = 0;
        if (!hasPreamp) offset = 0; // master avulso possui somente um modulo
        return flatIndexFor(segment.firstModule + offset, id, parameter, flat) ? m_targets[flat] : fallback;
    };
    const auto write = [&](std::size_t offset, const char* id, float value) {
        std::size_t parameter = 0, flat = 0;
        if (!hasPreamp) offset = 0;
        if (flatIndexFor(segment.firstModule + offset, id, parameter, flat))
        {
            requestParameter(segment.firstModule + offset, parameter, flat, value);
        }
    };
    const auto tooltip = [](const char* text) {
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused())
            ImGui::SetTooltip("%s", text);
    };
    auto selected = panel::channel(read(0, "lead"), read(0, "clean"));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 12));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kSurfaceRaised);
    ImGui::BeginChild("ironheart", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    const float panelWidth = ImGui::GetContentRegionAvail().x;
    const bool inlineChannels = hasPreamp && panelWidth >= 460.0f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(model.name.c_str());
    if (inlineChannels) ImGui::SameLine(0, 24); else ImGui::Spacing();
    // Tres escolhas visiveis substituem a combinacao de duas chaves.
    if (hasPreamp) for (const auto item : {panel::Channel::Clean, panel::Channel::Rhythm, panel::Channel::Lead})
    {
        if (item != panel::Channel::Clean) ImGui::SameLine();
        const char* label = item == panel::Channel::Clean ? "Clean" : item == panel::Channel::Rhythm ? "Rhythm" : "Lead";
        if (ImGui::RadioButton(label, selected == item))
        {
            const auto values = panel::select(item, read(0, "clean"));
            // Ajustar Clean primeiro evita passar pelo canal errado ao
            // sair de Lead. Os mesmos IDs continuam salvos nos presets.
            write(0, "clean", values.clean); write(0, "lead", values.lead);
            selected = item;
        }
        tooltip(item == panel::Channel::Clean ? "Clean usa seu Volume e compartilha o EQ com Rhythm."
            : item == panel::Channel::Rhythm ? "Rhythm: ganho e volume proprios, EQ compartilhado com Clean."
                                             : "Lead: ganho, volume e EQ independentes.");
    }
    if (!hasPreamp || panelWidth >= (inlineChannels ? 600.0f : 380.0f))
        ImGui::SameLine(0, 20);
    bool active = !bypassed;
    if (ImGui::Checkbox("Ativo", &active)) toggleGearBypass(segmentIndex);
    tooltip("Ativa ou contorna todas as secoes deste equipamento juntas.");
    if (hasMaster && (read(1, "power") < .5f || read(1, "play") < .5f))
    {
        ImGui::TextDisabled("Potencia em standby ou desligada.");
        if (ImGui::Button("Ligar e tocar")) { write(1, "power", 1); write(1, "play", 1); }
    }
    ImGui::Spacing();

    const auto drawKnobs = [&](const char* tableId, std::span<const panel::Control> controls) {
        const int visible = static_cast<int>(std::count_if(controls.begin(), controls.end(), [&](const auto& control) {
            return control.moduleOffset == 0 ? hasPreamp : hasMaster;
        }));
        if (visible == 0) return;
        const int columns = std::clamp(static_cast<int>(ImGui::GetContentRegionAvail().x / kAmpKnobCellWidth),
                                       1, visible);
        if (ImGui::BeginTable(tableId, columns, ImGuiTableFlags_SizingStretchSame))
        {
            for (const auto& control : controls)
            {
                if (control.moduleOffset != 0 && !hasMaster) continue;
                if (control.moduleOffset == 0 && !hasPreamp) continue;
                ImGui::TableNextColumn();
                ImGui::PushID(control.id);
                ImGui::BeginGroup();
                const float left = ImGui::GetCursorPosX(), width = ImGui::GetContentRegionAvail().x;
                const auto centered = [&](float size) { ImGui::SetCursorPosX(left + std::max(0.0f, (width - size) * .5f)); };
                centered(ImGui::CalcTextSize(control.label).x);
                ImGui::TextUnformatted(control.label);
                float value = read(control.moduleOffset, control.id);
                const bool disabled = (std::string_view(control.id) == "reverb" && read(1, "reverbEnabled") < .5f)
                    || (std::string_view(control.id) == "boost" && read(0, "boostEnabled") < .5f);
                ImGui::BeginDisabled(disabled);
                centered(2 * kAmpKnobRadius);
                if (knob("##knob", &value, 0, 1, kAmpKnobRadius)) write(control.moduleOffset, control.id, value);
                ImGui::EndDisabled();
                tooltip(control.help);
                centered(56);
                ImGui::SetNextItemWidth(56);
                // Valor editavel tambem por teclado; escala do musico 0–10.
                float displayed = value * 10;
                ImGui::BeginDisabled(disabled);
                if (ImGui::DragFloat("##value", &displayed, .05f, 0, 10, "%.1f", ImGuiSliderFlags_AlwaysClamp))
                    write(control.moduleOffset, control.id, displayed / 10);
                ImGui::EndDisabled();
                tooltip(control.help);
                ImGui::Spacing();
                ImGui::EndGroup();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    };
    if (hasPreamp)
    {
        ImGui::Separator();
        drawKnobs("channel", panel::controls(selected));
    }

    const auto toggle = [&](std::size_t offset, const char* id, const char* label, const char* help) {
        bool enabled = read(offset, id) >= .5f;
        ImGui::PushID(id);
        if (ImGui::Checkbox(label, &enabled)) write(offset, id, enabled ? 1 : 0);
        tooltip(help);
        ImGui::PopID();
    };
    if (hasMaster)
    {
        ImGui::SeparatorText("Saida e ambiente");
        const int columns = ImGui::GetContentRegionAvail().x >= 340.0f ? 2 : 1;
        if (ImGui::BeginTable("master", columns, ImGuiTableFlags_SizingStretchSame))
        {
            for (const auto& control : panel::masterControls)
            {
                ImGui::TableNextColumn();
                ImGui::PushID(control.id);
                const bool reverb = std::string_view(control.id) == "reverb";
                if (reverb) toggle(1, "reverbEnabled", "Reverb", "Liga o ambiente sem alterar o ajuste do nivel.");
                else { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Saida (Watts)"); }
                float displayed = read(1, control.id) * 10;
                ImGui::BeginDisabled(reverb && read(1, "reverbEnabled") < .5f);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::SliderFloat("##level", &displayed, 0, 10, "%.1f", ImGuiSliderFlags_AlwaysClamp))
                    write(1, control.id, displayed / 10);
                ImGui::EndDisabled();
                tooltip(control.help);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Mais ajustes"))
    {
        if (hasPreamp) toggle(0, "boostEnabled", "Boost ligado", "Empurra a entrada antes da saturacao; atua em todos os canais.");
        drawKnobs("advanced", panel::advancedKnobs);
        if (hasPreamp)
        {
            ImGui::TextDisabled("Variacoes do EQ deste canal");
            for (const auto& control : panel::pulls(selected)) toggle(0, control.id, control.label, control.help);
        }
        if (hasMaster)
        {
            ImGui::Spacing();
            toggle(1, "power", "Power", "Alimentacao da potencia; desligar silencia o amp.");
            toggle(1, "play", "Play", "Desligar coloca a potencia em standby.");
        }
        ImGui::Spacing();
        if (ImGui::Button("Restaurar amp")) resetGearToRecipe(segmentIndex, model);
        tooltip("Volta todos os canais e o master aos valores iniciais do equipamento.");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void DesktopUI::resetGearToRecipe(std::size_t segmentIndex, const GearModel& model)
{
    // A receita define os alvos. resetModule() só descarta memória do DSP.
    const ChainItem& segment = m_chainItems[segmentIndex];
    std::vector<Command> commands;
    for (std::size_t m = 0; m < model.modules.size(); ++m)
    {
        for (const auto& [id, value] : model.modules[m].parameters)
        {
            std::size_t parameterIndex = 0, flatIndex = 0;
            if (!flatIndexFor(segment.firstModule + m, id, parameterIndex, flatIndex))
            {
                reportCommand(false);
                return;
            }
            commands.push_back({Command::Type::SetParameter, segment.firstModule + m, parameterIndex, value});
        }
    }
    // captureTargets() reflete a receita assim que o áudio consumir o lote.
    reportCommand(m_engine.chain().pushParameterBatch(commands));
}

void DesktopUI::toggleGearBypass(std::size_t segmentIndex)
{
    // Todos os módulos da receita juntos, senão o "pedal" ficaria meio
    // ligado.
    const ChainItem& segment = m_chainItems[segmentIndex];
    reportCommand(m_engine.toggleBypass(segment.firstModule, segment.moduleCount));
}

void DesktopUI::toggleGroup(std::size_t group)
{
    const unsigned mask = pedal_groups::bit(group);
    const ModuleChain& chain = m_engine.chain();

    std::vector<std::size_t> members;
    std::vector<bool> active;
    for (std::size_t i = 0; i < m_chainItems.size(); ++i)
    {
        if ((m_chainItems[i].groups & mask) == 0 || m_chainItems[i].firstModule >= chain.size())
            continue;
        members.push_back(i);
        active.push_back(!chain.isBypassed(m_chainItems[i].firstModule));
    }

    // Só os que estão no estado errado trocam: toggleGearBypass() inverte,
    // então chamá-lo num pedal que já está como o grupo quer o desfaria.
    const bool turnOn = pedal_groups::shouldTurnOn(active);
    for (std::size_t k = 0; k < members.size(); ++k)
    {
        if (active[k] != turnOn)
            toggleGearBypass(members[k]);
    }
}

void DesktopUI::handleGroupKeys()
{
    // Digitando o nome de um preset, "1" é texto, não footswitch.
    if (ImGui::GetIO().WantTextInput)
        return;

    if (m_capturingGroupKey != kNoGroupCapture)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            m_capturingGroupKey = kNoGroupCapture;
            return;
        }
        for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k)
        {
            const ImGuiKey key = static_cast<ImGuiKey>(k);
            if (!isAssignableKey(key) || !ImGui::IsKeyPressed(key, false))
                continue;

            // Uma tecla aciona um grupo só: quem já a usava fica sem.
            const std::string name = ImGui::GetKeyName(key);
            for (std::string& other : m_groupKeys)
            {
                if (other == name)
                    other.clear();
            }
            m_groupKeys[m_capturingGroupKey] = name;
            m_capturingGroupKey = kNoGroupCapture;
            return;
        }
        return;
    }

    // Ctrl/Alt + tecla fica livre para atalhos futuros.
    if (ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyAlt)
        return;

    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        const ImGuiKey key = keyFromName(m_groupKeys[g]);
        if (key != ImGuiKey_None && ImGui::IsKeyPressed(key, false))
            toggleGroup(g);
    }
}

void DesktopUI::drawGroupMembership(std::size_t itemIndex)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Grupos");
    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        const unsigned mask = pedal_groups::bit(g);
        bool member = (m_chainItems[itemIndex].groups & mask) != 0;
        const char label[] = {pedal_groups::kLetters[g], '\0'};

        ImGui::SameLine();
        ImGui::PushID(static_cast<int>(g));
        if (ImGui::Checkbox(label, &member))
            m_chainItems[itemIndex].groups ^= mask;
        ImGui::PopID();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Liga e desliga este equipamento junto com o Grupo %c.", pedal_groups::kLetters[g]);
    }
}

void DesktopUI::drawGroupControls()
{
    // Mora na linha de título da signal chain, que tinha a largura toda
    // livre: uma faixa própria custava 54px de altura do editor.
    const ModuleChain& chain = m_engine.chain();

    // Botões baixos: a linha de título não pode roubar altura das miniaturas.
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 1.0f));
    ImGui::TextDisabled("Grupos");

    for (std::size_t g = 0; g < pedal_groups::kCount; ++g)
    {
        // Estado do grupo pelo mesmo critério do clique: aceso só com
        // todos os membros ligados; meio aceso quando misturado.
        std::size_t members = 0, on = 0;
        for (const ChainItem& item : m_chainItems)
        {
            if ((item.groups & pedal_groups::bit(g)) == 0 || item.firstModule >= chain.size())
                continue;
            ++members;
            if (!chain.isBypassed(item.firstModule))
                ++on;
        }

        ImGui::SameLine(0.0f, g == 0 ? 10.0f : 18.0f);
        ImGui::PushID(static_cast<int>(g));

        // O LED: apagado, meio aceso (misturado) ou aceso.
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float lineHeight = ImGui::GetFrameHeight();
        const ImVec2 ledCenter(cursor.x + 6.0f, cursor.y + lineHeight * 0.5f);
        const ImVec4 ledColor = members == 0 ? ImVec4(0.25f, 0.25f, 0.25f, 1.0f)
                                : on == members ? ImVec4(0.95f, 0.22f, 0.18f, 1.0f)
                                : on > 0       ? ImVec4(0.55f, 0.20f, 0.16f, 1.0f)
                                               : ImVec4(0.30f, 0.12f, 0.10f, 1.0f);
        ImGui::GetWindowDrawList()->AddCircleFilled(ledCenter, 5.0f, ImGui::GetColorU32(ledColor), 16);
        ImGui::Dummy(ImVec2(14.0f, lineHeight));
        ImGui::SameLine(0.0f, 4.0f);

        const char label[2] = {pedal_groups::kLetters[g], '\0'};
        ImGui::BeginDisabled(members == 0);
        if (ImGui::Button(label, ImVec2(ImGui::GetFrameHeight() * 1.3f, 0.0f)))
            toggleGroup(g);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(members == 0
                                  ? "Grupo %c vazio: marque as caixinhas A/B/C no editor do equipamento."
                                  : "Liga/desliga todos os equipamentos do Grupo %c.",
                              pedal_groups::kLetters[g]);

        // A tecla: clicar arma a captura, e a próxima tecla vira a do grupo.
        ImGui::SameLine(0.0f, 4.0f);
        const bool capturing = m_capturingGroupKey == g;
        const std::string keyLabel = capturing ? std::string("tecla?")
                                     : m_groupKeys[g].empty() ? std::string("--")
                                                              : m_groupKeys[g];
        if (ImGui::SmallButton(keyLabel.c_str()))
            m_capturingGroupKey = capturing ? kNoGroupCapture : g;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
            ImGui::SetTooltip("Clique e aperte a tecla que liga e desliga o Grupo %c. Esc cancela.",
                              pedal_groups::kLetters[g]);

        ImGui::PopID();
    }
    ImGui::PopStyleVar();
}

SDL_Texture* DesktopUI::loadTexture(const std::string& path, float& width, float& height) const
{
    int imageWidth = 0, imageHeight = 0, channels = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &imageWidth, &imageHeight, &channels, 4);
    if (pixels == nullptr)
        return nullptr;

    SDL_Texture* texture = nullptr;
    if (SDL_Surface* surface = SDL_CreateSurfaceFrom(imageWidth, imageHeight, SDL_PIXELFORMAT_RGBA32,
                                                     pixels, imageWidth * 4))
    {
        texture = SDL_CreateTextureFromSurface(m_renderer, surface);
        SDL_DestroySurface(surface);
    }
    stbi_image_free(pixels);

    if (texture != nullptr)
    {
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
        width = static_cast<float>(imageWidth);
        height = static_cast<float>(imageHeight);
    }
    return texture;
}

const DesktopUI::GearTextures* DesktopUI::gearTextures(const GearSkin& skin)
{
    // Carrega na primeira vez que o equipamento aparece e guarda inclusive
    // a falta de imagem, para não tentar ler o disco de novo a cada quadro.
    auto found = m_gearTextures.find(skin.gearId);
    if (found == m_gearTextures.end())
    {
        const std::string directory = std::string(kGearAssetsDir) + "/" + skin.gearId + "/";
        GearTextures textures;
        float knobWidth = 0.0f, knobHeight = 0.0f;
        textures.body = loadTexture(directory + "body.png", textures.bodyWidth, textures.bodyHeight);
        textures.knob = loadTexture(directory + "knob.png", knobWidth, knobHeight);
        found = m_gearTextures.emplace(skin.gearId, textures).first;
    }

    const GearTextures& textures = found->second;
    return textures.body != nullptr && textures.knob != nullptr ? &textures : nullptr;
}

void DesktopUI::drawSkinnedGear(std::size_t segmentIndex, const GearModel& model, const GearSkin& skin,
                                const GearTextures& textures)
{
    const ChainItem& segment = m_chainItems[segmentIndex];
    const bool bypassed = m_engine.chain().isBypassed(segment.firstModule);

    const float width = skin.displayWidth;
    const float height = width * textures.bodyHeight / textures.bodyWidth;
    const float buttonsHeight = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::BeginChild("gear", ImVec2(width, height + buttonsHeight), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    auto at = [&](GearSkin::Spot spot) {
        return ImVec2(origin.x + spot.x * width, origin.y + spot.y * height);
    };

    drawList->AddImage(textureRef(textures.body), origin, ImVec2(origin.x + width, origin.y + height));

    const float ledRadius = skin.ledDiameter * width * 0.5f;
    auto drawLed = [&](GearSkin::Spot spot, bool lit) {
        SDL_Texture* texture = lit ? m_ledOnTexture : m_ledOffTexture;
        if (texture == nullptr)
            return;
        const ImVec2 center = at(spot);
        drawList->AddImage(textureRef(texture), ImVec2(center.x - ledRadius, center.y - ledRadius),
                           ImVec2(center.x + ledRadius, center.y + ledRadius));
    };
    drawLed(skin.statusLed, !bypassed);
    for (const GearSkin::Spot& spot : skin.unlitLeds)
        drawLed(spot, false);

    const float knobRadius = skin.knobDiameter * width * 0.5f;
    for (std::size_t c = 0; c < model.controls.size(); ++c)
    {
        const GearControl& control = model.controls[c];
        const GearSkin::Knob* skinKnob = nullptr;
        for (const GearSkin::Knob& candidate : skin.knobs)
        {
            if (control.parameterId == candidate.parameterId)
                skinKnob = &candidate;
        }
        if (skinKnob == nullptr)
            continue;

        const std::size_t moduleIndex = segment.firstModule + control.moduleOffset;
        std::size_t parameterIndex = 0, flatIndex = 0;
        if (!flatIndexFor(moduleIndex, control.parameterId, parameterIndex, flatIndex))
            continue;

        ImGui::PushID(static_cast<int>(c));
        const ImVec2 center = at(skinKnob->center);
        ImGui::SetCursorScreenPos(ImVec2(center.x - knobRadius, center.y - knobRadius));

        float value = std::clamp(m_targets[flatIndex], control.minValue, control.maxValue);
        if (knob("##knob", &value, control.minValue, control.maxValue, knobRadius, textures.knob))
        {
            requestParameter(moduleIndex, parameterIndex, flatIndex, value);
        }

        // Gate usa unidades reais: release em ms, threshold em dBFS.
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        {
            if (model.id == "stomp.gate" && control.parameterId == "release")
                ImGui::SetTooltip("Release nominal: %.0f ms\nMaior = fechamento mais lento, preservando a cauda.",
                                  static_cast<double>(value) * 1000.0);
            else if (model.id == "stomp.gate" && control.parameterId == "threshold")
                ImGui::SetTooltip("Threshold: %.1f dBFS no detector\nAbaixe se notas fracas forem atenuadas.",
                                  static_cast<double>(amplitudeToDb(value)));
            else
            ImGui::SetTooltip("%s  %.1f", control.label.c_str(),
                              static_cast<double>(10.0f * (value - control.minValue)
                                                  / (control.maxValue - control.minValue)));
        }
        ImGui::PopID();
    }

    bool toggle = false;
    if (skin.hasFootswitch && m_footswitchTexture != nullptr)
    {
        const ImVec2 center = at(skin.footswitch);
        const float switchWidth = skin.footswitchWidth * width;
        const float switchHeight = switchWidth * m_footswitchHeight / m_footswitchWidth;

        // Ligado: um anel vermelho aceso em volta do footswitch, no lugar
        // de uma segunda imagem do botão.
        if (!bypassed)
        {
            const float ringRadius = switchWidth * 0.52f;
            drawList->AddCircleFilled(center, ringRadius + 6.0f,
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.22f, 0.12f, 0.12f)), 48);
            drawList->AddCircleFilled(center, ringRadius + 2.0f,
                                      ImGui::GetColorU32(ImVec4(1.0f, 0.22f, 0.12f, 0.22f)), 48);
            drawList->AddCircle(center, ringRadius, ImGui::GetColorU32(ImVec4(1.0f, 0.25f, 0.12f, 0.95f)),
                                48, 2.5f);
        }

        const ImVec2 imageMin(center.x - switchWidth * 0.5f, center.y - switchHeight * kFootswitchNutCenter);
        drawList->AddImage(textureRef(m_footswitchTexture), imageMin,
                           ImVec2(imageMin.x + switchWidth, imageMin.y + switchHeight));

        ImGui::SetCursorScreenPos(ImVec2(center.x - switchWidth * 0.5f, center.y - switchWidth * 0.5f));
        toggle = ImGui::InvisibleButton("##footswitch", ImVec2(switchWidth, switchWidth));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(bypassed ? "ligar" : "desligar (bypass)");
    }

    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + height + ImGui::GetStyle().ItemSpacing.y));
    if (ImGui::SmallButton("Reset"))
        resetGearToRecipe(segmentIndex, model);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("voltar aos valores do equipamento");
    if (m_developerMode)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton("+"))
            m_expandedSegments.insert(segmentIndex);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("ver os modulos por dentro");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();

    if (toggle)
        toggleGearBypass(segmentIndex);
}

void DesktopUI::savePreset(const std::string& name)
{
    try
    {
        std::filesystem::create_directories(kPresetsDir);

        const std::string path = std::string(kPresetsDir) + "/" + name + ".ibifxpreset";

        if (m_engine.rigBusy() || m_engine.chain().pendingCommandCount())
        {
            m_presetMessage = "Aguarde a troca terminar antes de salvar.";
            return;
        }
        Preset captured = captureCurrentPreset(name);

        preset::save(captured, path);

        m_currentPresetName = name;
        m_currentPresetPath = path;
        m_presetMessage = "preset salvo: " + path;
        refreshPresetList();
    }
    catch (const std::exception& error)
    {
        m_presetMessage = std::string("erro: ") + error.what();
    }
}

void DesktopUI::drawSectionHeader(const char* label) const
{
    ImGui::Spacing();
    trackedCaps(label, kVintageGold, m_brandFont);

    // Uma linha fina dourada só embaixo do título — marca "isto é um
    // cabeçalho" sem cortar a janela em duas metades.
    const ImVec2 textEnd = ImGui::GetItemRectMax();
    const ImVec2 textStart = ImGui::GetItemRectMin();
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(textStart.x, textEnd.y + 4.0f), ImVec2(textStart.x + 120.0f, textEnd.y + 4.0f),
        ImGui::GetColorU32(kAccentColor), 1.5f);

    ImGui::Dummy(ImVec2(0.0f, 8.0f));
}

void DesktopUI::drawPresetPanel(bool showHeader)
{
    if (showHeader)
        drawSectionHeader("Presets");

    if (!m_currentPresetName.empty())
    {
        ImGui::TextDisabled("atual:");
        ImGui::SameLine();
        ImGui::TextUnformatted(m_currentPresetName.c_str());
    }
    else
    {
        ImGui::TextDisabled("nenhum preset carregado ainda");
    }

    ImGui::Spacing();

    // A coluna da biblioteca tem ~285 px úteis: um campo de largura fixa
    // empurrava "Atualizar lista" para fora dela. O campo ocupa só o que
    // sobra ao lado do "Salvar", e "Atualizar lista" vai para a linha de baixo.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float saveWidth = ImGui::CalcTextSize("Salvar").x + style.FramePadding.x * 2.0f;
    ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - saveWidth
                                                - style.ItemSpacing.x));
    ImGui::InputTextWithHint("##presetName", "nome para salvar...", m_presetNameBuffer, sizeof(m_presetNameBuffer));

    ImGui::SameLine();

    // Nome vazio não vira arquivo "presets/.ibifxpreset" sem identidade
    // nenhuma — o botão só funciona com algo digitado.
    const bool canSave = m_presetNameBuffer[0] != '\0';

    ImGui::BeginDisabled(!canSave || m_engine.rigBusy());
    if (ImGui::Button("Salvar"))
        savePreset(m_presetNameBuffer);
    ImGui::EndDisabled();

    if (ImGui::Button("Atualizar lista"))
        refreshPresetList();

    ImGui::Spacing();

    ImGui::SetNextItemWidth(155.0f);
    ImGui::SliderInt("Crossfade", &m_fadeMs, 10, 30, "%d ms", ImGuiSliderFlags_AlwaysClamp);
    ImGui::BeginDisabled(static_cast<bool>(m_afterEdit));

    // A lista fica dentro de uma child com fundo próprio e borda — um
    // "cartão" de verdade, não só texto solto flutuando na janela. Altura
    // fixa pequena: com muitos presets, ela ganha barra de rolagem
    // própria em vez de empurrar o resto da janela pra baixo.
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::BeginChild("##presetList", ImVec2(0.0f, 92.0f), ImGuiChildFlags_Borders);

    if (m_presetFiles.empty())
    {
        ImGui::TextDisabled("(nenhum preset em presets/ ainda)");
    }
    else
    {
        for (const std::string& path : m_presetFiles)
        {
            const bool isFactory = std::filesystem::path(path).parent_path().filename() == "factory";
            const std::string label = (isFactory ? "Fábrica · " : "")
                                      + m_presetNames.at(path) + "##" + path;
            const bool isCurrent = (path == m_currentPresetPath);

            // O preset em uso fica marcado, não só mais uma linha igual
            // às outras — Selected força o destaque mesmo sem estar sob o
            // mouse.
            if (ImGui::Selectable(label.c_str(), isCurrent))
                loadPreset(path);
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndDisabled();

    if (!m_presetMessage.empty())
    {
        ImGui::Spacing();
        ImGui::TextWrapped("%s", m_presetMessage.c_str());
    }
}

void DesktopUI::refreshBackingTrackList()
{
    m_backingFiles.clear();
    for (const std::filesystem::path& directory : {std::filesystem::path(kAudioDir),
                                                   std::filesystem::path("assets/samples")})
    {
        std::error_code error;
        if (!std::filesystem::is_directory(directory, error))
            continue;

        for (const auto& entry : std::filesystem::directory_iterator(directory, error))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".wav")
                m_backingFiles.push_back(entry.path().string());
        }
    }

    std::sort(m_backingFiles.begin(), m_backingFiles.end());
}

void DesktopUI::loadBackingTrack(const std::string& path)
{
    if (m_engine.rigBusy())
    {
        m_practiceMessage = "Troca de rig em andamento. Tente novamente ao terminar.";
        return;
    }
    // Ver o comentário no header: o vetor de amostras da backing track não
    // pode ser trocado com a thread de áudio lendo dele.
    m_engine.stop();

    try
    {
        m_engine.practiceSession().loadBackingTrack(path);
        m_engine.practiceSession().stop();
        m_engine.practiceSession().seek(0);
        m_engine.practiceSession().setLoopEnabled(false);
        m_engine.practiceSession().setLoop(0, 0);
        m_loopOn = false;
        m_loopASet = false;
        m_loopStart = 0;
        m_loopEnd = 0;
        m_backingTrackPath = path;
        m_practiceMessage = "faixa carregada: toque, marque A e depois B para repetir um trecho";
    }
    catch (const std::exception& error)
    {
        m_practiceMessage = std::string("erro: ") + error.what();
    }

    // Religa mesmo se o load falhou — a backing track antiga (ou nenhuma)
    // continua valendo, e o pedalboard não pode ficar mudo por causa disso.
    if (!startAudio())
        m_practiceMessage = "erro ao religar o motor: " + m_audioStartError;
}

void DesktopUI::importImpulseResponse(const std::string& sourcePath)
{
    if (m_engine.rigBusy())
    {
        m_rigMessage = "Troca de rig em andamento. Tente novamente ao terminar.";
        return;
    }
    namespace fs = std::filesystem;

    try
    {
        // O SDL entrega caminhos em UTF-8; montar o path a partir de char8_t
        // evita que um acento no nome do arquivo vire lixo no Windows.
        const fs::path source(reinterpret_cast<const char8_t*>(sourcePath.c_str()));

        std::string extension = source.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (extension != ".wav")
        {
            m_rigMessage = "erro: a IR precisa ser um arquivo .wav";
            return;
        }

        // COPIA EM VEZ DE APONTAR PARA O ORIGINAL
        // O catálogo só conhece o que está em irs/ (ver GearLibrary.h), e um
        // preset salvo guarda o caminho da IR — se ele apontasse para a pasta
        // de Downloads, mover o arquivo de lá quebraria o preset sem aviso.
        const fs::path destinationDir = fs::path(m_irsDirectory) / "Importados";
        const fs::path destination = destinationDir / source.filename();

        fs::create_directories(destinationDir);

        std::error_code sameFile;
        if (!fs::equivalent(source, destination, sameFile))
            fs::copy_file(source, destination, fs::copy_options::overwrite_existing);

        m_library.scanImpulseResponses(m_irsDirectory);

        // Acha o cabinet recém-criado pelo caminho da IR, em vez de recalcular
        // o id aqui — a regra de montar o id é da GearLibrary.
        const GearModel* imported = nullptr;
        for (const GearModel* model : m_library.modelsIn(GearCategory::Cabinet))
        {
            if (!model->modules.empty() && fs::path(model->modules[0].irPath) == destination)
                imported = model;
        }

        if (imported == nullptr)
        {
            m_rigMessage = "erro: a IR foi copiada, mas nao apareceu no catalogo";
            return;
        }

        const std::string importedId = imported->id;
        insertGearAt(importedId, m_chainItems.size());
    }
    catch (const std::exception& error)
    {
        m_rigMessage = std::string("erro ao importar IR: ") + error.what();
    }
}

void DesktopUI::deleteImpulseResponse(const std::string& cabinetId)
{
    if (m_engine.rigBusy())
    {
        m_rigMessage = "Troca de rig em andamento. Tente novamente ao terminar.";
        return;
    }
    namespace fs = std::filesystem;

    const GearModel* model = m_library.find(cabinetId);

    if (model == nullptr || model->category != GearCategory::Cabinet || model->modules.empty())
    {
        m_rigMessage = "erro: cabinet nao encontrado";
        return;
    }

    // Copiados antes do rescan, que destrói o GearModel apontado por model.
    const fs::path irPath = model->modules[0].irPath;
    const std::string label = model->microphone;

    // Remove todas as instâncias antes de apagar o arquivo, para um preset
    // salvo em seguida não guardar um caminho de IR que deixou de existir.
    Preset edited = captureCurrentPreset("Cadeia");
    bool changed = false;
    for (std::size_t i = edited.chainItems.size(); i-- > 0;)
    {
        if (edited.chainItems[i].gearId != cabinetId)
            continue;

        std::size_t moduleIndex = 0;
        for (std::size_t before = 0; before < i; ++before)
            moduleIndex += edited.chainItems[before].moduleCount;
        const std::size_t count = edited.chainItems[i].moduleCount;

        edited.eraseModules(moduleIndex, count);
        edited.chainItems.erase(edited.chainItems.begin() + static_cast<std::ptrdiff_t>(i));
        changed = true;
    }

    if (changed)
    {
        // O arquivo só pode sair depois da confirmação pelo áudio.
        replaceChain(std::move(edited), [this, irPath, label] { removeIrFile(irPath.string(), label); });
        return;
    }
    removeIrFile(irPath.string(), label);
}

void DesktopUI::removeIrFile(const std::string& path, const std::string& label)
{
    namespace fs = std::filesystem;
    const fs::path irPath(path);
    try
    {
        fs::remove(irPath);

        // Só apaga a pasta do gabinete se ela ficou vazia — fs::remove()
        // não apaga pasta com conteúdo, mas conferir antes deixa a
        // intenção explícita.
        const fs::path cabinetDir = irPath.parent_path();
        std::error_code error;
        if (fs::is_empty(cabinetDir, error))
            fs::remove(cabinetDir, error);

        m_rigMessage = "IR excluida: " + label;
    }
    catch (const std::exception& error)
    {
        m_rigMessage = std::string("erro ao excluir IR: ") + error.what();
    }

    m_library.scanImpulseResponses(m_irsDirectory);
}

void DesktopUI::openImpulseResponseDialog()
{
    // Precisa continuar valendo até a resposta chegar — por isso static.
    static const SDL_DialogFileFilter kFilters[] = {{"Impulse response (.wav)", "wav"}};

    SDL_ShowOpenFileDialog(&DesktopUI::onImpulseResponseChosen, this, m_window, kFilters, 1, nullptr, false);
}

void DesktopUI::onImpulseResponseChosen(void* userdata, const char* const* files, int /*filter*/)
{
    // files == nullptr: erro; files[0] == nullptr: a pessoa cancelou.
    if (files == nullptr || files[0] == nullptr)
        return;

    auto* self = static_cast<DesktopUI*>(userdata);
    const std::lock_guard<std::mutex> lock(self->m_pendingIrMutex);
    self->m_pendingIrPath = files[0];
}

void DesktopUI::openNamModelDialog(std::size_t itemIndex)
{
    static const SDL_DialogFileFilter kFilters[] = {{"Neural Amp Model (.nam)", "nam"}};
    {
        const std::lock_guard<std::mutex> lock(m_pendingNamMutex);
        m_namDialogGeneration = m_rigGeneration;
        m_namDialogItem = itemIndex;
    }
    SDL_ShowOpenFileDialog(&DesktopUI::onNamModelChosen, this, m_window, kFilters, 1, nullptr, false);
}

void DesktopUI::onNamModelChosen(void* userdata, const char* const* files, int /*filter*/)
{
    if (files == nullptr || files[0] == nullptr)
        return;

    auto* self = static_cast<DesktopUI*>(userdata);
    const std::lock_guard<std::mutex> lock(self->m_pendingNamMutex);
    self->m_pendingNamPath = files[0];
    self->m_pendingNamGeneration = self->m_namDialogGeneration;
    self->m_pendingNamItem = self->m_namDialogItem;
}

void DesktopUI::loadNamModel(const std::string& path, std::size_t itemIndex)
{
    if (m_engine.rigBusy())
    {
        m_rigMessage = "Troca de rig em andamento. Tente novamente ao terminar.";
        return;
    }
    if (itemIndex >= m_chainItems.size()
        || m_chainItems[itemIndex].firstModule >= m_engine.chain().size()
        || dynamic_cast<const NamModel*>(&m_engine.chain().moduleAt(m_chainItems[itemIndex].firstModule)) == nullptr)
    {
        m_rigMessage = "o amplificador NAM mudou enquanto o arquivo era escolhido";
        return;
    }

    Preset edited = captureCurrentPreset("Cadeia");
    edited.modules[m_chainItems[itemIndex].firstModule].modelPath = path;
    edited.chainItems[itemIndex].gearId = "amp.nam";

    replaceChain(std::move(edited), [this, itemIndex, path] {
        m_selectedItem = itemIndex;
        m_rigMessage = "modelo NAM carregado: " + std::filesystem::path(path).filename().string();
    });
}

void DesktopUI::drawOversampling(std::size_t itemIndex)
{
    const ModuleChain& chain = m_engine.chain();
    if (itemIndex >= m_chainItems.size()) return;
    const ChainItem& item = m_chainItems[itemIndex];
    int current = 0;
    for (std::size_t i = item.firstModule; i < item.firstModule + item.moduleCount && i < chain.size(); ++i)
        if (chain.moduleAt(i).oversampling() != 0)
        {
            current = chain.moduleAt(i).oversampling();
            break;
        }
    if (current == 0) return;

    static constexpr int kFactors[] = {1, 2, 4, 8};
    static constexpr const char* kLabels[] = {"1× (sem)", "2×", "4× (padrão)", "8×"};
    int selected = 2;
    for (int i = 0; i < 4; ++i)
        if (kFactors[i] == current) selected = i;

    ImGui::Spacing();
    ImGui::SetNextItemWidth(130.0f);
    ImGui::BeginDisabled(m_engine.rigBusy());
    if (ImGui::Combo("Oversampling", &selected, kLabels, 4) && kFactors[selected] != current)
        setItemOversampling(itemIndex, kFactors[selected]);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Mais vezes: menos aliasing na distorção e mais CPU.\n"
                          "8× custa cerca do dobro de 4×. 1× tira o atraso de 31 amostras por estágio.\n"
                          "A troca reconstrói o rig com crossfade.");
    // A 96 kHz, o Ironheart 120 em 8× já passa do prazo do bloco
    // (docs/oversampling.md).
    if (current == 8 && m_engine.sampleRate() > 50000.0)
        ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.3f, 1.0f),
                           "8× acima de 48 kHz pode passar do prazo do bloco. Confira a carga no painel DSP.");
}

void DesktopUI::setItemOversampling(std::size_t itemIndex, int factor)
{
    if (m_engine.rigBusy() || itemIndex >= m_chainItems.size())
        return;
    const ChainItem item = m_chainItems[itemIndex];
    Preset edited = captureCurrentPreset("Cadeia");
    if (item.firstModule + item.moduleCount > edited.modules.size())
        return;
    for (std::size_t i = item.firstModule; i < item.firstModule + item.moduleCount; ++i)
        if (preset::oversamples(edited.modules[i].type))
            edited.modules[i].oversampling = factor == Oversampler::kDefaultFactor ? 0 : factor;

    replaceChain(std::move(edited), [this, itemIndex, factor] {
        m_selectedItem = itemIndex;
        m_rigMessage = "oversampling de " + std::to_string(factor) + "× aplicado";
    });
}

void DesktopUI::drawSecondMicrophone(std::size_t itemIndex)
{
    const ModuleChain& chain = m_engine.chain();
    if (itemIndex >= m_chainItems.size()) return;
    const ChainItem& item = m_chainItems[itemIndex];
    if (item.firstModule >= chain.size()) return;
    const auto* cabinet = dynamic_cast<const Cabinet*>(&chain.moduleAt(item.firstModule));
    if (cabinet == nullptr || cabinet->irPath().empty() || cabinet->impulseResponseMissing()) return;

    namespace fs = std::filesystem;
    const auto label = [](const GearModel& model) { return model.name + " · " + model.microphone; };
    const GearModel* own = m_library.find(item.gearId);
    // As outras IRs do catálogo, com as do mesmo gabinete primeiro.
    std::vector<const GearModel*> options;
    for (const GearModel* model : m_library.modelsIn(GearCategory::Cabinet))
        if (!model->modules.empty() && fs::path(model->modules[0].irPath) != fs::path(cabinet->irPath()))
            options.push_back(model);
    std::stable_partition(options.begin(), options.end(), [&](const GearModel* model) {
        return own != nullptr && model->name == own->name;
    });

    const std::string& second = cabinet->secondIrPath();
    std::string preview = second.empty() ? "Nenhum" : fs::path(second).stem().string();
    for (const GearModel* model : options)
        if (!second.empty() && fs::path(model->modules[0].irPath) == fs::path(second))
            preview = label(*model);

    ImGui::Spacing();
    ImGui::SetNextItemWidth(260.0f);
    ImGui::BeginDisabled(m_engine.rigBusy());
    if (ImGui::BeginCombo("Mic B", preview.c_str()))
    {
        if (ImGui::Selectable("Nenhum", second.empty()) && !second.empty())
            setSecondMicrophone(itemIndex, "");
        for (const GearModel* model : options)
        {
            const std::string& path = model->modules[0].irPath;
            const bool chosen = !second.empty() && fs::path(path) == fs::path(second);
            if (ImGui::Selectable(label(*model).c_str(), chosen) && !chosen)
                setSecondMicrophone(itemIndex, path);
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Um segundo microfone no mesmo alto-falante.\n"
                          "Mic B mistura os dois, Atraso B afasta B em até 1 ms (~34 cm)\n"
                          "e Fase B inverte a polaridade. A troca reconstrói o rig com crossfade.");
    if (cabinet->secondImpulseResponseMissing())
        ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.3f, 1.0f), "Arquivo do mic B ausente: só o mic A toca.");
    if (!cabinet->hasSecondMicrophone()) return;

    // A medida usa o que a tela pediu, não o que o áudio já aplicou.
    std::size_t parameter = 0, blendFlat = 0, offsetFlat = 0, invertFlat = 0;
    if (!flatIndexFor(item.firstModule, "blend", parameter, blendFlat)
        || !flatIndexFor(item.firstModule, "offset", parameter, offsetFlat)
        || !flatIndexFor(item.firstModule, "invert", parameter, invertFlat)
        || invertFlat >= m_targets.size())
        return;
    const float blend = m_targets[blendFlat], offset = m_targets[offsetFlat];
    const bool invert = m_targets[invertFlat] >= 0.5f;
    const double rate = m_engine.sampleRate() > 0.0 ? m_engine.sampleRate() : m_sampleRate;
    char key[64];
    std::snprintf(key, sizeof key, "|%.0f|%.3f|%.3f|%d", rate, blend, offset, invert ? 1 : 0);
    m_micReport.wanted = cabinet->irPath() + "|" + second + key;

    if (m_micReport.pending.valid()
        && m_micReport.pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            m_micReport.report = m_micReport.pending.get();
            m_micReport.error.clear();
        }
        catch (const std::exception& error)
        {
            m_micReport.report.reset();
            m_micReport.error = error.what();
        }
    }
    if (!m_micReport.pending.valid() && m_micReport.key != m_micReport.wanted)
    {
        // Outro par de arquivos: o relatório antigo não vale mais. Só os
        // controles mudaram: ele fica na tela até o novo chegar.
        if (m_micReport.key.rfind(cabinet->irPath() + "|" + second + "|", 0) != 0)
            m_micReport.report.reset();
        m_micReport.key = m_micReport.wanted;
        m_micReport.pending = std::async(std::launch::async,
            [a = cabinet->irPath(), b = second, rate, blend, offset, invert] {
                return micblend::analyzeFiles(a, b, rate, blend, offset, invert);
            });
    }

    if (!m_micReport.error.empty())
    {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "Fase: %s", m_micReport.error.c_str());
        return;
    }
    if (!m_micReport.report)
    {
        ImGui::TextDisabled("Medindo a fase dos dois microfones...");
        return;
    }
    const micblend::Report& report = *m_micReport.report;
    // Até 3 dB numa banda é o colorido normal de um par. Acima de 9 dB a
    // banda praticamente some.
    if (report.worstLossDb > -3.0f)
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.5f, 1.0f), "Fase ok: no máximo %.1f dB de perda por banda.",
                           -report.worstLossDb);
    else
        ImGui::TextColored(report.worstLossDb > -9.0f ? ImVec4(0.95f, 0.65f, 0.3f, 1.0f) : ImVec4(0.95f, 0.45f, 0.35f, 1.0f),
                           "Cancelamento de %.1f dB perto de %.0f Hz.", -report.worstLossDb, report.worstLossHz);
    ImGui::TextDisabled("Correlação %.2f · alinhados: %.2f", report.correlation, report.suggestedCorrelation);

    // Pares gravados já alinhados ganham quase nada. Só oferece o ajuste
    // quando a correlação sobe de verdade.
    const bool worthAligning = report.suggestedCorrelation - report.correlation >= 0.02f;
    if (worthAligning)
    {
        char button[96];
        std::snprintf(button, sizeof button, "Alinhar (atraso %+.2f ms%s)", report.suggestedOffsetMs,
                      report.suggestedInvert ? ", fase invertida" : "");
        if (ImGui::Button(button))
        {
            std::size_t offsetIndex = 0, invertIndex = 0, flat = 0;
            flatIndexFor(item.firstModule, "offset", offsetIndex, flat);
            requestParameter(item.firstModule, offsetIndex, offsetFlat, report.suggestedOffsetMs);
            flatIndexFor(item.firstModule, "invert", invertIndex, flat);
            requestParameter(item.firstModule, invertIndex, invertFlat, report.suggestedInvert ? 1.0f : 0.0f);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Ajusta Atraso B e Fase B para os dois microfones somarem em fase.\n"
                              "Às vezes o pente é o timbre que se quer: aí, deixe como está.");
    }
}

void DesktopUI::setSecondMicrophone(std::size_t itemIndex, const std::string& path)
{
    if (m_engine.rigBusy() || itemIndex >= m_chainItems.size())
        return;
    const ChainItem item = m_chainItems[itemIndex];
    Preset edited = captureCurrentPreset("Cadeia");
    if (item.firstModule >= edited.modules.size() || edited.modules[item.firstModule].type != "Cabinet")
        return;
    edited.modules[item.firstModule].secondIrPath = path;
    replaceChain(std::move(edited), [this, itemIndex, path] {
        m_selectedItem = itemIndex;
        m_rigMessage = path.empty() ? "mic B removido"
                                    : "mic B: " + std::filesystem::path(path).stem().string();
    });
}

void DesktopUI::drawNamDiagnostics(const NamModel& nam)
{
    if (!nam.hasModel())
    {
        if (nam.modelMissing())
            ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.3f, 1.0f), "Arquivo ausente: o amp passa o sinal direto.");
        return;
    }

    if (nam.correctedSamples() > 0)
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f),
                           "A saída do modelo teve %llu amostras inválidas ou acima de +24 dBFS, corrigidas.",
                           static_cast<unsigned long long>(nam.correctedSamples()));

    const double rate = m_engine.sampleRate() > 0.0 ? m_engine.sampleRate() : m_sampleRate;
    const int block = m_blockSize;
    m_namCost.wanted = nam.modelPath() + "|" + std::to_string(rate) + "|" + std::to_string(block);

    if (m_namCost.pending.valid()
        && m_namCost.pending.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            m_namCost.lines = namdiag::describe(m_namCost.pending.get());
            m_namCost.error.clear();
        }
        catch (const std::exception& error)
        {
            m_namCost.lines.clear();
            m_namCost.error = error.what();
        }
    }
    if (!m_namCost.pending.valid() && m_namCost.key != m_namCost.wanted)
    {
        m_namCost.key = m_namCost.wanted;
        m_namCost.lines.clear();
        m_namCost.error.clear();
        m_namCost.pending = std::async(std::launch::async, [path = nam.modelPath(), rate, block] {
            return namdiag::analyzeFile(path, rate, block, 0.3);
        });
    }

    if (m_namCost.key != m_namCost.wanted || m_namCost.pending.valid())
    {
        ImGui::TextDisabled("Medindo o custo do modelo...");
        return;
    }
    if (!m_namCost.error.empty())
    {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.35f, 1.0f), "Diagnóstico: %s", m_namCost.error.c_str());
        return;
    }
    for (std::size_t i = 0; i < m_namCost.lines.size(); ++i)
    {
        if (i == 0)
            ImGui::TextUnformatted(m_namCost.lines[i].c_str());
        else
            ImGui::TextWrapped("%s", m_namCost.lines[i].c_str());
    }
}

void DesktopUI::stopAllRecordings()
{
    if (m_engine.reampRecorder().isRecording())
        m_engine.reampRecorder().stop();

    if (m_engine.practiceSession().isRecording())
        m_engine.practiceSession().stopRecording();
}

void DesktopUI::drawTunerPanel()
{
    drawSectionHeader("Afinador");

    if (ImGui::Checkbox("ligado", &m_tunerOn))
        m_engine.setTunerEnabled(m_tunerOn);

    ImGui::SameLine();

    if (ImGui::Checkbox("mudo", &m_tunerMuted))
        m_engine.setTunerMuted(m_tunerMuted);

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("silencia a saida enquanto o afinador esta ligado");

    const Tuner& tuner = m_engine.tuner();
    const bool valid = m_tunerOn && tuner.isValid();
    const float cents = valid ? tuner.centsOff() : 0.0f;

    // A nota grande, na cor do ponteiro quando afinada — dá para ler de
    // longe, com a guitarra no colo.
    const std::string note = valid ? tuner.noteName() : std::string("--");
    const bool inTune = valid && std::fabs(cents) <= kInTuneCents;

    ImGui::SetWindowFontScale(2.2f);
    const float noteWidth = ImGui::CalcTextSize(note.c_str()).x;
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - noteWidth) * 0.5f + ImGui::GetCursorPosX());

    if (!m_tunerOn)
        ImGui::TextDisabled("%s", note.c_str());
    else if (inTune)
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.4f, 1.0f), "%s", note.c_str());
    else
        ImGui::TextUnformatted(note.c_str());

    ImGui::SetWindowFontScale(1.0f);

    centsMeter(cents, valid);

    if (!m_tunerOn)
        ImGui::TextDisabled("desligado");
    else if (!valid)
        ImGui::TextDisabled("toque uma corda...");
    else
        ImGui::Text("%.1f Hz   %+.0f cents", static_cast<double>(tuner.frequencyHz()), static_cast<double>(cents));
}

void DesktopUI::drawRecorderPanel()
{
    drawSectionHeader("Gravador");

    ImGui::TextDisabled("DI (seco) + processado");

    ReampRecorder& recorder = m_engine.reampRecorder();
    const bool recording = recorder.isRecording();

    ImGui::Spacing();

    if (!recording)
    {
        if (recordButton("Gravar", ImVec2(-1.0f, 34.0f)))
        {
            try
            {
                std::filesystem::create_directories(kRecordingsDir);

                const std::string base = std::string(kRecordingsDir) + "/" + fileTimestamp();
                recorder.start(base + "-di.wav", base + "-processado.wav");

                m_reampStartedAt = std::chrono::steady_clock::now();
                m_reampMessage.clear();
            }
            catch (const std::exception& error)
            {
                m_reampMessage = std::string("erro: ") + error.what();
            }
        }
    }
    else
    {
        if (ImGui::Button("Parar", ImVec2(-1.0f, 34.0f)))
        {
            // stop() espera a thread de disco terminar de escrever os dois
            // arquivos — um engasgo curto na janela, nunca no áudio.
            recorder.stop();
            m_reampMessage = "salvo em " + std::string(kRecordingsDir) + "/";
        }
    }

    ImGui::Spacing();

    if (recording)
    {
        ImGui::TextColored(ImVec4(0.95f, 0.25f, 0.2f, 1.0f), "REC");
        ImGui::SameLine();
        ImGui::TextUnformatted(formatClock(secondsSince(m_reampStartedAt)).c_str());
    }
    else
    {
        ImGui::TextDisabled("parado");
    }

    if (!m_reampMessage.empty())
        ImGui::TextWrapped("%s", m_reampMessage.c_str());
}

void DesktopUI::drawPracticePanel()
{
    drawSectionHeader("Pratica");

    PracticeSession& session = m_engine.practiceSession();
    const double rate = m_engine.sampleRate() > 0.0 ? m_engine.sampleRate() : m_sampleRate;
    const auto toSeconds = [rate](std::uint64_t samples) { return static_cast<double>(samples) / rate; };

    // --- Transporte ---
    const bool playing = session.isPlaying();

    if (ImGui::Button(playing ? "Pausar" : "Tocar", ImVec2(80.0f, 0.0f)))
    {
        if (playing)
            session.stop();
        else
            session.play();
    }

    ImGui::SameLine();

    if (ImGui::Button("Inicio"))
        session.seek(0);

    ImGui::SameLine();

    std::string position = formatClock(toSeconds(session.positionSamples()));
    if (session.hasBackingTrack())
        position += " / " + formatClock(toSeconds(session.backingTrackLengthSamples()));

    ImGui::TextUnformatted(position.c_str());

    // --- Metrônomo ---
    if (ImGui::Checkbox("Metronomo", &m_metronomeOn))
        session.setMetronomeEnabled(m_metronomeOn);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);

    if (ImGui::DragFloat("BPM", &m_bpm, 0.5f, 30.0f, 300.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp))
        session.setBpm(m_bpm);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);

    if (ImGui::SliderFloat("##clickVolume", &m_metronomeVolume, 0.0f, 1.0f, "clique %.2f"))
        session.setMetronomeVolume(m_metronomeVolume);

    // --- Backing track ---
    const std::string currentName = m_backingTrackPath.empty()
        ? std::string("Escolha uma faixa WAV")
        : std::filesystem::path(m_backingTrackPath).filename().string();

    ImGui::TextUnformatted("Faixa para praticar");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);

    if (ImGui::BeginCombo("##backing", currentName.c_str()))
    {
        // Relê a pasta sempre que a lista abre — quem acabou de copiar um
        // .wav para audio/ não precisa procurar um botão de atualizar.
        refreshBackingTrackList();

        if (m_backingFiles.empty())
            ImGui::TextDisabled("coloque arquivos .wav em audio/ ou assets/samples/");

        for (const std::string& path : m_backingFiles)
        {
            const std::filesystem::path file(path);
            const std::string label = (file.parent_path() == std::filesystem::path("assets/samples")
                                           ? "Samples · " : "Audio · ")
                                      + file.filename().string() + "##" + path;

            if (ImGui::Selectable(label.c_str(), path == m_backingTrackPath))
                loadBackingTrack(path);
        }

        ImGui::EndCombo();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);

    if (ImGui::SliderFloat("##backingVolume", &m_backingVolume, 0.0f, 1.0f, "faixa %.2f"))
        session.setBackingTrackVolume(m_backingVolume);

    // --- Repetição de um trecho da faixa (não é gravação de guitarra) ---
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("Repetir um trecho da faixa");
    ImGui::TextWrapped("Toque ou clique na linha do tempo. Marque A no inicio e B no fim; a repeticao liga sozinha.");

    const bool hasTrack = session.hasBackingTrack();
    const std::uint64_t current = session.positionSamples();
    const bool canMarkStart = hasTrack && current < session.backingTrackLengthSamples();
    ImGui::BeginDisabled(!canMarkStart);
    if (ImGui::Button("1. Marcar inicio (A)"))
    {
        m_loopStart = std::min(current, session.backingTrackLengthSamples());
        m_loopEnd = m_loopStart;
        m_loopASet = true;
        m_loopOn = false;
        session.setLoopEnabled(false);
        session.setLoop(m_loopStart, m_loopEnd);
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    const bool canMarkEnd = hasTrack && m_loopASet && current > m_loopStart
                            && current <= session.backingTrackLengthSamples();
    ImGui::BeginDisabled(!canMarkEnd);
    if (ImGui::Button("2. Marcar fim (B)"))
    {
        m_loopEnd = current;
        session.setLoop(m_loopStart, m_loopEnd);
        session.setLoopEnabled(true);
        m_loopOn = true;
        session.seek(m_loopStart);
    }
    ImGui::EndDisabled();

    const bool hasRange = m_loopASet && m_loopEnd > m_loopStart;
    if (m_loopASet)
    {
        if (hasRange)
            ImGui::Text("A %s   →   B %s", formatClockTenths(toSeconds(m_loopStart)).c_str(),
                        formatClockTenths(toSeconds(m_loopEnd)).c_str());
        else
            ImGui::Text("A %s   |   avance a faixa e marque B",
                        formatClockTenths(toSeconds(m_loopStart)).c_str());
    }
    else
        ImGui::TextDisabled("Nenhum trecho marcado.");

    ImGui::BeginDisabled(!hasRange);
    if (ImGui::Checkbox("Repetir trecho", &m_loopOn))
    {
        session.setLoopEnabled(m_loopOn);
        if (m_loopOn)
            session.seek(m_loopStart);
    }
    ImGui::EndDisabled();

    if (m_loopASet)
    {
        ImGui::SameLine();
        if (ImGui::Button("Ir para A"))
            session.seek(m_loopStart);
        ImGui::SameLine();
        if (ImGui::Button("Limpar trecho"))
        {
            m_loopOn = false;
            m_loopASet = false;
            m_loopStart = 0;
            m_loopEnd = 0;
            session.setLoopEnabled(false);
            session.setLoop(0, 0);
        }
    }
    if (!hasTrack)
        ImGui::TextDisabled("Escolha uma faixa WAV acima para usar o loop.");

    // --- Gravação da sessão ---
    if (!session.isRecording())
    {
        if (recordButton("Gravar sessao"))
        {
            try
            {
                std::filesystem::create_directories(kRecordingsDir);
                session.startRecording(std::string(kRecordingsDir) + "/" + fileTimestamp() + "-sessao.wav");
                m_sessionStartedAt = std::chrono::steady_clock::now();
                m_practiceMessage.clear();
            }
            catch (const std::exception& error)
            {
                m_practiceMessage = std::string("erro: ") + error.what();
            }
        }
    }
    else
    {
        if (ImGui::Button("Parar gravacao"))
        {
            session.stopRecording();
            m_practiceMessage = "sessao salva em " + std::string(kRecordingsDir) + "/";
        }

        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.25f, 0.2f, 1.0f), "REC");
        ImGui::SameLine();
        ImGui::TextUnformatted(formatClock(secondsSince(m_sessionStartedAt)).c_str());
    }

    if (!m_practiceMessage.empty())
        ImGui::TextWrapped("%s", m_practiceMessage.c_str());
}

void DesktopUI::drawPerformance()
{
    ImGui::SameLine();
    if (ImGui::SmallButton("DSP"))
        ImGui::OpenPopup("Desempenho DSP");
    ImGui::SetNextWindowSizeConstraints(ImVec2(360, 0), ImVec2(500, ImGui::GetIO().DisplaySize.y * 0.8f));
    if (!ImGui::BeginPopup("Desempenho DSP"))
    {
        if (m_engine.moduleProfiling()) m_engine.setModuleProfiling(false);
        return;
    }

    const auto stats = m_engine.callbackStats();
    if (stats.window)
    {
        ImGui::Text("Callback  |  %.0f Hz  |  %u frames", stats.sampleRate, stats.frames);
        ImGui::Text("Prazo do ultimo bloco     %.3f ms", stats.budgetMs);
        ImGui::Separator();
        ImGui::Text("Carga media em %zu blocos", stats.window);
        ImGui::SameLine();
        ImGui::Text("%.2f%%", stats.loadPercent);
        ImGui::ProgressBar(static_cast<float>(stats.loadPercent / 100), ImVec2(-1, 6), "");
        ImGui::Text("Media %.3f   P95 %.3f   P99 %.3f ms",
                    stats.averageMs, stats.p95Ms, stats.p99Ms);
        ImGui::TextDisabled("Carga do callback, independente da CPU total");
        ImGui::Separator();
        ImGui::Text("Pior tempo da sessao      %.3f ms", stats.worstMs);
        ImGui::Text("Acima do prazo            %zu / %zu", stats.overBudget, stats.blocks);
        ImGui::TextDisabled("Underruns e overruns indisponiveis");
        ImGui::Separator();
        const auto latency = m_engine.chain().latencySamples();
        ImGui::Text("DSP declarado     %zu amostras (%.3f ms)", latency, 1000.0 * latency / stats.sampleRate);
        ImGui::TextDisabled("Buffers estimados ao abrir o dispositivo");
        if (stats.inputBufferMs > 0) ImGui::Text("Entrada    %.2f ms", stats.inputBufferMs);
        else ImGui::TextDisabled("Entrada    indisponivel");
        if (stats.outputBufferMs > 0) ImGui::Text("Saida      %.2f ms", stats.outputBufferMs);
        else ImGui::TextDisabled("Saida      indisponivel");
        ImGui::Separator();
        auto policy = m_engine.chain().bypassSettings();
        int mode = static_cast<int>(policy.mode);
        int seconds = policy.maxSeconds;
        ImGui::BeginDisabled(m_engine.rigBusy());
        ImGui::SetNextItemWidth(160);
        bool changed = ImGui::Combo("Bypass", &mode, "Hard\0Smooth\0Trails\0");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Hard: imediato. Smooth: rampa de 5 ms.\n"
                              "Trails: preserva delay e reverb, demais efeitos usam rampa.");
        changed |= ImGui::Checkbox("Caudas na troca de preset", &policy.presetTrails);
        if (mode == static_cast<int>(BypassMode::Trails) || policy.presetTrails)
        {
            ImGui::SetNextItemWidth(160);
            changed |= ImGui::SliderInt("Limite por cauda", &seconds, 1, 30, "%d s", ImGuiSliderFlags_AlwaysClamp);
        }
        if (changed)
            m_engine.chain().setBypassSettings({static_cast<BypassMode>(mode), policy.presetTrails,
                                                static_cast<std::uint16_t>(seconds)});
        ImGui::EndDisabled();
        ImGui::Separator();
        bool enabled = m_engine.moduleProfiling();
        if (ImGui::Checkbox("Medir modulos", &enabled)) m_engine.setModuleProfiling(enabled);
        if (enabled)
        {
            ImGui::TextDisabled("Media de 32 blocos, inclui roteamento e medicao");
            for (std::size_t i = 0; i < m_engine.chain().size(); ++i)
            {
                const auto micros = m_engine.moduleMicros(i);
                if (micros < 0)
                {
                    ImGui::TextDisabled("Coletando...");
                    break;
                }
                ImGui::Text("%8.2f us   %zu. %s%s", micros, i + 1, m_engine.chain().moduleAt(i).name(),
                            m_engine.chain().isBypassed(i) ? " (bypass)" : "");
            }
        }
    }
    else ImGui::TextDisabled("Aguardando blocos de audio...");
    ImGui::EndPopup();
}

void DesktopUI::drawWorkspaceHeader()
{
    // DUAS LINHAS, TRÊS COLUNAS
    // Marca e abas | afinador | áudio, captador e medidores. Antes eram
    // quatro linhas na coluna de áudio (150px de cabeçalho, com scroll
    // próprio numa tela de 768px); agora tudo cabe em duas, e a altura que
    // sobra vai para o editor do equipamento.
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 10.0f));
    ImGui::BeginChild("##workspaceHeader", ImVec2(0.0f, kWorkspaceHeaderHeight), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const float spacingX = ImGui::GetStyle().ItemSpacing.x;
    const float twoRows = 2.0f * ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;

    if (ImGui::BeginTable("##headerLayout", 3, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("brand", ImGuiTableColumnFlags_WidthStretch, 0.36f);
        ImGui::TableSetupColumn("tuner", ImGuiTableColumnFlags_WidthStretch, 0.24f);
        ImGui::TableSetupColumn("io", ImGuiTableColumnFlags_WidthStretch, 0.40f);
        ImGui::TableNextRow();

        // --- Marca + abas -------------------------------------------------
        ImGui::TableSetColumnIndex(0);
        const float rowTop = ImGui::GetCursorPosY();
        if (m_logoTexture != nullptr)
        {
            const float logoHeight = std::min(52.0f, twoRows);
            ImGui::SetCursorPosY(rowTop + (twoRows - logoHeight) * 0.5f);
            ImGui::Image(textureRef(m_logoTexture),
                         ImVec2(m_logoWidth * logoHeight / m_logoHeight, logoHeight));
        }
        else
        {
            ImGui::SetWindowFontScale(1.35f);
            ImGui::TextColored(kIvory, "ibiFX");
            ImGui::SetWindowFontScale(1.0f);
        }
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::SetCursorPosY(rowTop + 4.0f);
        ImGui::BeginGroup();
        trackedCaps("Audio tools for creators", kWarmGray, m_brandFont, 2.0f, 10.0f);
        ImGui::Dummy(ImVec2(0.0f, 2.0f));

        ImGui::PushFont(m_brandFont, m_brandFont != nullptr ? kBrandLabelSize : 0.0f);
        auto workspaceTab = [&](const char* label, Workspace workspace) {
            const bool active = m_workspace == workspace;
            if (active)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, kVintageGold);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kVintageGold);
                ImGui::PushStyleColor(ImGuiCol_Text, kCharcoal);
            }
            if (ImGui::Button(label))
                m_workspace = workspace;
            if (active)
                ImGui::PopStyleColor(3);
        };
        workspaceTab("PEDALEIRA", Workspace::Pedalboard);
        ImGui::SameLine();
        workspaceTab("PRATICA", Workspace::Practice);
        ImGui::PopFont();
        ImGui::EndGroup();

        // --- Afinador -----------------------------------------------------
        ImGui::TableSetColumnIndex(1);
        if (ImGui::Checkbox("Afinador", &m_tunerOn))
            m_engine.setTunerEnabled(m_tunerOn);
        ImGui::SameLine();
        if (ImGui::Checkbox("Mudo", &m_tunerMuted))
            m_engine.setTunerMuted(m_tunerMuted);

        const Tuner& tuner = m_engine.tuner();
        const bool valid = m_tunerOn && tuner.isValid();
        const float cents = valid ? tuner.centsOff() : 0.0f;
        const ImVec4 noteColor = valid && std::fabs(cents) <= kInTuneCents ? kHealthyColor
                                                                          : ImGui::GetStyleColorVec4(ImGuiCol_Text);
        ImGui::AlignTextToFramePadding();
        if (valid)
        {
            ImGui::TextColored(noteColor, "%s", tuner.noteName().c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%.1f Hz  %+.0f c", static_cast<double>(tuner.frequencyHz()),
                                static_cast<double>(cents));
        }
        else
        {
            ImGui::TextDisabled(m_tunerOn ? "toque uma corda..." : "afinador desligado");
        }

        // --- Áudio, captador e medidores ----------------------------------
        ImGui::TableSetColumnIndex(2);
        const bool running = m_engine.isRunning();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(running ? kHealthyColor : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled),
                           "%s", running ? "Audio ON" : "Audio OFF");
        if (!running)
        {
            ImGui::SameLine();
            if (ImGui::SmallButton("Tentar ligar") && startAudio())
                captureTargets();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%d Hz", static_cast<int>(m_engine.sampleRate() > 0.0 ? m_engine.sampleRate()
                                                                                    : m_sampleRate));

        // O captador fica à direita da mesma linha, com a largura que sobrar.
        ImGui::SameLine(0.0f, 2.0f * spacingX);
        int pickupMode = static_cast<int>(m_engine.pickupMode());
        ImGui::SetNextItemWidth(std::max(120.0f, ImGui::GetContentRegionAvail().x));
        if (ImGui::Combo("##pickup", &pickupMode,
                         "Captador: original\0Single -> Humbucker\0Humbucker -> Single\0"
                         "Single -> Humbucker da ponte\0Single -> Humbucker do braco\0"))
            m_engine.setPickupMode(static_cast<PickupSimulator::Mode>(pickupMode));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Simulacao de captador, global, antes dos efeitos.\n"
                              "O afinador e a DI seca recebem o sinal original.");

        // IN e OUT lado a lado, cada um com metade da largura.
        const float meterWidth = (ImGui::GetContentRegionAvail().x - spacingX) * 0.5f;
        drawMeter("IN", m_engine.inputPeak(), meterWidth);
        ImGui::SameLine();
        drawMeter("OUT", m_engine.outputPeak(), meterWidth);

        if (running) drawPerformance();
        else if (m_engine.moduleProfiling()) m_engine.setModuleProfiling(false);

        ImGui::EndTable();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

float DesktopUI::signalChainHeight() const
{
    std::size_t maxLanes = 1;
    for (const ParallelSection& section : parallelSections())
        maxLanes = std::max(maxLanes, section.heads.size());
    return kSignalChainHeight + static_cast<float>(maxLanes - 1) * (kSignalCardHeight + kSignalLaneGap);
}

float DesktopUI::routingMixerHeight() const
{
    const auto sections = parallelSections();
    if (sections.empty())
        return 0.0f;
    std::size_t lanes = 0;
    for (const ParallelSection& section : sections)
        lanes += section.heads.size();
    return 76.0f + static_cast<float>(lanes) * ImGui::GetFrameHeightWithSpacing();
}

void DesktopUI::drawRoutingMixer()
{
    const auto sections = parallelSections();
    if (sections.empty())
        return;

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 9.0f));
    ImGui::BeginChild("##routingMixer", ImVec2(0.0f, routingMixerHeight()), ImGuiChildFlags_Borders);
    trackedCaps("Mixer L/R", kVintageGold, m_brandFont);
    ImGui::SameLine();
    ImGui::TextDisabled("um amp e cabinet por caminho · Ø inverte a polaridade");

    if (ImGui::BeginTable("##lanes", 6, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("Caminho", ImGuiTableColumnFlags_WidthStretch, 2.2f);
        ImGui::TableSetupColumn("Nível", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Pan L/R", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Ø 180°", ImGuiTableColumnFlags_WidthFixed, 68.0f);
        ImGui::TableSetupColumn("Mudo", ImGuiTableColumnFlags_WidthFixed, 54.0f);
        ImGui::TableSetupColumn("Solo", ImGuiTableColumnFlags_WidthFixed, 48.0f);
        ImGui::TableHeadersRow();

        for (std::size_t s = 0; s < sections.size(); ++s)
        {
            const ParallelSection& section = sections[s];
            for (std::size_t lane = 0; lane < section.heads.size(); ++lane)
            {
                const ChainItem& head = m_chainItems[section.heads[lane]];
                const std::size_t moduleIndex = head.firstModule;
                std::string name = "sem amp";
                for (std::size_t item = section.laneBegin(lane); item < section.laneEnd(lane); ++item)
                {
                    if (const GearModel* gear = m_library.find(m_chainItems[item].gearId);
                        gear != nullptr && gear->category == GearCategory::Amp)
                    {
                        name = gear->name;
                        break;
                    }
                }

                ImGui::PushID(static_cast<int>(moduleIndex));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                if (sections.size() > 1)
                    ImGui::Text("%zu%c · %s", s + 1, static_cast<char>('A' + lane), name.c_str());
                else
                    ImGui::Text("%c · %s", static_cast<char>('A' + lane), name.c_str());

                auto edit = [&](const char* id, float minValue, float maxValue, const char* format) {
                    std::size_t parameterIndex = 0, flatIndex = 0;
                    if (!flatIndexFor(moduleIndex, id, parameterIndex, flatIndex))
                        return;
                    float value = m_targets[flatIndex];
                    ImGui::SetNextItemWidth(-1.0f);
                    ImGui::PushID(id);
                    if (ImGui::SliderFloat("##value", &value, minValue, maxValue, format,
                                           ImGuiSliderFlags_AlwaysClamp))
                    {
                        requestParameter(moduleIndex, parameterIndex, flatIndex, value);
                    }
                    ImGui::PopID();
                };

                ImGui::TableNextColumn();
                edit("level", 0.0f, 2.0f, "%.2f");
                ImGui::TableNextColumn();
                edit("pan", -1.0f, 1.0f, "%.2f");
                ImGui::TableNextColumn();
                std::size_t parameterIndex = 0, flatIndex = 0;
                if (flatIndexFor(moduleIndex, "invert", parameterIndex, flatIndex))
                {
                    bool inverted = m_targets[flatIndex] >= 0.5f;
                    if (ImGui::Checkbox("##invert", &inverted))
                    {
                        requestParameter(moduleIndex, parameterIndex, flatIndex, inverted ? 1.0f : 0.0f);
                    }
                    if (ImGui::IsItemHovered())
                        ImGui::SetTooltip("Inverte a polaridade deste caminho. Compare em mono para detectar cancelamentos.");
                }
                ImGui::TableNextColumn();
                bool muted = m_engine.chain().isBypassed(moduleIndex);
                if (ImGui::Checkbox("##mute", &muted))
                    reportCommand(m_engine.setBypassed(moduleIndex, muted));
                ImGui::TableNextColumn();
                bool solo = m_engine.chain().isSolo(moduleIndex);
                if (ImGui::Checkbox("##solo", &solo))
                    reportCommand(m_engine.chain().pushCommand(
                        {Command::Type::SetSolo, moduleIndex, 0, solo ? 1.0f : 0.0f}));
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::drawDiLoopStrip()
{
    DiLooper& looper = m_engine.diLooper();
    const DiLooper::State state = looper.state();
    const bool running = m_engine.isRunning();

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 8.0f));
    ImGui::BeginChild("##diLoop", ImVec2(0.0f, kDiLoopStripHeight), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    trackedCaps("Loop de DI", kVintageGold, m_brandFont);
    ImGui::SameLine(0.0f, 16.0f);

    const ImVec2 buttonSize(116.0f, 0.0f);
    ImGui::BeginDisabled(!running);

    // Gravar / parar a gravação. O pedido só é aplicado no próximo bloco de
    // áudio — por isso tudo aqui fica desligado sem o motor rodando.
    if (state == DiLooper::State::Recording)
    {
        const std::string label = "Parar " + formatClock(looper.recordedSeconds()) + "##diStopRec";
        if (recordButton(label.c_str(), buttonSize))
            looper.stopRecording();
    }
    else if (recordButton("Gravar DI##diRec", buttonSize))
    {
        looper.startRecording();
    }

    ImGui::SameLine();
    const bool hasTake = state == DiLooper::State::Ready || state == DiLooper::State::Playing;
    ImGui::BeginDisabled(!hasTake && state != DiLooper::State::Recording);
    if (ImGui::Button(state == DiLooper::State::Playing ? "Parar##diStop" : "Tocar##diPlay", ImVec2(84.0f, 0.0f)))
        looper.togglePlay();
    ImGui::EndDisabled();

    ImGui::EndDisabled();

    // Andamento do take: onde a reprodução está, e quanto ele dura.
    ImGui::SameLine();
    const float take = static_cast<float>(looper.takeSeconds());
    const float fraction = state == DiLooper::State::Playing && take > 0.0f
                               ? static_cast<float>(looper.playheadSeconds()) / take : 0.0f;
    std::string overlay;
    switch (state)
    {
        case DiLooper::State::Empty:
            overlay = running ? "grave a guitarra seca" : "ligue o audio para gravar";
            break;
        case DiLooper::State::Recording:
            overlay = "gravando... toque o riff";
            break;
        case DiLooper::State::Ready:
            overlay = "take de " + formatClockTenths(take) + " pronto";
            break;
        case DiLooper::State::Playing:
            overlay = formatClockTenths(looper.playheadSeconds()) + " / " + formatClockTenths(take);
            break;
    }
    // O que vem depois da barra (Loop, Descartar, "espaco") medido de
    // verdade: com a fonte de 19px, o palpite antigo de 170px empurrava
    // o Descartar para fora da faixa.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float tailWidth = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize("Loop").x
                          + ImGui::CalcTextSize("Descartar").x + 2.0f * style.FramePadding.x
                          + ImGui::CalcTextSize("espaco").x + 3.0f * style.ItemSpacing.x + 4.0f;
    ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f),
                       ImVec2(std::max(120.0f, ImGui::GetContentRegionAvail().x - tailWidth), 0.0f),
                       overlay.c_str());

    ImGui::SameLine();
    bool loop = looper.loop();
    if (ImGui::Checkbox("Loop##diLoopCheck", &loop))
        looper.setLoop(loop);

    ImGui::SameLine();
    ImGui::BeginDisabled(!hasTake || !running);
    if (ImGui::SmallButton("Descartar##diClear"))
        looper.clear();
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextDisabled("espaco");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Espaco toca e para o take. Enquanto ele toca, a guitarra ao vivo fica muda.");

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::drawSignalChain()
{
    const ModuleChain& chain = m_engine.chain();
    if (m_selectedItem >= m_chainItems.size())
        m_selectedItem = m_chainItems.empty() ? kNoSelection : 0;

    // Trechos paralelos (Split ... Merge) são desenhados empilhados: uma
    // coluna com o marcador de cada caminho, os caminhos um embaixo do
    // outro, e o Merge de volta na linha principal. A faixa cresce para
    // caber o trecho com mais caminhos.
    const std::vector<ParallelSection> sections = parallelSections();
    std::size_t maxLanes = 1;
    for (const ParallelSection& section : sections)
        maxLanes = std::max(maxLanes, section.heads.size());

    auto longestLane = [](const ParallelSection& section) {
        std::size_t longest = 0;
        for (std::size_t lane = 0; lane < section.heads.size(); ++lane)
            longest = std::max(longest, section.laneEnd(lane) - section.laneBegin(lane));
        return longest;
    };

    const float laneStep = kSignalCardHeight + kSignalLaneGap;
    const float chainHeight = signalChainHeight();

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 10.0f));
    ImGui::BeginChild("##signalChain", ImVec2(0.0f, chainHeight), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    trackedCaps("Signal chain", kVintageGold, m_brandFont);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", m_currentPresetName.empty() ? "sem preset" : m_currentPresetName.c_str());
    ImGui::SameLine(0.0f, 40.0f);
    drawGroupControls();

    if (m_engine.rigBusy())
    {
        ImGui::SameLine();
        ImGui::TextColored(kVintageGold, "Trocando rig...");
    }

    // Colunas da linha: um item comum ocupa uma; um trecho paralelo ocupa
    // a dos marcadores, a do caminho mais longo e a do Merge.
    float columns = 0.0f;
    {
        std::size_t s = 0;
        for (std::size_t i = 0; i < m_chainItems.size();)
        {
            if (s < sections.size() && sections[s].heads.front() == i)
            {
                columns += 2.0f + static_cast<float>(longestLane(sections[s]));
                i = sections[s].merge + 1;
                ++s;
            }
            else
            {
                columns += 1.0f;
                ++i;
            }
        }
    }

    // Tudo na linha é posicionado à mão: IN, slots de inserção, cards e
    // OUT. A escala sai da largura e da altura disponíveis, para nunca
    // precisar de scroll; quanto mais itens, menores as miniaturas.
    const float inWidth = ImGui::CalcTextSize("IN").x + 8.0f;
    const float outWidth = ImGui::CalcTextSize("OUT").x + 8.0f;
    const float available = ImGui::GetContentRegionAvail().x - inWidth - outWidth;
    const float naturalWidth = columns * kSignalCardWidth + (columns + 1.0f) * kSignalSlotWidth;
    const float rowHeight = ImGui::GetContentRegionAvail().y;
    const float naturalHeight = kSignalCardHeight + static_cast<float>(maxLanes - 1) * laneStep;
    const float scale = std::clamp(std::min(available / naturalWidth, rowHeight / naturalHeight),
                                   kSignalMinScale, 1.0f);

    const float cardWidth = kSignalCardWidth * scale;
    const float cardHeight = kSignalCardHeight * scale;
    const float slotWidth = kSignalSlotWidth * scale;

    const ImVec2 rowStart = ImGui::GetCursorScreenPos();
    const float mainTop = rowStart.y + std::max(0.0f, (rowHeight - cardHeight) * 0.5f);
    // O cabo passa na altura do meio da miniatura.
    auto wireYFor = [&](float top) { return top + (10.0f + kSignalThumbHeight * 0.5f) * scale; };
    const float mainWire = wireYFor(mainTop);
    const float rowEnd = rowStart.x + inWidth + naturalWidth * scale + outWidth;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImU32 wireColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    auto wire = [&](float x0, float y0, float x1, float y1) {
        drawList->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), wireColor, 1.0f);
    };

    const float textHeight = ImGui::GetTextLineHeight();
    drawList->AddText(ImVec2(rowStart.x, mainWire - textHeight * 0.5f), wireColor, "IN");
    drawList->AddText(ImVec2(rowEnd - outWidth + 8.0f, mainWire - textHeight * 0.5f), wireColor, "OUT");

    std::string droppedGearId;
    std::size_t dropIndex = kNoSelection;
    std::size_t draggedItem = kNoSelection;

    // Um ponto de inserção: soltar aqui insere no índice insertionIndex da
    // lista plana. Dentro de um caminho é o mesmo índice — o caminho é só
    // uma faixa da lista.
    auto drawDropSlot = [&](std::size_t insertionIndex, float x, float top) {
        ImGui::SetCursorScreenPos(ImVec2(x, top));
        ImGui::PushID(static_cast<int>(insertionIndex));

        ImGui::InvisibleButton("##insert", ImVec2(slotWidth, cardHeight));
        const bool hovered = ImGui::IsItemHovered()
                             || (ImGui::GetDragDropPayload() != nullptr
                                 && ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()));
        if (hovered)
        {
            const float centerX = x + slotWidth * 0.5f;
            drawList->AddLine(ImVec2(centerX, top + 4.0f), ImVec2(centerX, top + cardHeight - 4.0f),
                              ImGui::GetColorU32(kAccentColor), 2.0f);
        }

        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kGearDragPayload))
            {
                droppedGearId = static_cast<const char*>(payload->Data);
                dropIndex = insertionIndex;
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kChainItemDragPayload))
            {
                if (payload->DataSize == static_cast<int>(sizeof(std::size_t)))
                {
                    draggedItem = *static_cast<const std::size_t*>(payload->Data);
                    dropIndex = insertionIndex;
                }
            }
            ImGui::EndDragDropTarget();
        }

        ImGui::PopID();
    };

    // Marcadores de caminho não oferecem arraste: mover só o Merge
    // desmontaria o trecho (ver moveChainItem()).
    auto drawCard = [&](std::size_t i, float x, float top, bool draggable) {
        const ChainItem& item = m_chainItems[i];
        const GearModel* model = item.gearId.empty() ? nullptr : m_library.find(item.gearId);
        const char* rawName = item.firstModule < chain.size() ? chain.moduleAt(item.firstModule).name() : "Modulo";
        const std::string title = model != nullptr ? model->name : rawName;
        const SignalCardKind kind = model != nullptr ? signalCardKind(model->category)
                                                     : SignalCardKind::Module;

        const GearSkin* skin = model != nullptr ? findGearSkin(model->id) : nullptr;
        const GearTextures* textures = skin != nullptr ? gearTextures(*skin) : nullptr;

        ImGui::SetCursorScreenPos(ImVec2(x, top));
        ImGui::PushID(static_cast<int>(i));
        if (signalCard("##item", title, kind, colorForModuleName(title.c_str(), false),
                       m_selectedItem == i, scale, textures != nullptr ? textures->body : nullptr,
                       textures != nullptr ? textures->bodyWidth / textures->bodyHeight : 1.0f))
            m_selectedItem = i;

        // As letras dos grupos do item no canto da miniatura, para ver de
        // relance o que um footswitch de grupo vai acionar.
        if (item.groups != 0)
        {
            const std::string letters = pedal_groups::toLetters(item.groups);
            const ImVec2 cardMax = ImGui::GetItemRectMax();
            const ImVec2 cardMin = ImGui::GetItemRectMin();
            const ImVec2 textSize = ImGui::CalcTextSize(letters.c_str());
            const ImVec2 tagMin(cardMax.x - textSize.x - 8.0f, cardMin.y + 2.0f);
            const ImVec2 tagMax(cardMax.x - 2.0f, cardMin.y + textSize.y + 4.0f);
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(tagMin, tagMax, ImGui::GetColorU32(kVintageGold), 3.0f);
            drawList->AddText(ImVec2(tagMin.x + 3.0f, tagMin.y + 1.0f), ImGui::GetColorU32(kCharcoal),
                              letters.c_str());
        }

        if (draggable && ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(kChainItemDragPayload, &i, sizeof(i));
            ImGui::Text("Mover %s", title.c_str());
            ImGui::EndDragDropSource();
        }
        ImGui::PopID();
    };

    float x = rowStart.x + inWidth;
    // De onde o próximo pedaço do cabo principal parte.
    float mainWireFrom = x - 4.0f;
    drawDropSlot(0, x, mainTop);
    x += slotWidth;

    std::size_t s = 0;
    for (std::size_t i = 0; i < m_chainItems.size();)
    {
        if (s < sections.size() && sections[s].heads.front() == i)
        {
            const ParallelSection& section = sections[s];
            const std::size_t lanes = section.heads.size();
            const float sectionX = x;
            const float mergeX = sectionX + static_cast<float>(1 + longestLane(section)) * (cardWidth + slotWidth);
            const float splitJoinX = sectionX - slotWidth * 0.5f;
            const float mergeJoinX = mergeX - slotWidth * 0.5f;

            // O cabo principal chega no ponto de divisão; dali, uma vertical
            // abre os caminhos, e outra os junta antes do Merge.
            wire(mainWireFrom, mainWire, splitJoinX, mainWire);

            float firstLaneWire = mainWire;
            float lastLaneWire = mainWire;
            for (std::size_t lane = 0; lane < lanes; ++lane)
            {
                const float offset = static_cast<float>(lane) - static_cast<float>(lanes - 1) * 0.5f;
                const float top = mainTop + offset * laneStep * scale;
                const float laneWire = wireYFor(top);
                if (lane == 0)
                    firstLaneWire = laneWire;
                lastLaneWire = laneWire;

                wire(splitJoinX, laneWire, mergeJoinX, laneWire);

                float laneX = sectionX;
                drawCard(section.heads[lane], laneX, top, false);
                laneX += cardWidth;
                drawDropSlot(section.laneBegin(lane), laneX, top);
                laneX += slotWidth;

                for (std::size_t k = section.laneBegin(lane); k < section.laneEnd(lane); ++k)
                {
                    drawCard(k, laneX, top, true);
                    laneX += cardWidth;
                    drawDropSlot(k + 1, laneX, top);
                    laneX += slotWidth;
                }
            }
            wire(splitJoinX, firstLaneWire, splitJoinX, lastLaneWire);
            wire(mergeJoinX, firstLaneWire, mergeJoinX, lastLaneWire);
            wire(mergeJoinX, mainWire, mergeX, mainWire);

            drawCard(section.merge, mergeX, mainTop, false);
            x = mergeX + cardWidth;
            mainWireFrom = x;
            drawDropSlot(section.merge + 1, x, mainTop);
            x += slotWidth;

            i = section.merge + 1;
            ++s;
            continue;
        }

        drawCard(i, x, mainTop, true);
        x += cardWidth;
        drawDropSlot(i + 1, x, mainTop);
        x += slotWidth;
        ++i;
    }

    wire(mainWireFrom, mainWire, rowEnd - outWidth + 4.0f, mainWire);

    if (m_chainItems.empty())
    {
        const char* hint = "Cadeia vazia: arraste um equipamento da biblioteca para cá.";
        drawList->AddText(ImVec2(rowStart.x + inWidth + slotWidth + 12.0f, mainWire - textHeight - 6.0f),
                          wireColor, hint);
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    if (!droppedGearId.empty() && dropIndex != kNoSelection)
        insertGearAt(droppedGearId, dropIndex);
    else if (draggedItem != kNoSelection && dropIndex != kNoSelection)
        moveChainItem(draggedItem, dropIndex);
}

void DesktopUI::drawSelectedEquipmentEditor()
{
    const ModuleChain& chain = m_engine.chain();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 16.0f));
    // Deixa embaixo o espaço da barra do loop de DI e da signal chain, que
    // vêm depois do editor. A cadeia cresce com os caminhos paralelos, por
    // isso a altura dela é calculada, não uma constante.
    const float editorHeight = std::max(160.0f, ImGui::GetContentRegionAvail().y - signalChainHeight()
                                                     - routingMixerHeight()
                                                     - kDiLoopStripHeight
                                                     - 3.0f * ImGui::GetStyle().ItemSpacing.y);
    ImGui::BeginChild("##selectedEditor", ImVec2(0.0f, editorHeight), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_HorizontalScrollbar);

    trackedCaps("Equipamento", kVintageGold, m_brandFont);
    {
        // Detalhe da marca no canto do editor.
        const ImVec2 windowMin = ImGui::GetWindowPos();
        drawBrandStripes(ImGui::GetWindowDrawList(),
                         ImVec2(windowMin.x + ImGui::GetWindowWidth() - 180.0f, windowMin.y + 18.0f), 12.0f,
                         ImGui::GetColorU32(ImVec4(kVintageGold.x, kVintageGold.y, kVintageGold.z, 0.55f)));
    }
    bool removeSelected = false;
    if (m_selectedItem < m_chainItems.size())
    {
        // Alinhado à direita pela largura real do botão; um valor fixo
        // menor que ele empurrava o conteúdo e abria um scroll horizontal.
        const float removeWidth = ImGui::CalcTextSize("Remover").x + ImGui::GetStyle().FramePadding.x * 2.0f;
        ImGui::SameLine(0.0f, 24.0f);
        drawGroupMembership(m_selectedItem);
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - removeWidth);
        if (ImGui::SmallButton("Remover"))
            removeSelected = true;
    }
    ImGui::Separator();
    ImGui::Spacing();

    if (m_selectedItem < m_chainItems.size())
    {
        const ChainItem& segment = m_chainItems[m_selectedItem];
        const GearModel* model = m_library.find(segment.gearId);
        const bool raw = model == nullptr || model->controls.empty()
                         || m_expandedSegments.count(m_selectedItem) != 0;

        const bool ironheart = model != nullptr && (model->id == "amp.ironheart-120"
            || model->id == "amp.ironheart-preamp" || model->id == "rack.ironheart-master");
        if (ironheart)
        {
            ImGui::PushID(static_cast<int>(m_selectedItem));
            drawIronheartPanel(m_selectedItem, *model);
            ImGui::PopID();
        }
        else if (raw)
        {
            if (model != nullptr && !model->controls.empty())
            {
                if (ImGui::Button("Voltar ao painel"))
                    m_expandedSegments.erase(m_selectedItem);
                ImGui::Spacing();
            }

            for (std::size_t k = 0; k < segment.moduleCount; ++k)
            {
                const std::size_t moduleIndex = segment.firstModule + k;
                if (moduleIndex >= chain.size())
                    break;
                ImGui::PushID(static_cast<int>(moduleIndex));
                drawPedal(moduleIndex, firstFlatIndexForModule(moduleIndex));
                ImGui::PopID();
                if (k + 1 < segment.moduleCount)
                    ImGui::SameLine();
            }
        }
        else
        {
            // Com imagens, a skin; sem, o painel vetorial.
            const GearSkin* skin = findGearSkin(model->id);
            const GearTextures* textures = skin != nullptr ? gearTextures(*skin) : nullptr;

            const float width = textures != nullptr ? skin->displayWidth : gearPanelWidth(*model);
            if (width < ImGui::GetContentRegionAvail().x)
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - width) * 0.5f);
            ImGui::PushID(static_cast<int>(m_selectedItem));
            if (textures != nullptr)
                drawSkinnedGear(m_selectedItem, *model, *skin, *textures);
            else
                drawGearPanel(m_selectedItem, *model);
            ImGui::PopID();
        }
        drawOversampling(m_selectedItem);
        drawSecondMicrophone(m_selectedItem);
        const auto* nam = segment.firstModule < chain.size()
            ? dynamic_cast<const NamModel*>(&chain.moduleAt(segment.firstModule)) : nullptr;
        if (nam != nullptr)
        {
            ImGui::Spacing();
            if (nam->modelPath().empty())
                ImGui::TextDisabled("Nenhum modelo .nam carregado (sinal direto).");
            else
                ImGui::TextWrapped("Modelo: %s", nam->modelPath().c_str());
            drawNamDiagnostics(*nam);
            if (ImGui::Button("Escolher modelo .nam..."))
                openNamModelDialog(m_selectedItem);
        }
    }
    else
    {
        ImGui::TextDisabled("Selecione uma miniatura na cadeia para editar o equipamento.");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    if (removeSelected)
        removeChainItem(m_selectedItem);
}

void DesktopUI::drawPedalboardWorkspace()
{
    const float mainWidth = std::max(360.0f, ImGui::GetContentRegionAvail().x - kBrowserWidth
                                              - ImGui::GetStyle().ItemSpacing.x);
    ImGui::BeginChild("##pedalboardMain", ImVec2(mainWidth, 0.0f));
    ImGui::PushID(m_rigGeneration);
    ImGui::BeginDisabled(m_engine.rigBusy());
    drawSelectedEquipmentEditor();
    ImGui::EndDisabled();
    ImGui::PopID();
    drawDiLoopStrip();
    ImGui::PushID(m_rigGeneration);
    ImGui::BeginDisabled(m_engine.rigBusy());
    drawSignalChain();
    drawRoutingMixer();
    ImGui::EndDisabled();
    ImGui::PopID();
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 12.0f));
    ImGui::BeginChild("##browser", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    drawGearBrowser();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::drawPracticeTimeline()
{
    PracticeSession& session = m_engine.practiceSession();
    const double rate = m_engine.sampleRate() > 0.0 ? m_engine.sampleRate() : m_sampleRate;
    const std::uint64_t length = session.hasBackingTrack() ? session.backingTrackLengthSamples() : 0;
    const std::uint64_t position = session.positionSamples();

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    // O relógio fica na linha de título (antes era uma linha própria
    // embaixo da caixa): são 30px a mais para o afinador e o gravador.
    ImGui::BeginChild("##practiceTimeline", ImVec2(0.0f, 160.0f), ImGuiChildFlags_Borders);

    const auto seconds = [rate](std::uint64_t samples) { return static_cast<double>(samples) / rate; };
    ImGui::TextUnformatted("Timeline de pratica");
    ImGui::SameLine();
    ImGui::TextColored(kVintageGold, "%s / %s", formatClock(seconds(position)).c_str(),
                       length > 0 ? formatClock(seconds(length)).c_str() : "00:00");
    ImGui::SameLine();
    // O nome da faixa vai aqui, na linha de título, e não na calha à
    // esquerda das trilhas, onde um nome longo invadia a trilha.
    if (m_backingTrackPath.empty())
        ImGui::TextDisabled("clique na faixa para escolher onde marcar A e B");
    else
        ImGui::TextDisabled("%s", std::filesystem::path(m_backingTrackPath).filename().string().c_str());

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, 106.0f);
    ImGui::InvisibleButton("##timeline", size);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Clique para mover a posicao; depois use Marcar inicio (A) ou Marcar fim (B).");
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + size.x, origin.y + size.y);

    drawList->AddRectFilled(origin, end, ImGui::GetColorU32(kSurfaceRaised), 6.0f);
    drawList->AddRect(origin, end, ImGui::GetColorU32(ImGuiCol_Separator), 6.0f);
    drawList->AddText(ImVec2(origin.x + 12.0f, origin.y + 24.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                      "BACKING TRACK");
    drawList->AddText(ImVec2(origin.x + 12.0f, origin.y + 72.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                      "LOOP A/B");

    // A trilha começa depois do rótulo mais largo, medido na fonte atual:
    // os 132px fixos de antes ficavam embaixo do "BACKING TRACK" a 19px.
    const float laneLeft = origin.x + 12.0f + ImGui::CalcTextSize("BACKING TRACK").x + 20.0f;
    const float laneRight = end.x - 16.0f;
    drawList->AddLine(ImVec2(laneLeft, origin.y + 33.0f), ImVec2(laneRight, origin.y + 33.0f),
                      ImGui::GetColorU32(ImGuiCol_Separator), 12.0f);
    drawList->AddLine(ImVec2(laneLeft, origin.y + 82.0f), ImVec2(laneRight, origin.y + 82.0f),
                      ImGui::GetColorU32(ImGuiCol_Separator), 8.0f);

    if (length > 0 && laneRight > laneLeft)
    {
        const float progress = std::clamp(static_cast<float>(position) / static_cast<float>(length), 0.0f, 1.0f);
        const float playheadX = laneLeft + (laneRight - laneLeft) * progress;
        drawList->AddLine(ImVec2(playheadX, origin.y + 18.0f), ImVec2(playheadX, end.y - 10.0f),
                          ImGui::GetColorU32(kAccentColor), 2.0f);

        if (m_loopASet)
        {
            const float loopA = std::clamp(static_cast<float>(m_loopStart) / static_cast<float>(length), 0.0f, 1.0f);
            const float pointA = laneLeft + (laneRight - laneLeft) * loopA;
            if (m_loopEnd > m_loopStart)
            {
                const float loopB = std::clamp(static_cast<float>(m_loopEnd) / static_cast<float>(length), 0.0f, 1.0f);
                const float pointB = laneLeft + (laneRight - laneLeft) * loopB;
                drawList->AddRectFilled(ImVec2(pointA, origin.y + 76.0f),
                                        ImVec2(pointB, origin.y + 88.0f),
                                        ImGui::GetColorU32(kAccentColor), 3.0f);
                drawList->AddLine(ImVec2(pointB, origin.y + 69.0f), ImVec2(pointB, origin.y + 97.0f),
                                  ImGui::GetColorU32(kAccentColor), 2.0f);
                drawList->AddText(ImVec2(pointB + 3.0f, origin.y + 88.0f),
                                  ImGui::GetColorU32(kAccentColor), "B");
            }
            drawList->AddLine(ImVec2(pointA, origin.y + 69.0f), ImVec2(pointA, origin.y + 97.0f),
                              ImGui::GetColorU32(kAccentColor), 2.0f);
            drawList->AddText(ImVec2(pointA + 3.0f, origin.y + 88.0f),
                              ImGui::GetColorU32(kAccentColor), "A");
        }

        if (ImGui::IsItemClicked())
        {
            const float clicked = std::clamp((ImGui::GetIO().MousePos.x - laneLeft) / (laneRight - laneLeft), 0.0f, 1.0f);
            session.seek(static_cast<std::uint64_t>(clicked * static_cast<float>(length)));
        }
    }
    else
    {
        drawList->AddText(ImVec2(laneLeft + 8.0f, origin.y + 42.0f), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                          "carregue uma faixa para usar a agulha e o scrub");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::drawPracticeWorkspace()
{
    drawPracticeTimeline();
    ImGui::Spacing();

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float controlsWidth = ImGui::GetContentRegionAvail().x * 0.62f;

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    ImGui::BeginChild("##practiceControls", ImVec2(controlsWidth, 0.0f), ImGuiChildFlags_Borders);
    drawPracticePanel();
    ImGui::EndChild();

    ImGui::SameLine(0.0f, spacing);
    ImGui::BeginChild("##practiceTools", ImVec2(0.0f, 0.0f));
    // O afinador tinha 255px fixos e, numa tela de 768px, deixava o
    // gravador com uma fresta de 60px. Agora divide a coluna com ele.
    const float tunerHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.6f, 200.0f, 255.0f);
    ImGui::BeginChild("##practiceTuner", ImVec2(0.0f, tunerHeight), ImGuiChildFlags_Borders);
    drawTunerPanel();
    ImGui::EndChild();
    ImGui::Spacing();
    ImGui::BeginChild("##practiceRecorder", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    drawRecorderPanel();
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

void DesktopUI::drawFrame()
{
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);

    ImGui::Begin("IbiFX", nullptr,
                  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse
                      | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);

    // Sem gestos pendentes, reflita também as mudanças feitas pelo MIDI.
    if (m_engine.chain().pendingCommandCount() == 0)
        captureTargets();

    if (m_workspace == Workspace::Pedalboard && !ImGui::GetIO().WantTextInput
        && !ImGui::GetIO().KeyMods && !ImGui::IsAnyItemActive()
        && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
    {
        for (std::size_t i = 0; i < m_scenes.size(); ++i)
            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false))
                recallScene(i);
    }
#ifdef __APPLE__
    if (auto index = scene::program(m_scenes, m_sceneMidi.poll()))
        recallScene(*index);
#endif

    drawWorkspaceHeader();
    ImGui::Spacing();

    // Espaço toca/para o loop de DI, como num DAW. Só na pedaleira (é lá que
    // se timbra) e nunca enquanto se digita: WantTextInput fica ligado com
    // um campo de texto ativo, como o nome do preset.
    if (m_workspace == Workspace::Pedalboard && !ImGui::GetIO().WantTextInput
        && ImGui::IsKeyPressed(ImGuiKey_Space, false))
        m_engine.diLooper().togglePlay();

    // As teclas dos grupos valem nas duas áreas: tocar junto com a backing
    // track no Practice é justamente quando se quer ligar o "solo".
    handleGroupKeys();

    if (m_workspace == Workspace::Pedalboard)
        drawPedalboardWorkspace();
    else
        drawPracticeWorkspace();

    ImGui::End();
}

int DesktopUI::run(AudioDevice::Mode mode, double sampleRate, int blockSize)
{
    // Configuração de partida e recuperação do dispositivo.
    m_mode = mode;
    m_sampleRate = sampleRate;
    m_blockSize = blockSize;

    // A janela abre com o afinador e o metrônomo desligados, e o estado do
    // engine precisa bater com o dos checkboxes desde o primeiro quadro.
    m_engine.setTunerEnabled(m_tunerOn);
    m_engine.setTunerMuted(m_tunerMuted);
    m_engine.practiceSession().setMetronomeEnabled(m_metronomeOn);
    m_engine.practiceSession().setBpm(m_bpm);

    if (!initWindow())
    {
        shutdownWindow();
        return 1;
    }

    if (!startAudio())
        std::cerr << "erro: " << m_audioStartError << "\n";

    captureTargets();
    refreshPresetList();

    // 30 fps é suficiente para uma UI de pedais e deixa mais CPU para a
    // thread de áudio — especialmente em máquinas com poucos núcleos.
    constexpr Uint64 kFrameNs = 1'000'000'000ULL / 30;

    while (!m_quit)
    {
        const Uint64 frameStart = SDL_GetTicksNS();

        // Nunca invalide referências de um editor no meio do desenho.
        if (auto result = m_engine.pollRig()) finishChange(std::move(*result));

        SDL_Event event;

        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_QUIT)
                m_quit = true;

            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                event.window.windowID == SDL_GetWindowID(m_window))
                m_quit = true;

            // Arquivos arrastados vão para o editor correspondente.
            if (event.type == SDL_EVENT_DROP_FILE && event.drop.data != nullptr)
            {
                const std::filesystem::path dropped(event.drop.data);
                if (dropped.extension() == ".nam")
                    loadNamModel(dropped.string(), m_selectedItem);
                else
                    importImpulseResponse(event.drop.data);
            }
        }

        // Resposta do seletor de arquivos, se chegou uma desde o último
        // quadro — ver openImpulseResponseDialog().
        std::string chosenIr;
        {
            const std::lock_guard<std::mutex> lock(m_pendingIrMutex);
            chosenIr.swap(m_pendingIrPath);
        }

        if (!chosenIr.empty())
            importImpulseResponse(chosenIr);

        std::string chosenNam;
        std::size_t chosenNamItem = kNoSelection;
        {
            const std::lock_guard<std::mutex> lock(m_pendingNamMutex);
            chosenNam.swap(m_pendingNamPath);
            if (m_pendingNamGeneration == m_rigGeneration) chosenNamItem = m_pendingNamItem;
            m_pendingNamItem = kNoSelection;
        }
        if (!chosenNam.empty())
            loadNamModel(chosenNam, chosenNamItem);

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        drawFrame();

        ImGui::Render();
        SDL_SetRenderDrawColor(m_renderer, 17, 19, 21, 255);   // Charcoal
        SDL_RenderClear(m_renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), m_renderer);
        SDL_RenderPresent(m_renderer);

        // Dorme o tempo restante do frame para não queimar CPU em busy-wait.
        const Uint64 elapsed = SDL_GetTicksNS() - frameStart;
        if (elapsed < kFrameNs)
            SDL_DelayNS(kFrameNs - elapsed);
    }

    // Fechar a janela no meio de uma gravação não pode perder o arquivo.
    stopAllRecordings();

    m_engine.stop();
    shutdownWindow();

    return m_audioStartError.empty() ? 0 : 1;
}
