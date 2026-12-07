# dash602 — Painel digital para Chevrolet Corsa

Painel digital com tela touch, feito do zero em **C++17** com **ESP-IDF** e **LVGL 9**, que mostra em tempo real os dados da injeção eletrônica (ECU) de um Chevrolet Corsa: rotação, temperatura, sonda lambda, consumo, códigos de falha e muito mais.

O projeto roda em um **ESP32-2432S028R** (a "Cheap Yellow Display", ou CYD), uma placa barata com tela de 320×240 e touch. Ele recebe os dados do carro **sem fio**, por ESP-NOW criptografado, a partir de uma segunda placa ligada ao conector de diagnóstico do veículo.

> **Versão atual:** `1.0.0-beta.1`

---

## Índice

- [Por que este projeto existe](#por-que-este-projeto-existe)
- [Funcionalidades](#funcionalidades)
- [Como funciona](#como-funciona)
- [Hardware](#hardware)
- [Tecnologias](#tecnologias)
- [Estrutura do código](#estrutura-do-código)
- [Como compilar e gravar](#como-compilar-e-gravar)
- [Configuração](#configuração)
- [Engenharia reversa do protocolo da ECU](#engenharia-reversa-do-protocolo-da-ecu)
- [Desafios técnicos](#desafios-técnicos)
- [Próximos passos](#próximos-passos)

---

## Por que este projeto existe

Carros dos anos 90, como o Corsa, já têm injeção eletrônica, mas o painel original mostra pouquíssima informação. A ECU sabe muito mais (correção de mistura, avanço de ignição, tensão da bateria, falhas), só que esses dados ficam escondidos atrás de um protocolo antigo (KW81 / ALDL), sem documentação pública completa.

O objetivo do **dash602** é tornar essas informações visíveis para o motorista, de forma bonita e útil no dia a dia: alertar sobre superaquecimento, estimar o consumo, registrar viagens e ajudar no diagnóstico de problemas.

> A comunicação com a central ocorre através de outro dispositivo (ESP32). Como existe a necessidade de um circuito para conversar com a linha K, a melhor alternativa foi desenvolver uma placa principal.

---

## Funcionalidades

### 📊 Telas

O painel tem **13 páginas**, navegadas deslizando o dedo na tela. A ordem pode ser alterada e as páginas podem ser ocultadas nas configurações.

| Tela | O que mostra |
|---|---|
| **Dashboard** | Visão principal: RPM, velocidade, temperatura, bateria. Tem estilo **Clássico** e **Corrida**. |
| **Combustível** | Consumo instantâneo e médio, autonomia e registro de abastecimentos. |
| **DTC** | Códigos de falha da ECU, com descrição e opção de apagar. |
| **Motor** | Avanço de ignição, correções de mistura (STFT/LTFT), atuador de marcha lenta, pressões e temperaturas. |
| **Bateria** | Tensão e saúde do sistema de carga. |
| **Mistura** | Mapa 8×6 (RPM × MAP) com a correção de combustível que a ECU aplica em cada faixa de uso. |
| **Gráficos** | Gráfico em tempo real de RPM, temperatura, MAP, TPS, sonda e bateria. |
| **Desempenho** | Cronômetro automático de 0-100 km/h, 400 m, 60-100 e 100-0 (com distância de frenagem). |
| **Datalogger** | Status da gravação de dados. |
| **Estatísticas** | Histórico de viagens. |
| **Manutenção** | Plano de manutenção por quilometragem (óleo, filtros, correia, velas...). |
| **Conexões** | Estado do link ESP-NOW e da ECU, contadores de pacotes. |
| **Configurações** | Tema, brilho, unidades, tamanho do tanque, calibração de consumo. |

### 🚨 Alarmes

Sete alarmes que aparecem como uma faixa vermelha piscando sobre qualquer tela. Cada um só dispara se a condição se mantiver por um tempo, para evitar alarmes falsos com leituras ruidosas:

| Alarme | Dispara quando |
|---|---|
| Motor quente | temperatura da água ≥ 105 °C |
| Giro excessivo | ≥ 6200 RPM |
| Bateria não carrega | motor ligado e bateria < 12,5 V |
| Tensão alta | bateria > 15,2 V |
| Mistura pobre em carga | acelerador ≥ 70 %, ≥ 2500 RPM e sonda < 0,60 V |
| Ventoinha não ligou | água ≥ 103 °C com a ventoinha desligada |
| Falha na ECU | a ECU reporta códigos de falha |

### 💾 Datalogger

- Começa a gravar sozinho quando o motor liga e fecha o arquivo 5 s depois que ele desliga (um arquivo por viagem).
- Grava cerca de **10 amostras por segundo** com 27 canais, em CSV compatível com Excel e MegaLogViewer.
- Usa o **cartão SD**; se não houver cartão, grava na **memória flash interna** e apaga os arquivos mais antigos quando ela enche.
- Toque no ícone **REC** para inserir um marcador no log.

Exemplos reais de logs capturados no carro estão em [logs/device/LOGS/](logs/device/LOGS/).

### 🎨 Personalização

- 5 temas de cores (Amber, Colorful, Sport, Electric, Aurora), modo claro ou escuro.
- Brilho **automático** usando o sensor de luz (LDR) da própria placa.
- Unidades métricas ou imperiais.
- Todas as configurações são salvas na memória não volátil (NVS) do ESP32.

---

## Como funciona

O sistema usa **duas placas ESP32**. Este repositório contém o firmware do **painel**.

```
┌─────────────┐  KW81/ALDL   ┌──────────────────┐   ESP-NOW     ┌───────────────────┐
│             │ ───────────▶ │  Ponte (ESP32)   │ ────────────▶ │  Painel (CYD)     │
│    ECU      │ ◀─────────── │  no conector de  │ ◀──────────── │  este repositório │
│             │   (serial)   │  diagnóstico     │(criptografado)│  tela touch       │
└─────────────┘              └──────────────────┘               └───────────────────┘
```

1. A **ponte** lê o bloco de 47 bytes que a ECU envia pela linha de diagnóstico.
2. Ela repassa esse bloco ao painel via **ESP-NOW** (comunicação Wi-Fi direta entre ESP32, sem roteador), com criptografia e handshake de pareamento.
3. O **painel** valida o checksum, converte os bytes brutos em grandezas reais (°C, RPM, volts...), calcula consumo, alarmes e estatísticas, e atualiza a interface.
4. O painel também pode enviar comandos de volta, como **apagar os códigos de falha** da ECU.

---

## Hardware

| Componente | Detalhe |
|---|---|
| Placa | ESP32-2432S028R ("Cheap Yellow Display") |
| Microcontrolador | ESP32 dual-core, 4 MB de flash |
| Tela | 2,8" ILI9341, 320×240 |
| Touch | Resistivo, controlador XPT2046 |
| Armazenamento | Cartão microSD (opcional) |
| Sensor de luz | LDR na GPIO34 |
| Veículo | Chevrolet Corsa com ECU Multec (protocolo KW81) |

---

## Tecnologias

- **C++17**
- **ESP-IDF ≥ 5.1** (framework oficial da Espressif) com **FreeRTOS**
- **LVGL 9** para a interface gráfica
- **ESP-NOW** para comunicação sem fio entre placas
- **NVS**, **SPIFFS** e **FAT/SD** para armazenamento
- **CMake** como sistema de build
- **Dev Container** (Docker) para ambiente de desenvolvimento reproduzível

---

## Estrutura do código

O código está dividido em camadas, cada uma com uma responsabilidade clara (cerca de 20 mil linhas):

```
main/
├── main.cpp                 # Ponto de entrada: cria e inicia a aplicação
├── app/                     # CorsairApplication: monta e conecta todos os módulos
├── communication/
│   ├── datalink/            # Protocolo ESP-NOW (pacotes, handshake, callbacks)
│   ├── link/                # Inicialização do Wi-Fi + ESP-NOW seguro
│   └── telemetry/           # Recebe e distribui os dados da ECU
├── ecu/
│   ├── decoder/             # Converte bytes brutos em valores reais
│   └── dtc/                 # Leitura e decodificação dos códigos de falha (KW81)
├── vehicle/
│   ├── analytics/           # Alarmes, datalogger, cronômetro, mapa de mistura, marcha estimada
│   ├── fuel/                # Cálculo de consumo e controle do tanque
│   ├── maintenance/         # Plano de manutenção por km
│   └── trip/                # Computador de bordo
├── ui/
│   ├── screens/             # As 13 telas
│   ├── components/          # Componentes reutilizáveis (cards, banners, teclado numérico)
│   └── themes/              # Temas de cores
├── components/              # Drivers: tela, brilho, SD, Wi-Fi, SPI compartilhado
├── hardware/                # Inicialização do hardware
├── config/                  # Configurações do usuário e persistência
└── tasks/                   # Tarefas FreeRTOS (descoberta do veículo, atualização da tela)
```

**Algumas decisões de arquitetura:**

- **Composition root:** a classe `CorsairApplication` é a única que conhece a ordem de inicialização. Os outros módulos não dependem uns dos outros diretamente.
- **Lógica separada do hardware:** módulos como o decodificador de DTC e o plano de manutenção são C++ puro, sem ESP-IDF nem LVGL, o que facilita testar e reaproveitar.
- **Thread safety:** callbacks do ESP-NOW nunca mexem na interface. Eles entregam "fotos" (snapshots) dos dados para a task da UI, que atualiza a tela segurando o lock do LVGL.
- **Configurações à prova de corrupção:** os dados salvos na NVS usam formato versionado e passam por `sanitize()`, que força cada campo para uma faixa válida.

---

## Como compilar e gravar

### Pré-requisitos

- [ESP-IDF 5.1 ou superior](https://docs.espressif.com/projects/esp-idf/pt_BR/latest/esp32/get-started/index.html) instalado
- Uma placa ESP32-2432S028R e um cabo USB

Ou, se preferir, abra o projeto no VS Code com o **Dev Container** (pasta [.devcontainer/](.devcontainer/)), que já vem com tudo instalado.

### Passos

```bash
# 1. Clone o repositório
git clone https://github.com/nunees/dash602.git
cd dash602

# 2. Configure o alvo
idf.py set-target esp32

# 3. Compile (as dependências como LVGL são baixadas automaticamente)
idf.py build

# 4. Grave na placa e abra o monitor serial
idf.py -p /dev/ttyUSB0 flash monitor
```

> Troque `/dev/ttyUSB0` pela porta da sua placa (no macOS algo como `/dev/cu.usbserial-XXXX`, no Windows `COM3`).

Ao ligar, o painel imprime seu **endereço MAC** no monitor serial. Ele é necessário para parear a placa ponte.

---

## Configuração

Algumas opções ficam no menu de configuração do ESP-IDF:

```bash
idf.py menuconfig
# → Corsair Vision
```

| Opção | Para que serve |
|---|---|
| `Verbose logs` | Liga logs detalhados (touch, ESP-NOW, SD, alarmes...). Útil para depurar. |
| `Light sensor raw reading in the dark` | Leitura do LDR no escuro, para calibrar o brilho automático. |
| `Light sensor raw reading in bright light` | Leitura do LDR no claro. |

Para parear com a sua placa ponte, ajuste o MAC dela em [vehicle_link.hpp](main/communication/link/vehicle_link.hpp) e as chaves de criptografia em [keys.hpp](main/communication/datalink/keys.hpp). **Troque as chaves padrão antes de usar no carro.**

---

## Engenharia reversa do protocolo da ECU

Não existe documentação pública completa do bloco de dados que a ECU Multec envia. Para decodificá-lo, os dados foram capturados em duas situações e comparados com a leitura de um scanner automotivo:

1. **Em bancada:** uma ECU ligada fora do carro.
2. **No veículo:** 3.643 quadros gravados pelo próprio datalogger (256 segundos, motor quente).

Com isso foi possível **descobrir campos novos** (rotação alvo da marcha lenta, tempo de motor ligado), **corrigir fórmulas** de conversão e **identificar bits de status** (ventoinha, bomba de combustível, mistura rica/pobre), cruzando cada bit com o comportamento real do carro.

A tabela completa, byte a byte, com fórmulas e evidências, está em [main/ecu/decoder/bytes.md](main/ecu/decoder/bytes.md).

---

## Desafios técnicos

Alguns problemas interessantes que precisaram ser resolvidos:

- **Barramento SPI compartilhado:** na CYD, o touch e o cartão SD disputam recursos. O `SpiShareManager` alterna entre os dois de forma segura, e o datalogger grava em rajadas (a cada ~20 s, com buffer de 15 KB na RAM) para interromper o touch o mínimo possível.
- **Hardware limitado:** o ESP32 tem pouca RAM para uma interface com 13 telas, gráficos e mapas. Foi preciso controlar a memória do LVGL e dimensionar as pilhas de cada task.
- **Dados não confiáveis:** valores de sensores podem oscilar ou chegar corrompidos. O sistema valida checksum, mostra `--` quando um valor é desconhecido e exige que um alarme se mantenha por um tempo antes de disparar.
- **Estimativa de consumo sem sensor de fluxo:** o consumo é calculado pelo tempo de abertura dos bicos injetores e pela vazão nominal deles, com um fator de calibração ajustado a cada abastecimento de tanque cheio.

---

## Próximos passos

- [ ] Testes automatizados para os módulos de lógica pura
- [ ] Ligação em 12 V constante com sensor de ignição, para não perder os últimos segundos de log ao desligar o carro
- [ ] Confirmar os bytes ainda desconhecidos do protocolo
- [ ] Publicar o firmware da placa ponte
- [ ] Documentação total do código

---

## Autor

Feito por **[@nunees](https://github.com/nunees)**. Sugestões e dúvidas são bem-vindas via [issues](https://github.com/nunees/dash602/issues).
