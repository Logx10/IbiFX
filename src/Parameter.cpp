#include "Parameter.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace
{
// std::clamp exige lo <= hi; com a faixa invertida ele é comportamento
// indefinido, não uma exceção. Os membros são inicializados antes do corpo
// do construtor rodar, então o clamp de m_defaultValue aconteceria ANTES da
// checagem de minValue > maxValue lá embaixo. Esta função absorve o caso
// inválido devolvendo o valor como veio — o construtor lança em seguida, e
// esse valor nunca chega a ser lido.
float clampedDefault(float value, float minValue, float maxValue)
{
    if (!std::isfinite(value) || !std::isfinite(minValue) || !std::isfinite(maxValue))
        throw std::invalid_argument("Parameter com faixa ou valor padrao nao finito");

    if (minValue > maxValue)
    {
        return value;
    }

    return std::clamp(value, minValue, maxValue);
}
}

Parameter::Parameter(std::string id,
                     std::string label,
                     float minValue,
                     float maxValue,
                     float defaultValue)
    : m_id(std::move(id))
    , m_label(std::move(label))
    , m_minValue(minValue)
    , m_maxValue(maxValue)
    , m_defaultValue(clampedDefault(defaultValue, minValue, maxValue))
    , m_value(m_defaultValue)
{
    // Faixa invertida é erro de programação, não entrada de usuário: nenhum
    // valor seria válido e todo clamp devolveria lixo. Vale falhar alto.
    if (minValue > maxValue)
    {
        throw std::invalid_argument("Parameter '" + m_id + "' com minValue maior que maxValue");
    }

    if (m_id.empty())
    {
        throw std::invalid_argument("Parameter sem id");
    }
}

Parameter::Parameter(const Parameter& other)
    : m_id(other.m_id)
    , m_label(other.m_label)
    , m_minValue(other.m_minValue)
    , m_maxValue(other.m_maxValue)
    , m_defaultValue(other.m_defaultValue)
    , m_value(other.m_value.load(std::memory_order_relaxed))
{
}

Parameter& Parameter::operator=(const Parameter& other)
{
    if (this != &other)
    {
        m_id = other.m_id;
        m_label = other.m_label;
        m_minValue = other.m_minValue;
        m_maxValue = other.m_maxValue;
        m_defaultValue = other.m_defaultValue;
        m_value.store(other.m_value.load(std::memory_order_relaxed), std::memory_order_relaxed);
    }

    return *this;
}

const std::string& Parameter::id() const
{
    return m_id;
}

const std::string& Parameter::label() const
{
    return m_label;
}

float Parameter::minValue() const
{
    return m_minValue;
}

float Parameter::maxValue() const
{
    return m_maxValue;
}

float Parameter::defaultValue() const
{
    return m_defaultValue;
}

float Parameter::value() const
{
    return m_value.load(std::memory_order_relaxed);
}

void Parameter::setValue(float newValue)
{
    if (!std::isfinite(newValue)) return;
    m_value.store(std::clamp(newValue, m_minValue, m_maxValue), std::memory_order_relaxed);
}

float Parameter::normalized() const
{
    const float current = value();
    const float range = m_maxValue - m_minValue;

    // Faixa de largura zero não tem posição relativa; 0 é a resposta menos
    // surpreendente, e evita a divisão.
    if (range == 0.0f)
    {
        return 0.0f;
    }

    return (current - m_minValue) / range;
}

void Parameter::setNormalized(float normalizedValue)
{
    if (!std::isfinite(normalizedValue)) return;
    const float clamped = std::clamp(normalizedValue, 0.0f, 1.0f);

    setValue(m_minValue + clamped * (m_maxValue - m_minValue));
}

void Parameter::reset()
{
    m_value.store(m_defaultValue, std::memory_order_relaxed);
}
