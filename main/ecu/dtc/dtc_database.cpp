#include "dtc_database.hpp"

namespace
{
    constexpr uint8_t UNKNOWN = 0xFF;

    constexpr DTCType dtc_table[] = {
        {12, "Sem sinal de rotacao", UNKNOWN, UNKNOWN},
        {13, "Circuito da sonda lambda aberto", UNKNOWN, UNKNOWN},
        {14, "Sensor ECT - tensao baixa", UNKNOWN, UNKNOWN},
        {15, "Sensor ECT - tensao alta", UNKNOWN, UNKNOWN},
        {19, "Sinal incorreto do sensor RPM", UNKNOWN, UNKNOWN},
        {21, "Sensor TPS - tensao alta", UNKNOWN, UNKNOWN},
        {22, "Sensor TPS - tensao baixa", UNKNOWN, UNKNOWN},
        {24, "Sem sinal do sensor VSS", UNKNOWN, UNKNOWN},
        {25, "Valvula injetora - tensao baixa", UNKNOWN, UNKNOWN},
        {29, "Rele da bomba - tensao baixa", UNKNOWN, UNKNOWN},
        {31, "Falha no sistema EGR", UNKNOWN, UNKNOWN},
        {32, "Rele da bomba - tensao alta", UNKNOWN, UNKNOWN},
        {33, "Sensor MAP - tensao alta", UNKNOWN, UNKNOWN},
        {34, "Sensor MAP - tensao baixa", UNKNOWN, UNKNOWN},
        {35, "Falha no controle de marcha lenta", UNKNOWN, UNKNOWN},
        {41, "Bobina cilindros 2 e 3 - tensao alta", UNKNOWN, UNKNOWN},
        {42, "Bobina cilindros 1 e 4 - tensao alta", UNKNOWN, UNKNOWN},
        {43, "Falha no sensor de detonacao", UNKNOWN, UNKNOWN},
        {44, "Sonda lambda - mistura pobre", UNKNOWN, UNKNOWN},
        {45, "Sonda lambda - mistura rica", UNKNOWN, UNKNOWN},
        {49, "Tensao alta da bateria", UNKNOWN, UNKNOWN},
        {51, "Falha na ECU ou EPROM", UNKNOWN, UNKNOWN},
        {55, "Falha na ECU", UNKNOWN, UNKNOWN},
        {63, "Bobina cilindros 2 e 3 - tensao baixa", UNKNOWN, UNKNOWN},
        {64, "Bobina cilindros 1 e 4 - tensao baixa", UNKNOWN, UNKNOWN},
        {66, "Sensor de pressao do ar condicionado", UNKNOWN, UNKNOWN},
        {69, "Sensor ACT - tensao baixa", UNKNOWN, UNKNOWN},
        {71, "Sensor ACT - tensao alta", UNKNOWN, UNKNOWN},
        {81, "Valvula injetora - tensao alta", UNKNOWN, UNKNOWN},
        {93, "Falha no modulo Quad Driver U8", UNKNOWN, UNKNOWN},
        {94, "Falha no modulo Quad Driver U9", UNKNOWN, UNKNOWN},
    };

    constexpr size_t DTC_COUNT =
        sizeof(dtc_table) / sizeof(dtc_table[0]);
}

const DTCType *DTCDatabase::find_by_code(uint8_t code)
{
    for (const auto &dtc : dtc_table)
    {
        if (dtc.code == code)
            return &dtc;
    }

    return nullptr;
}

const DTCType *DTCDatabase::find_by_flag(
    uint8_t byte_offset,
    uint8_t bit_index
)
{
    for (const auto &dtc : dtc_table)
    {
        if (dtc.byte_offset == UNKNOWN ||
            dtc.bit_index == UNKNOWN)
            continue;

        if (dtc.byte_offset == byte_offset &&
            dtc.bit_index == bit_index)
            return &dtc;
    }

    return nullptr;
}

size_t DTCDatabase::count()
{
    return DTC_COUNT;
}

const DTCType *DTCDatabase::at(size_t index)
{
    if (index >= DTC_COUNT)
        return nullptr;

    return &dtc_table[index];
}