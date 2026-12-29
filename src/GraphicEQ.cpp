#include "GraphicEQ.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace
{
constexpr double kPi = 3.14159265358979323846;

// Uma oitava entre cada banda: cada frequência é o dobro da anterior.
constexpr float kFrequencies[GraphicEQ::kBandCount] = {100.0f, 200.0f, 400.0f, 800.0f,
                                                       1600.0f, 3200.0f, 6400.0f};
constexpr const char* kIds[GraphicEQ::kBandCount] = {"band100", "band200", "band400", "band800",
                                                     "band1600", "band3200", "band6400"};
constexpr const char* kLabels[GraphicEQ::kBandCount] = {"100", "200", "400", "800",
                                                        "1.6k", "3.2k", "6.4k"};

// Sinos de 1,4 oitava: com a matriz de interação, foi a largura de menor
// erro entre as testadas (Q 0,8 a 1,4). Ver o header.
constexpr double kQ = 1.0;

constexpr float kMaxGainDb = 15.0f;

// Ganho do protótipo da matriz de interação e limite dos ganhos internos.
constexpr double kPrototypeDb = 17.0;
constexpr double kMaxFilterDb = 40.0;

// O Level vem depois das sete bandas na lista de parâmetros.
constexpr std::size_t kLevelIndex = GraphicEQ::kBandCount;
constexpr std::size_t kVoiceIndex = kLevelIndex + 1;
}

GraphicEQ::GraphicEQ()
{
    for (std::size_t band = 0; band < kBandCount; ++band)
        m_parameters.emplace_back(kIds[band], kLabels[band], -kMaxGainDb, kMaxGainDb, 0.0f);

    m_parameters.emplace_back("level", "Level", -kMaxGainDb, kMaxGainDb, 0.0f);
    m_parameters.emplace_back("voice", "Voice", 0.0f, 1.0f, 0.0f);  // ausente em presets antigos: o modelo de antes
}

void GraphicEQ::setBandGain(std::size_t band, float gainDb)
{
    if (band < kBandCount)
        m_parameters[band].setValue(gainDb);
}

float GraphicEQ::bandGain(std::size_t band) const
{
    return band < kBandCount ? m_parameters[band].value() : 0.0f;
}

float GraphicEQ::bandFrequency(std::size_t band)
{
    return band < kBandCount ? kFrequencies[band] : 0.0f;
}

void GraphicEQ::setLevel(float levelDb)
{
    m_parameters[kLevelIndex].setValue(levelDb);
}

float GraphicEQ::level() const
{
    return m_parameters[kLevelIndex].value();
}

const char* GraphicEQ::name() const
{
    return "GraphicEQ";
}

void GraphicEQ::prepare(double sampleRate, int /*blockSize*/)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    // Pontos de projeto: os sete centros e os pontos geométricos entre eles.
    for (std::size_t k = 0; k < kBandCount; ++k)
    {
        m_pointOmega[2 * k] = 2.0 * kPi * kFrequencies[k] / m_sampleRate;
        if (k + 1 < kBandCount)
            m_pointOmega[2 * k + 1] = 2.0 * kPi * std::sqrt(static_cast<double>(kFrequencies[k]) * kFrequencies[k + 1])
                / m_sampleRate;
    }
    for (std::size_t band = 0; band < kBandCount; ++band)
        m_prototype[band] = bandResponse(band, kPrototypeDb);
    m_dirty = true;
    updateCoefficients();
}

void GraphicEQ::reset()
{
    for (Band& band : m_bands)
        band.x1 = band.x2 = band.y1 = band.y2 = 0.0;
}

namespace
{
struct Coefficients
{
    double b0, b1, b2, a1, a2;
};

Coefficients peaking(double frequency, double gainDb, double sampleRate, double q = kQ)
{
    const double A = std::pow(10.0, gainDb / 40.0);
    const double w0 = 2.0 * kPi * frequency / sampleRate;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double cosW0 = std::cos(w0);
    const double a0 = 1.0 + alpha / A;
    return {(1.0 + alpha * A) / a0, (-2.0 * cosW0) / a0, (1.0 - alpha * A) / a0,
            (-2.0 * cosW0) / a0, (1.0 - alpha / A) / a0};
}

// Mínimos quadrados pelas equações normais (7 x 7), com pivotamento.
template <std::size_t Rows, std::size_t Cols>
std::array<double, Cols> leastSquares(const std::array<std::array<double, Rows>, Cols>& columns,
                                      const std::array<double, Rows>& target)
{
    std::array<std::array<double, Cols + 1>, Cols> m{};
    for (std::size_t i = 0; i < Cols; ++i)
    {
        for (std::size_t j = 0; j < Cols; ++j)
            for (std::size_t r = 0; r < Rows; ++r) m[i][j] += columns[i][r] * columns[j][r];
        for (std::size_t r = 0; r < Rows; ++r) m[i][Cols] += columns[i][r] * target[r];
    }
    for (std::size_t c = 0; c < Cols; ++c)
    {
        std::size_t pivot = c;
        for (std::size_t r = c + 1; r < Cols; ++r)
            if (std::abs(m[r][c]) > std::abs(m[pivot][c])) pivot = r;
        std::swap(m[c], m[pivot]);
        for (std::size_t r = c + 1; r < Cols; ++r)
        {
            const double f = m[r][c] / m[c][c];
            for (std::size_t j = c; j <= Cols; ++j) m[r][j] -= f * m[c][j];
        }
    }
    std::array<double, Cols> x{};
    for (std::size_t r = Cols; r-- > 0;)
    {
        double v = m[r][Cols];
        for (std::size_t j = r + 1; j < Cols; ++j) v -= m[r][j] * x[j];
        x[r] = v / m[r][r];
    }
    return x;
}
}

GraphicEQ::Column GraphicEQ::bandResponse(std::size_t band, double gainDb) const
{
    const Coefficients c = peaking(kFrequencies[band], gainDb, m_sampleRate);
    Column response{};
    for (std::size_t p = 0; p < kPointCount; ++p)
    {
        const std::complex<double> z1 = std::polar(1.0, -m_pointOmega[p]);
        const std::complex<double> z2 = z1 * z1;
        const std::complex<double> h = (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
        response[p] = 20.0 * std::log10(std::abs(h));
    }
    return response;
}

void GraphicEQ::setBandFilter(std::size_t band, double gainDb, double q)
{
    const Coefficients c = peaking(kFrequencies[band], gainDb, m_sampleRate, q);
    Band& b = m_bands[band];
    b.b0 = c.b0;
    b.b1 = c.b1;
    b.b2 = c.b2;
    b.a1 = c.a1;
    b.a2 = c.a2;
}

void GraphicEQ::updateCoefficients()
{
    std::array<float, kBandCount> sliders{};
    for (std::size_t i = 0; i < kBandCount; ++i) sliders[i] = m_parameters[i].value();
    const bool sum = m_parameters[kVoiceIndex].value() >= 0.5f;
    if (!m_dirty && sliders == m_appliedSliders && sum == m_appliedSum) return;
    m_dirty = false;
    m_appliedSliders = sliders;
    m_appliedSum = sum;

    if (sum)
    {
        for (std::size_t band = 0; band < kBandCount; ++band)
        {
            const double w0 = 2.0 * kPi * kFrequencies[band] / m_sampleRate;
            m_filterGains[band] = sliders[band];
            setBandFilter(band, m_filterGains[band], kQ * std::sin(w0) / w0);
        }
        return;
    }

    // Alvo: o slider em cada centro e a média dos vizinhos entre eles.
    std::array<double, kPointCount> target{};
    for (std::size_t k = 0; k < kBandCount; ++k)
    {
        target[2 * k] = sliders[k];
        if (k + 1 < kBandCount) target[2 * k + 1] = 0.5 * (static_cast<double>(sliders[k]) + sliders[k + 1]);
    }

    std::array<Column, kBandCount> matrix{};
    for (std::size_t band = 0; band < kBandCount; ++band)
        for (std::size_t p = 0; p < kPointCount; ++p) matrix[band][p] = m_prototype[band][p] / kPrototypeDb;
    std::array<double, kBandCount> gains = leastSquares(matrix, target);

    // Segunda passada: a forma do sino em dB depende um pouco do ganho.
    for (std::size_t band = 0; band < kBandCount; ++band)
    {
        if (std::abs(gains[band]) < 0.01) continue;
        const Column response = bandResponse(band, gains[band]);
        for (std::size_t p = 0; p < kPointCount; ++p) matrix[band][p] = response[p] / gains[band];
    }
    gains = leastSquares(matrix, target);

    for (std::size_t band = 0; band < kBandCount; ++band)
    {
        m_filterGains[band] = std::clamp(gains[band], -kMaxFilterDb, kMaxFilterDb);
        setBandFilter(band, m_filterGains[band], kQ);
    }
}

void GraphicEQ::process(std::vector<float>& buffer)
{
    // Uma vez por bloco, não por amostra — ver a LIMITAÇÃO no header.
    updateCoefficients();

    const double levelGain = std::pow(10.0, static_cast<double>(m_parameters[kLevelIndex].value()) / 20.0);

    for (float& sample : buffer)
    {
        double x0 = static_cast<double>(sample);

        // A saída de cada banda é a entrada da próxima.
        for (Band& band : m_bands)
        {
            const double y0 = band.b0 * x0 + band.b1 * band.x1 + band.b2 * band.x2
                            - band.a1 * band.y1 - band.a2 * band.y2;

            band.x2 = band.x1;
            band.x1 = x0;
            band.y2 = band.y1;
            band.y1 = y0;

            x0 = y0;
        }

        sample = static_cast<float>(x0 * levelGain);
    }
}
