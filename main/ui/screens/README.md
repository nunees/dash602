# Corsair Vision — cinco novas telas (ESP-IDF / LVGL 9)

Esta entrega contém 5 telas completas em C++ (`.hpp` + `.cpp`) e o componente reutilizável `screen_ui.hpp`.

## Telas e APIs

| Classe | API para atualizar | Dados |
| --- | --- | --- |
| `EngineScreen` | `update(const EngineData&)` | Avanço, integrador O2, BLM, IAC, BARO, IAT, estados |
| `GraphsScreen` | `push_sample(const GraphSample&)`, `select(Signal)` | Gráfico rolante de RPM, coolant, MAP, TPS, O2 e bateria |
| `StatisticsScreen` | `update(const TripStatistics&)`, `set_trip_records(...)` | Totais e histórico paginado |
| `ConnectionsScreen` | `update(const ConnectionStatus&)` | Estado ECU, ESP-NOW, contadores, idade, MACs |
| `SettingsScreen` | `set_config(...)`, `set_save_callback(...)` | Tema, brilho, unidades, tanque, fator de consumo, SD, firmware |

**Resolução:** 320×240 horizontal. Use as mesmas versões de `lvgl.h`, `ThemeManager`, `Theme`, `UiFactory`, `MetricCard` presentes no seu projeto. `screen_ui.hpp` elimina a duplicação do cabeçalho e da criação de painéis.

## Instalação

Coloque os 11 arquivos no diretório `main/ui/screens/` (se preferir outro diretório, ajuste `INCLUDE_DIRS`). Adicione os 5 arquivos `.cpp` ao seu `idf_component_register(SRCS ...)` do `main/CMakeLists.txt`; `screen_ui.hpp` é somente header.

```cmake
# Acrescente à lista SRCS existente:
"ui/screens/engine_screen.cpp"
"ui/screens/graphs_screen.cpp"
"ui/screens/statistics_screen.cpp"
"ui/screens/connections_screen.cpp"
"ui/screens/settings_screen.cpp"
```

## Integração ao ScreenManager

Não sobrescrevi o seu `ScreenManager`, porque ele contém lógica de viagem, telemetria e gestos em uso. Para integrar, atualize o `.hpp`:

```cpp
#include "engine_screen.hpp"
#include "graphs_screen.hpp"
#include "statistics_screen.hpp"
#include "connections_screen.hpp"
#include "settings_screen.hpp"

enum class ScreenID : uint8_t {
    DASHBOARD, FUEL, DTC, ENGINE, GRAPHS, STATISTICS, CONNECTIONS, SETTINGS
};

// Dentro de ScreenManager:
EngineScreen engine_;
GraphsScreen graphs_;
StatisticsScreen statistics_;
ConnectionsScreen connections_;
SettingsScreen settings_;
```

Inclua os novos membros na lista de inicialização do seu construtor (a ordem deve seguir a declaração dos membros):

```cpp
engine_(theme_manager),
graphs_(theme_manager),
statistics_(theme_manager),
connections_(theme_manager),
settings_(theme_manager)
```

No `init()` antes do registro de gestos, chame `create()` em cada uma. Registre `LV_EVENT_GESTURE` no objeto retornado por cada `get_screen()`. No `show()` acrescente cases para todos os IDs. Nos métodos `next()` e `previous()` atualize a sequência circular (ou use um menu), em vez de simplesmente alternar Dashboard/Fuel/DTC.

O `ScreenManager::show()` deve ser chamado mantendo o `lvgl_port_lock()`, assim como qualquer `update()`, `push_sample()` ou `set_config()` após a inicialização.

## Alimentação real dos dados

As telas **não interpretam por conta própria** os bytes ALDL: recebem estruturas com valores já convertidos e verificados. Exemplo (uma vez por segundo, sob lock LVGL):

```cpp
GraphSample sample{};
sample.rpm = measurements.rpm;             // ajuste ao nome real do seu EcuMeasurements
sample.coolant_c = measurements.coolant;   // somente se a conversão estiver verificada
sample.map_kpa = measurements.map;
sample.tps_percent = measurements.throttle;
sample.oxygen_v = measurements.oxygen;     // em VOLTS, não mV
sample.battery_v = measurements.battery_voltage;
graphs_.push_sample(sample);
```

Para `EngineData`, **não** converta `ignition_advance`, `o2_integra`, `blm_02_num`, `idle_actuator`, `atmospheric_pressure` ou `intake_temperature` diretamente em grandezas físicas sem conferir as escalas do ALDL. Valores desconhecidos permanecem NaN e mostram `--`. Os campos `o2_integrator`, `blm` e `iac_steps` têm limites gerais de 0 a 255; a unidade "steps" do IAC também precisa de confirmação.

`TripStatistics` usa flags explícitas de validade para contagem de viagens e tempo ligado. `set_trip_records` aceita até 12 registros de um repositório externo; não grava nem carrega o cartão SD.

`ConnectionStatus::ecu_online` só deve ser `true` quando chegarem quadros ALDL recentes e válidos; `espnow_online` quando houver recepção de rádio recente, e não somente peer cadastrado. Os contadores e os MACs devem vir de seus gerenciadores.

`SettingsScreen` **não altera automaticamente NVS, brilho físico, unidades, tema ou SD**. A UI reúne as preferências e invoca uma função de aplicação ao pressionar SALVAR. Exemplo:

```cpp
static void on_settings_save(const CorsairSettings &s, void *ctx) {
    // Aplicação: validar, persistir em NVS, atualizar LEDC/backlight,
    // converter unidades da apresentação e trocar o tema via ThemeManager.
    // Execute escrita lenta em task de aplicação, não no callback LVGL.
}
settings_.set_save_callback(on_settings_save, this);
```

A mensagem "SOLICITADO" significa apenas que o callback foi chamado, **não** que a configuração foi salva com sucesso. `set_sd_status()` é informativo; não desmonta/formata/remaneja o cartão.

## Notas

- Gráficos: 60 amostras por sinal, em RAM. Para um histórico de um minuto, chame `push_sample()` a cada 1s. A tela renderiza o último valor e troca o sinal pelos 6 botões.
- `GraphSample.oxygen_v` é em volts e é convertido internamente para mV para plotagem.
- Não realize chamadas LVGL de callbacks ESP-NOW: entregue snapshots à task de atualização da interface.
- `create()` das telas não carrega telas; a navegação continua com `ScreenManager`.
- Não há compilação contra o seu projeto inteiro neste ambiente: confira a API exata de `MetricCard`, `UiFactory`, as fontes Montserrat habilitadas e eventuais diferenças pontuais da versão de LVGL.
