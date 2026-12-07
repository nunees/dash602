# Data Frame 0xFC – Tabela de bytes (revisão X14XE)

✏️ = entrada nova ou revisada a partir da captura de uma ECU X14XE (Multec) em bancada, comparada à leitura de um scanner.
🚗 = entrada nova ou revisada a partir do datalogger no veículo (`logs/device/LOGS/RAW00001.CSV`: 3643 quadros, 256 s, motor quente 92–99 °C em marcha lenta e manobras até 6 km/h, todos com checksum válido).

| Byte | Nome | Tipo | Função de Conversão | Captura X14XE (bancada) | Captura veículo (faixa) | Observações |
|---:|---|---|---|---|---|---|
| 0 | Tamanho do Bloco |  | N + 1 bytes | 0x2E → 46 | 0x2E | Total do bloco menos o checksum. |
| 1 | Tipo de dados do Bloco |  |  | 0xFC | 0xFC | 0xFC = Estados e Parâmetros. |
| 2 | Byte de Erros e Falhas 1 | Flag |  | 0x00 | 0x00 |  |
| 3 ✏️ | Byte de Erros e Falhas 2 | Flag |  | 0xC3 | 0x00 | Bits ativos na bancada (sensores abertos): prováveis códigos de falha. Zerado no veículo. |
| 4 | Byte de Erros e Falhas 3 | Flag |  | 0x00 | 0x00 |  |
| 5 | Byte de Erros e Falhas 4 | Flag |  | 0x00 | 0x00 |  |
| 6 ✏️ | Byte de Erros e Falhas 5 | Flag |  | 0x0C | 0x00 | Idem byte 3. |
| 7 | Byte de Erros e Falhas 6 | Flag |  | 0x00 | 0x00 |  |
| 8 | Byte de Erros e Falhas 7 | Flag |  | 0x00 | 0x00 |  |
| 9 | Byte de Erros e Falhas 8 | Flag |  | 0x00 | 0x00 |  |
| 10 | Byte de Erros e Falhas 9 | Flag |  | 0x00 | 0x00 |  |
| 11 | Byte de Erros e Falhas 10 | Flag |  | 0x00 | 0x00 |  |
| 12 ✏️ | Pulso Bicos Injetores | Mapeado | N * 0.122 [ms] | 0xFF → 31.1 ms | 0x08–0x2E (1.0–5.6 ms) | Tempo de abertura dos bicos injetores. Fator ajustado de 0.12 para 0.122 (confere com o scanner). |
| 13 🚗 | Atuador Marcha Lenta | Mapeado | N [P] | 0x89 → 137 P | 0x0C–0x22 (12–34 P) | Passos de abertura do atuador. **Confirmado:** acompanha a carga (≈16 P em lenta, 20–34 P ao acelerar/embrear). Não está trocado com o byte 23. |
| 14 ✏️ | Integrador O2 | Mapeado | N [passos]<br>STFT = (N − 128) / 1.28 [%] | 0x80 → 128 / 0 % | 0x6D–0x86 | Correção de curto prazo (Short Term Fuel Trim). 128 = sem correção. Fica travado em 128 durante acelerações (malha aberta). |
| 15 ✏️ | BLM O2 Num. | Mapeado | N | 0x13 → 19 | 0x00–0x13 | Número da célula BLM ativa (0x12 = 18 em marcha lenta). |
| 16 ✏️ | BLM O2 Cont. | Mapeado | N [passos]<br>LTFT = (N − 128) / 1.28 [%] | 0x80 → 128 / 0 % | 0x72–0x91 | Correção de longo prazo (Long Term Fuel Trim). 128 = sem correção. |
| 17 | Velocidade | Mapeado | N [km/h] | 0x00 → 0 km/h | 0x00–0x06 | Velocidade do veículo. |
| 18 | Abertura Borboleta | Mapeado | N / 2.55 [%] | 0x00 → 0 % | 0x00–0x7F | Porcentagem de abertura da borboleta. |
| 19 ✏️ | Temperatura Água (tensão) | Mapeado | N * 0.0195 [V] | 0xFF → 4.97 V | 0x57–0x64 | Tensão do sensor de temperatura da água. Fórmula ajustada (= N × 5 / 256); a anterior dava 5.0 V para 0xFF. |
| 20 ✏️ | MAP | Mapeado | (N + 28.06) / 271 [Bar]<br>N * 0.0195 [V] | 0x01 → 0.10 bar / 0.02 V | 0x3D–0xDF | Pressão absoluta no coletor. O mesmo byte fornece a tensão do sensor. |
| 21 ✏️ | TPS (tensão) | Mapeado | N * 0.0195 [V] | 0x02 → 0.04 V | 0x26–0x80 | Tensão do sensor de posição da borboleta (0x26 = 0.74 V com borboleta fechada). |
| 22 ✏️ | Sonda Lambda | Mapeado | N * 4.42 [mV] | 0x66 → 451 mV | 0x01–0xD4 | Sinal da sonda lambda. Em WOT deve ficar entre 800 e 900 mV. Fator ajustado de 4.4 para 4.42. |
| 23 🚗 | Bateria | Mapeado | N / 10 [V] | 0x8C → 14.0 V | 0x80–0x8C (12.8–14.0 V) | **Confirmado:** faixa coerente com tensão de carga; não está trocado com o byte 13. A divergência com o scanner na bancada (13.0 V) fica atribuída à fonte de bancada. |
| 24 ✏️ |  |  |  | 0xFF | 0xFF (fixo) | Desconhecido. Sempre 0xFF nas duas capturas. |
| 25 ✏️ | Temperatura Ar (tensão) | Mapeado | N * 0.0195 [V] | 0xFF → 4.97 V | 0x3E–0x52 | Tensão do sensor de temperatura do ar admitido. |
| 26 🚗 | RPM Desejada (marcha lenta) | Mapeado | N * 6.25 [RPM] | 0x00 → 0 RPM | 0x9C (fixo) → 975 RPM | **Novo.** Rotação alvo da marcha lenta: a ECU mantém o motor em 950–975 RPM. Zerado na bancada (motor parado). Fator deduzido de um único valor; confirmar com partida a frio (alvo deve começar mais alto e cair com o aquecimento). |
| 27 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 28 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 29 ✏️ | Pulsos de Detonação (?) | Mapeado | N | 0x80 → 128 | 0x7F–0x81 | Fica alternando entre 0x7F, 0x80 e 0x81. Candidato a *Knock Pulses* (scanner: 128). |
| 30 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 31 🚗 | Flag Byte 31 | Flag |  | 0x80 | 0x01–0x47 | Bit 0 – sempre 1 com motor funcionando (significado desconhecido).<br>**Bit 1 – Mistura  0: Pobre, 1: Rica** (confere com sonda > ~450 mV em 98.9 % dos quadros).<br>Bit 2 – desconhecido. Fica em 1 quase sempre (97.6 %) e cai por 0.1–0.5 s quando a rotação afunda ao acelerar/embrear. **Não** é o bit de mistura (mapeamento anterior estava errado).<br>Bit 6 – Marcha lenta  1: veículo parado com borboleta fechada (97.5 % de concordância).<br>Bit 7 – ativo na bancada, nunca ativo no veículo; candidato a Clear Flood ou Detonação. |
| 32 🚗 | Flag Byte 32 | Flag |  | 0xC0 | 0xC8 / 0xD8 | Bit 3 – Bomba de combustível  0: Desligada, 1: Ligada (sempre 1 com motor funcionando; estado desligado ainda não observado).<br>**Bit 4 – Ventoinha radiador  0: Desligada, 1: Ligada** (confirmado: liga a 98 °C, desliga a 92 °C, dois ciclos).<br>Bits 6 e 7 – sempre ativos nas duas capturas. |
| 33 ✏️ | Identificador (?) |  |  | 0x85 → 133 (85h) | 0x85 (fixo) | Candidato ao *Identifier = 85* do scanner, exibido em hexadecimal. Igual nas duas capturas. |
| 34 | Avanço | Mapeado | (N − 128) / 1.5 [°] | 0x8F → 10.0° | 0x91–0xA9 | Avanço em graus do ponto de ignição (APMS). |
| 35 | Rotação | Mapeado | N * 25 [RPM] | 0x00 → 0 RPM | 0x17–0x47 | Rotações por minuto do motor. |
| 36 | Temperatura Água | Mapeado | (N * 0.75) − 40 [°C] | 0x02 → −39 °C | 0xAF–0xB9 | Temperatura da água em graus Celsius. |
| 37 | Temperatura Ar | Mapeado | (N * 0.75) − 40 [°C] | 0x00 → −40 °C | 0x62–0x6F | Temperatura do ar admitido em graus Celsius. |
| 38 🚗 | Tempo de Funcionamento (alto) | Mapeado | (B38 × 256 + B39) [s] | 0x00 | 0x08–0x09 | **Novo.** Byte alto do contador de 16 bits (big-endian). |
| 39 🚗 | Tempo de Funcionamento (baixo) | Mapeado | (ver byte 38) | 0x00 | 0x00–0xFF | **Novo.** Incrementa exatamente 1 vez por segundo (256 passos em 256.05 s). Valor inicial 2188 s; zerado na bancada (motor nunca ligou) → provável tempo desde a partida do motor. Confirmar iniciando o log logo após a partida. |
| 40 | Pressão Atmosférica | Mapeado | (N + 28.06) / 271 [Bar] | 0xCA → 0.84 bar | 0xE4 (fixo) → 0.95 bar | Pressão atmosférica. 1 Bar corresponde à pressão ao nível do mar. |
| 41 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 42 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 43 |  |  |  | 0x00 | 0x00 (fixo) |  |
| 44 🚗 |  |  |  | 0x0A → 10 | 0x1A (fixo) | Desconhecido. Difere entre bancada e veículo (bit 4) → provável byte de configuração/estado. |
| 45 🚗 |  |  |  | 0x00 | 0x03 (fixo) | Desconhecido. Difere entre bancada e veículo (bits 0 e 1) → provável byte de configuração/estado. |
| 46 ✏️ | CheckSum |  | (0x100 − soma dos bytes 0..45) AND 0xFF | 0xD0 | variável | Complemento de dois. A soma de todos os 47 bytes deve dar 0x00. |

## Captura de referência

Bancada (X14XE):

```
0x2E, 0xFC, 0x00, 0xC3, 0x00, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x89, 0x80, 0x13, 0x80, 0x00, 0x00, 0xFF, 0x01, 0x02, 0x66, 0x8C, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x80, 0x00, 0x80, 0xC0, 0x85, 0x8F, 0x00, 0x02, 0x00, 0x00, 0x00, 0xCA, 0x00, 0x00, 0x00, 0x0A, 0x00, 0xD0
```

Veículo, marcha lenta quente (primeiro quadro de `RAW00001.CSV`):

```
0x2E, 0xFC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0x0C, 0x86, 0x12, 0x91, 0x00, 0x00, 0x59, 0x3D, 0x26, 0x9D, 0x8C, 0xFF, 0x52, 0x9C, 0x00, 0x00, 0x7F, 0x00, 0x47, 0xC8, 0x85, 0x94, 0x27, 0xB7, 0x62, 0x08, 0x8C, 0xE4, 0x00, 0x00, 0x00, 0x1A, 0x03, 0x49
```

## Observações da revisão

- O dump bruto começava com um byte `0x01` antes do `0x2E`. Esse byte não faz parte do bloco; o bloco válido começa no `0x2E` e o checksum confere.
- Checksum: a regra correta é o complemento de dois da soma (`0x100 − soma`), e não `0xFF − soma`. O exemplo `0x02, 0x07, 0xF7` confirma (0x02 + 0x07 = 0x09; 0x100 − 0x09 = 0xF7).
- Valores marcados como "A conferir" e "(?)" divergem do scanner ou foram deduzidos de uma única captura. Para confirmá-los, compare duas capturas em que apenas um item mude.
- Bit de mistura rica/pobre: o decoder lia o bit 2 do byte 31; o correto é o bit 1. Logs gravados antes dessa correção têm a coluna `O2_Rich` incorreta (concordava em apenas 57 % dos quadros).

## Próximas capturas sugeridas

1. **Partida a frio até aquecer:** confirmar o fator do byte 26 (RPM desejada deve cair com a temperatura) e observar os bits do byte 31.
2. **Ignição ligada sem partida (~5 s), depois partida:** byte 32 bit 3 (bomba escorva e desliga) e contador 38/39 começando de zero.
3. **Ar-condicionado, faróis e volante no batente em marcha lenta:** bytes 26, 44 e 45.
4. **Rodagem com aceleração plena:** bits 3–5 e 7 do byte 31, byte 29 (detonação) e bit 2 do byte 31.
5. **Desconectar um sensor (ex.: temperatura do ar):** identificar byte/bit de falha em 2–11.
