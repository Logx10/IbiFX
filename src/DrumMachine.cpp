#include "DrumMachine.h"

#include <algorithm>
#include <array>
#include <cmath>

// Porte do DrumSynth do SoundCraft (drums.rs) — ver o cabeçalho.

namespace
{
constexpr double kPi = 3.141592653589793;
constexpr float kTwoPi = 6.2831853f;

// --- Pedaços portados de util.rs -------------------------------------

float saneSampleRate(double sampleRate)
{
    if (std::isfinite(sampleRate) && sampleRate >= 1000.0)
        return static_cast<float>(std::min(sampleRate, 1536000.0));
    return 48000.0f;
}

float msToSamples(float ms, float sampleRate)
{
    const float s = ms * 0.001f * sampleRate;
    return std::isfinite(s) ? std::max(s, 0.0f) : 0.0f;
}

// Zera denormais e valores não finitos.
inline float flush(float x)
{
    const float a = std::fabs(x);
    return (a > 1.0e-25f && a < INFINITY) ? x : 0.0f;
}

// xorshift32: ruído branco barato e determinístico.
struct Rng
{
    std::uint32_t state = 0x9E3779B9u;

    explicit Rng(std::uint32_t seed = 1) : state(seed == 0 ? 0x9E3779B9u : seed) {}

    std::uint32_t nextU32()
    {
        std::uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    // Uniforme em -1..1.
    float bipolar() { return static_cast<float>(nextU32() >> 8) * (2.0f / 16777216.0f) - 1.0f; }
};

// --- Pedaço portado de biquad.rs -------------------------------------

enum class FilterType
{
    LowPass,
    HighPass,
    BandPass
};

// Biquad RBJ em forma direta transposta II. Começa como identidade.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    static Biquad design(FilterType type, float freq, float q, float sampleRate)
    {
        const double sr = saneSampleRate(sampleRate);
        const double f = std::isfinite(freq) ? std::clamp(static_cast<double>(freq), 1.0, sr * 0.49) : 1000.0;
        const double qq = std::isfinite(q) ? std::clamp(static_cast<double>(q), 0.025, 100.0) : 0.7071067811865476;
        const double w0 = 2.0 * kPi * f / sr;
        const double sw = std::sin(w0);
        const double cw = std::cos(w0);
        const double alpha = sw / (2.0 * qq);

        double nb0 = 0.0, nb1 = 0.0, nb2 = 0.0;
        switch (type)
        {
        case FilterType::LowPass:
            nb0 = (1.0 - cw) / 2.0; nb1 = 1.0 - cw; nb2 = (1.0 - cw) / 2.0;
            break;
        case FilterType::HighPass:
            nb0 = (1.0 + cw) / 2.0; nb1 = -(1.0 + cw); nb2 = (1.0 + cw) / 2.0;
            break;
        case FilterType::BandPass:
            nb0 = alpha; nb1 = 0.0; nb2 = -alpha;
            break;
        }
        const double a0 = 1.0 + alpha;

        Biquad b;
        b.b0 = static_cast<float>(nb0 / a0);
        b.b1 = static_cast<float>(nb1 / a0);
        b.b2 = static_cast<float>(nb2 / a0);
        b.a1 = static_cast<float>(-2.0 * cw / a0);
        b.a2 = static_cast<float>((1.0 - alpha) / a0);

        if (!(std::isfinite(b.b0) && std::isfinite(b.b1) && std::isfinite(b.b2)
              && std::isfinite(b.a1) && std::isfinite(b.a2)))
            return Biquad{};
        return b;
    }

    float process(float x)
    {
        const float y = b0 * x + z1;
        z1 = flush(b1 * x - a1 * y + z2);
        z2 = flush(b2 * x - a2 * y);
        if (std::isfinite(y))
            return y;
        z1 = 0.0f;
        z2 = 0.0f;
        return 0.0f;
    }
};

// Coeficiente que cai 60 dB em `ms`.
float decay60(float ms, float sampleRate)
{
    return std::exp(std::log(0.001f) / std::max(msToSamples(ms, sampleRate), 1.0f));
}

// --- Constantes do kit (padrões dos parâmetros do drums.rs) ----------

constexpr std::size_t kVoiceCount = 24;
constexpr float kOff = 1.0e-4f;
constexpr std::array<float, 6> kMetal{263.0f, 400.0f, 421.0f, 474.0f, 587.0f, 845.0f};

constexpr float kKickDecayMs = 450.0f;
constexpr float kSnareSnappy = 0.60f;
constexpr float kSnareDecayMs = 220.0f;
constexpr float kHatDecayMs = 80.0f;
constexpr float kOpenHatDecayMs = 600.0f;
constexpr float kTomDecayMs = 500.0f;
constexpr float kCymbalDecayMs = 2000.0f;
// Afinações em 0 semitom: multiplicador 1.

// "level" padrão do original (-6 dB) e o 0,5 fixo da soma das vozes. Sem
// ganho extra: com os padrões abaixo, em volume 1, os picos já ficam entre
// -10 e -5 dBFS (o Metal, com bumbo duplo e prato, é o mais alto).
constexpr float kOriginalLevel = 0.5f;
constexpr float kVoiceSumGain = 0.5f;

// --- Instrumentos ----------------------------------------------------

enum Instrument
{
    kKick,
    kSnare,
    kClap,
    kClosedHat,
    kOpenHat,
    kTomHigh,
    kTomMid,
    kTomLow,
    kTomFloor,
    kCrash,
    kRide,
    kInstrumentCount
};

enum class Kind
{
    None,
    Kick,
    Snare,
    Clap,
    ClosedHat,
    OpenHat,
    Tom,
    Crash,
    Ride
};

// --- Padrões ---------------------------------------------------------
//
// Uma linha por instrumento, um caractere por passo. '|' só separa os
// tempos para leitura e é ignorado.
//   X acento  x normal  o fraco  g ghost note  . pausa

struct Pattern
{
    const char* name;
    int stepsPerBeat;
    int bars;
    std::array<const char*, kInstrumentCount> lanes;
};

constexpr const char* kNone = nullptr;

constexpr std::array<Pattern, 6> kPatterns{{
    // Rock: colcheias no chimbal, caixa no 2 e 4, bumbo no 1, 3 e "e" do
    // 3; chimbal abre no fim do segundo compasso.
    {"Rock", 4, 2, {
        /* bumbo  */ "X...|....|X.x.|....|X...|....|X.x.|...x",
        /* caixa  */ "....|X..g|....|X...|....|X..g|....|X..g",
        /* palma  */ kNone,
        /* chimbal*/ "X.x.|X.x.|X.x.|X.x.|X.x.|X.x.|X.x.|X...",
        /* aberto */ "....|....|....|....|....|....|....|..x.",
        kNone, kNone, kNone, kNone, kNone, kNone}},

    // Pop: bumbo antecipando o 3, caixa com palma por baixo, chimbal em
    // semicolcheias com dinâmica.
    {"Pop", 4, 2, {
        /* bumbo  */ "X...|...x|X...|....|X...|...x|X.x.|....",
        /* caixa  */ "....|X...|....|X...|....|X...|....|X...",
        /* palma  */ "....|o...|....|o...|....|o...|....|o...",
        /* chimbal*/ "xgog|xgog|xgog|xgog|xgog|xgog|xgog|xg.g",
        /* aberto */ "....|....|....|....|....|....|....|..x.",
        kNone, kNone, kNone, kNone, kNone, kNone}},

    // Blues shuffle: grade de tercinas (3 por tempo), chimbal no tempo e
    // na última tercina, caixa no 2 e 4 com ghost no meio da tercina.
    {"Blues shuffle", 3, 2, {
        /* bumbo  */ "X..|...|X..|..g|X..|...|X..|..x",
        /* caixa  */ "...|X..|...|X..|...|X..|.g.|X.g",
        /* palma  */ kNone,
        /* chimbal*/ "X.o|x.o|X.o|x.o|X.o|x.o|X.o|x.o",
        /* aberto */ kNone,
        kNone, kNone, kNone, kNone, kNone, kNone}},

    // Funk: bumbo sincopado, caixa cheia de ghost notes, chimbal em
    // semicolcheias abrindo no "e" do 3.
    {"Funk", 4, 2, {
        /* bumbo  */ "X..x|....|..X.|..x.|X..x|....|..X.|.x..",
        /* caixa  */ ".g..|X..g|.g.g|X..g|.g..|X..g|.g.g|X.gg",
        /* palma  */ kNone,
        /* chimbal*/ "Xgxg|Xgxg|Xg.g|Xgxg|Xgxg|Xgxg|Xg.g|Xgxg",
        /* aberto */ "....|....|..x.|....|....|....|..x.|....",
        kNone, kNone, kNone, kNone, kNone, kNone}},

    // Metal: bumbo duplo em semicolcheias, caixa no 2 e 4, condução em
    // semínimas, ataque no início e virada nos tons no fim.
    {"Metal", 4, 2, {
        /* bumbo  */ "Xxxx|Xxxx|Xxxx|Xxxx|Xxxx|Xxxx|Xxxx|Xxxx",
        /* caixa  */ "....|X...|....|X...|....|X...|....|....",
        /* palma  */ kNone,
        /* chimbal*/ kNone,
        /* aberto */ kNone,
        /* tom ag.*/ "....|....|....|....|....|....|....|Xx..",
        /* tom md.*/ "....|....|....|....|....|....|....|..x.",
        /* tom gr.*/ kNone,
        /* surdo  */ "....|....|....|....|....|....|....|...X",
        /* ataque */ "X...|....|....|....|....|....|....|....",
        /* conduç.*/ "....|x...|x...|x...|x...|x...|x...|x..."}},

    // Balada: meio-tempo, caixa só no 3 de cada compasso, chimbal leve em
    // colcheias.
    {"Balada", 4, 2, {
        /* bumbo  */ "X...|....|....|..x.|X...|...x|....|....",
        /* caixa  */ "....|....|X...|....|....|....|X...|...g",
        /* palma  */ kNone,
        /* chimbal*/ "o.g.|o.g.|o.g.|o.g.|o.g.|o.g.|o.g.|o.g.",
        /* aberto */ kNone,
        kNone, kNone, kNone, kNone, kNone, kNone}},
}};

constexpr int countSteps(const char* lane)
{
    int n = 0;
    for (const char* c = lane; *c != '\0'; ++c)
        if (*c != '|')
            ++n;
    return n;
}

constexpr bool patternsAreConsistent()
{
    for (const Pattern& p : kPatterns)
    {
        if (p.stepsPerBeat <= 0 || p.bars <= 0)
            return false;
        for (const char* lane : p.lanes)
            if (lane != nullptr && countSteps(lane) != p.stepsPerBeat * 4 * p.bars)
                return false;
    }
    return true;
}

static_assert(patternsAreConsistent(), "toda linha de padrão precisa ter stepsPerBeat * 4 * bars passos");

constexpr int patternLength(const Pattern& p)
{
    return p.stepsPerBeat * 4 * p.bars;
}

// Caractere do passo `step` (já reduzido ao padrão), pulando os '|'.
char laneChar(const char* lane, int step)
{
    for (const char* c = lane; *c != '\0'; ++c)
    {
        if (*c == '|')
            continue;
        if (step == 0)
            return *c;
        --step;
    }
    return '.';
}

float velocityFor(char c)
{
    switch (c)
    {
    case 'X': return 1.0f;
    case 'x': return 0.78f;
    case 'o': return 0.55f;
    case 'g': return 0.3f;
    default: return 0.0f;
    }
}

int clampStyle(int style)
{
    return std::clamp(style, 0, static_cast<int>(kPatterns.size()) - 1);
}
}

// ---------------------------------------------------------------------

struct DrumMachine::Voice
{
    Kind kind = Kind::None;
    float vel = 0.0f;
    std::size_t t = 0;
    float amp = 0.0f;
    float ampCoef = 0.0f;
    float noiseAmp = 0.0f;
    float noiseCoef = 0.0f;
    float pitchEnv = 0.0f;
    float pitchCoef = 0.0f;
    float fStart = 0.0f;
    float fEnd = 0.0f;
    float phase = 0.0f;
    std::array<float, 6> metal{};
    Biquad filt;
    Biquad filt2;
    Rng rng;
    std::uint64_t age = 0;

    explicit Voice(std::uint32_t seed = 1) : rng(seed) {}
};

namespace
{
// Uma amostra de uma voz soando, avançando os envelopes (voice_sample).
float voiceSample(auto& v, float sr, std::size_t clapGap)
{
    switch (v.kind)
    {
    case Kind::Kick:
    case Kind::Tom:
    {
        v.pitchEnv *= v.pitchCoef;
        const float f = v.fEnd + (v.fStart - v.fEnd) * v.pitchEnv;
        v.phase += f / sr;
        v.phase -= std::floor(v.phase);
        const float tone = std::sin(v.phase * kTwoPi) * v.amp;
        const float click = v.filt.process(v.rng.bipolar()) * v.noiseAmp;
        v.amp *= v.ampCoef;
        v.noiseAmp *= v.noiseCoef;
        return tone + click;
    }
    case Kind::Snare:
    {
        v.pitchEnv *= v.pitchCoef;
        const float f = v.fEnd + (v.fStart - v.fEnd) * v.pitchEnv;
        v.phase += f / sr;
        v.phase -= std::floor(v.phase);
        const float tone = std::sin(v.phase * kTwoPi) * v.amp * 0.6f;
        const float n = v.filt2.process(v.filt.process(v.rng.bipolar())) * v.noiseAmp * 0.7f;
        v.amp *= v.ampCoef;
        v.noiseAmp *= v.noiseCoef;
        return tone + n;
    }
    case Kind::Clap:
    {
        // Três rajadas rápidas e depois a cauda difusa.
        float burst = 0.0f;
        if (v.t < clapGap * 3)
        {
            if (v.t % clapGap == 0)
                v.amp = 1.0f;
            burst = v.amp;
        }
        const float env = std::max(burst, v.t >= clapGap * 2 ? v.noiseAmp * 0.6f : 0.0f);
        const float y = v.filt.process(v.rng.bipolar()) * env * 2.0f;
        v.amp *= v.ampCoef;
        if (v.t >= clapGap * 2)
            v.noiseAmp *= v.noiseCoef;
        return y;
    }
    case Kind::ClosedHat:
    case Kind::OpenHat:
    case Kind::Crash:
    case Kind::Ride:
    {
        const float scale = (v.kind == Kind::Crash || v.kind == Kind::Ride) ? 1.0f : 1.9f;
        float metal = 0.0f;
        for (std::size_t i = 0; i < kMetal.size(); ++i)
        {
            float& m = v.metal[i];
            m += kMetal[i] * scale / sr;
            m -= std::floor(m);
            metal += m < 0.5f ? 1.0f : -1.0f;
        }
        const float raw = metal / 6.0f * (1.0f - v.noiseAmp * 0.5f) + v.rng.bipolar() * v.noiseAmp;
        const float y = v.filt2.process(v.filt.process(raw)) * v.amp;
        v.amp *= v.ampCoef;
        return y;
    }
    case Kind::None:
        break;
    }
    return 0.0f;
}
}

// ---------------------------------------------------------------------

DrumMachine::DrumMachine(const MasterTransport& transport)
    : m_transport(transport)
{
    // O banco de vozes é fixo: alocado aqui, nunca no áudio.
    m_voices.resize(kVoiceCount);
    prepare(48000.0);
}

DrumMachine::~DrumMachine() = default;

void DrumMachine::prepare(double sampleRate)
{
    m_sampleRate = saneSampleRate(sampleRate);
    m_clapGap = static_cast<std::size_t>(std::max(msToSamples(11.0f, m_sampleRate), 1.0f));
    reset();
}

void DrumMachine::reset()
{
    // Semeia de novo como o construtor do original, para que a mesma
    // posição renderize sempre igual depois de um reset.
    for (std::size_t i = 0; i < m_voices.size(); ++i)
        m_voices[i] = Voice(0xBEEFu + static_cast<std::uint32_t>(i) * 977u);

    m_voiceCounter = 0;
    m_lastTriggeredStep = kNoStep;
    m_currentVolume = m_volume.load(std::memory_order_relaxed);
}

void DrumMachine::setVolume(float volume)
{
    if (!std::isfinite(volume))
        return;
    m_volume.store(std::clamp(volume, 0.0f, 1.0f), std::memory_order_relaxed);
}

float DrumMachine::volume() const
{
    return m_volume.load(std::memory_order_relaxed);
}

void DrumMachine::setStyle(int style)
{
    m_style.store(clampStyle(style), std::memory_order_relaxed);
}

int DrumMachine::style() const
{
    return m_style.load(std::memory_order_relaxed);
}

int DrumMachine::styleCount()
{
    return static_cast<int>(kPatterns.size());
}

const char* DrumMachine::styleName(int style)
{
    if (style < 0 || style >= styleCount())
        return nullptr;
    return kPatterns[static_cast<std::size_t>(style)].name;
}

void DrumMachine::trigger(int instrument, float velocity)
{
    if (velocity <= 0.0f)
        return;

    const float sr = m_sampleRate;

    Kind kind = Kind::None;
    float tomBase = 0.0f;
    switch (instrument)
    {
    case kKick: kind = Kind::Kick; break;
    case kSnare: kind = Kind::Snare; break;
    case kClap: kind = Kind::Clap; break;
    case kClosedHat: kind = Kind::ClosedHat; break;
    case kOpenHat: kind = Kind::OpenHat; break;
    case kTomHigh: kind = Kind::Tom; tomBase = 196.0f; break;
    case kTomMid: kind = Kind::Tom; tomBase = 147.0f; break;
    case kTomLow: kind = Kind::Tom; tomBase = 110.0f; break;
    case kTomFloor: kind = Kind::Tom; tomBase = 82.0f; break;
    case kCrash: kind = Kind::Crash; break;
    case kRide: kind = Kind::Ride; break;
    default: return;
    }

    // Chimbal fechado abafa o aberto.
    if (kind == Kind::ClosedHat)
    {
        const float choke = decay60(15.0f, sr);
        for (Voice& v : m_voices)
        {
            if (v.kind == Kind::OpenHat)
            {
                v.ampCoef = std::min(v.ampCoef, choke);
                v.noiseCoef = std::min(v.noiseCoef, choke);
            }
        }
    }

    ++m_voiceCounter;

    // Primeira voz livre; sem nenhuma, rouba a mais antiga.
    std::size_t idx = m_voices.size();
    for (std::size_t i = 0; i < m_voices.size(); ++i)
    {
        if (m_voices[i].kind == Kind::None)
        {
            idx = i;
            break;
        }
    }
    if (idx == m_voices.size())
    {
        idx = 0;
        for (std::size_t i = 1; i < m_voices.size(); ++i)
            if (m_voices[i].age < m_voices[idx].age)
                idx = i;
    }

    Voice& dv = m_voices[idx];
    const std::uint32_t seed = dv.rng.nextU32();
    dv = Voice(seed);
    dv.kind = kind;
    dv.vel = std::min(velocity, 1.0f);
    dv.age = m_voiceCounter;
    dv.amp = 1.0f;
    dv.pitchEnv = 1.0f;

    switch (kind)
    {
    case Kind::Kick:
        dv.fStart = 170.0f;
        dv.fEnd = 48.0f;
        dv.pitchCoef = decay60(120.0f, sr);
        dv.ampCoef = decay60(kKickDecayMs, sr);
        dv.noiseAmp = 0.5f;
        dv.noiseCoef = decay60(6.0f, sr);
        dv.filt = Biquad::design(FilterType::LowPass, 3000.0f, 0.7f, sr);
        break;
    case Kind::Snare:
        dv.fStart = 260.0f;
        dv.fEnd = 185.0f;
        dv.pitchCoef = decay60(40.0f, sr);
        dv.ampCoef = decay60(kSnareDecayMs * 0.6f, sr);
        dv.noiseAmp = 0.3f + kSnareSnappy;
        dv.noiseCoef = decay60(kSnareDecayMs, sr);
        dv.filt = Biquad::design(FilterType::HighPass, 1200.0f, 0.7f, sr);
        dv.filt2 = Biquad::design(FilterType::LowPass, 9000.0f, 0.7f, sr);
        break;
    case Kind::Clap:
        dv.amp = 0.0f;
        dv.noiseAmp = 1.0f;
        dv.noiseCoef = decay60(250.0f, sr);
        dv.ampCoef = decay60(25.0f, sr);
        dv.filt = Biquad::design(FilterType::BandPass, 1150.0f, 1.6f, sr);
        break;
    case Kind::ClosedHat:
    case Kind::OpenHat:
    case Kind::Crash:
    case Kind::Ride:
    {
        float ms = kCymbalDecayMs * 0.6f;
        float hp = 5500.0f;
        float noise = 0.25f;
        if (kind == Kind::ClosedHat) { ms = kHatDecayMs; hp = 7000.0f; noise = 0.6f; }
        else if (kind == Kind::OpenHat) { ms = kOpenHatDecayMs; hp = 6500.0f; noise = 0.6f; }
        else if (kind == Kind::Crash) { ms = kCymbalDecayMs; hp = 4500.0f; noise = 0.9f; }
        dv.ampCoef = decay60(ms, sr);
        dv.noiseAmp = noise;
        dv.noiseCoef = dv.ampCoef;
        dv.filt = Biquad::design(FilterType::HighPass, hp, 0.7f, sr);
        dv.filt2 = Biquad::design(FilterType::HighPass, hp, 0.7f, sr);
        for (std::size_t i = 0; i < dv.metal.size(); ++i)
            dv.metal[i] = static_cast<float>(i) * 0.13f;
        break;
    }
    case Kind::Tom:
        dv.fStart = tomBase * 1.6f;
        dv.fEnd = tomBase;
        dv.pitchCoef = decay60(180.0f, sr);
        dv.ampCoef = decay60(kTomDecayMs, sr);
        dv.noiseAmp = 0.15f;
        dv.noiseCoef = decay60(10.0f, sr);
        dv.filt = Biquad::design(FilterType::LowPass, 4000.0f, 0.7f, sr);
        break;
    case Kind::None:
        break;
    }
}

void DrumMachine::triggerStep(int style, std::int64_t absoluteStep)
{
    const Pattern& p = kPatterns[static_cast<std::size_t>(style)];
    const int length = patternLength(p);
    const int step = static_cast<int>((absoluteStep % length + length) % length);

    // Na ordem das linhas: o chimbal fechado vem antes do aberto, então um
    // aberto no mesmo passo não é abafado por ele.
    for (int instrument = 0; instrument < kInstrumentCount; ++instrument)
    {
        const char* lane = p.lanes[static_cast<std::size_t>(instrument)];
        if (lane != nullptr)
            trigger(instrument, velocityFor(laneChar(lane, step)));
    }
}

float DrumMachine::renderSample()
{
    const float sr = m_sampleRate;
    const std::size_t aliveNoiseWindow = static_cast<std::size_t>(sr * 0.05f);
    float out = 0.0f;

    for (Voice& v : m_voices)
    {
        if (v.kind == Kind::None)
            continue;

        const float y = voiceSample(v, sr, m_clapGap);
        ++v.t;

        const bool alive = (v.kind == Kind::Clap)
            ? (v.t < m_clapGap * 3 || v.noiseAmp > kOff)
            : (v.amp > kOff || (v.noiseAmp * v.noiseCoef > kOff && v.t < aliveNoiseWindow));
        if (!alive)
            v.kind = Kind::None;

        out += y * v.vel;
    }

    return out * kVoiceSumGain;
}

void DrumMachine::process(std::vector<float>& buffer, std::uint64_t startPositionSamples)
{
    processAt(buffer, static_cast<std::int64_t>(startPositionSamples), m_transport.isPlaying());
}

void DrumMachine::processAt(std::vector<float>& buffer, std::int64_t start, bool running)
{
    const std::size_t frames = buffer.size();
    if (frames == 0)
        return;

    const int style = clampStyle(m_style.load(std::memory_order_relaxed));
    const Pattern& pattern = kPatterns[static_cast<std::size_t>(style)];

    const float targetVolume = m_volume.load(std::memory_order_relaxed);
    const float startVolume = m_currentVolume;
    const float volumeStep = (targetVolume - startVolume) / static_cast<float>(frames);
    const float kitGain = kOriginalLevel;

    // Duração de um passo em amostras; 0 = nada a disparar neste bloco.
    const float bpm = m_transport.bpm();
    double stepLength = 0.0;
    if (running && std::isfinite(bpm) && bpm > 0.0f)
        stepLength = static_cast<double>(m_sampleRate) * 60.0 / static_cast<double>(bpm)
                   / static_cast<double>(pattern.stepsPerBeat);
    if (stepLength < 1.0)
        stepLength = 0.0;

    const double origin = m_transport.beatOriginSeconds() * static_cast<double>(m_sampleRate);
    const auto stepStart = [stepLength, origin](std::int64_t k) {
        return static_cast<std::int64_t>(std::llround(origin + static_cast<double>(k) * stepLength));
    };

    // Primeiro passo cujo início cai em startPositionSamples ou depois.
    std::int64_t nextStep = 0;
    if (stepLength > 0.0)
    {
        nextStep = static_cast<std::int64_t>(std::ceil((static_cast<double>(start) - origin) / stepLength));
        while (stepStart(nextStep - 1) >= start)
            --nextStep;
        while (stepStart(nextStep) < start)
            ++nextStep;
    }

    std::size_t i = 0;
    while (i < frames)
    {
        std::size_t segmentEnd = frames;
        bool stepHere = false;

        if (stepLength > 0.0)
        {
            const auto offset = static_cast<std::uint64_t>(stepStart(nextStep) - start);
            if (offset < frames)
            {
                segmentEnd = static_cast<std::size_t>(offset);
                stepHere = true;
            }
        }

        for (; i < segmentEnd; ++i)
        {
            const float gain = kitGain * (startVolume + volumeStep * static_cast<float>(i));
            buffer[i] += renderSample() * gain;
        }

        if (stepHere)
        {
            if (nextStep != m_lastTriggeredStep)
            {
                triggerStep(style, nextStep);
                m_lastTriggeredStep = nextStep;
            }
            ++nextStep;
        }
    }

    m_currentVolume = targetVolume;
}
