# Planta, Controlador C++ e Supervisório — Versão Enxuta (POO)

Implementação simples e direta do projeto integrador em três processos separados, seguindo os padrões e convenções do [curso de POO](https://rafaelrezo.github.io/curso-poo/).

## Estrutura enxuta do projeto

- `controlador/json_util.hpp`: leitura e escrita JSON simples (sem regex e sem dependências externas para compilar direto na CI).
- `controlador/politica.hpp`: **Padrão Strategy** (`PoliticaControle`, `PoliticaHisterese`, `PoliticaProporcional` e `criar_politica`).
- `controlador/controlador.{hpp,cpp}`: classe `Controlador` (valida `planta.json`, avalia alarmes `NIVEL_BAIXO`, `TEMP_ALTA`, `SENSOR_FALHA` e `AQUISICAO_OBSOLETA`, evita comando duplicado no mesmo ciclo via `controlador_estado.json` e grava `comando_planta.json` e `telemetria.json` atomicamente).
- `controlador/main.cpp`: CLI com `--dados`, `--uma-vez` e `--politica proporcional|histerese`.
- `supervisor/telemetria.py`: validação de `telemetria.json` e cálculo de obsolescência (`15s` padrão).
- `supervisor/repositorio.py`: **Padrão Repository** (`RepositorioHistorico` ABC + `RepositorioSQLite` com `PRIMARY KEY (sessao, ciclo)`, `ON CONFLICT DO NOTHING` e `exportar_csv`).
- `supervisor/app.py`: tela Streamlit com leituras, atuações, confirmação, alarmes, gráficos e exportação CSV.

## Como compilar, testar e executar

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements-dev.txt
make test ETAPA=03 PYTHON=.venv/bin/python
make cobertura ETAPA=03 PYTHON=.venv/bin/python
```

Em 3 terminais separados:

```bash
make planta
./build/controlador --dados dados --politica proporcional
make supervisor PYTHON=.venv/bin/python
```

## Diagrama de classes (UML)

```mermaid
classDiagram
    class Controlador {
        -unique_ptr~PoliticaControle~ politica_
        +validar_planta(texto_json) SnapshotPlanta
        +avaliar_alarmes(snap, agora) vector~Alarme~
        +executar_ciclo(dados, agora) ResultadoCiclo
    }
    class PoliticaControle {
        <<interface>>
        +nome() string
        +decidir(nivel, temp, atual) Atuadores
    }
    class PoliticaHisterese
    class PoliticaProporcional
    class RepositorioHistorico {
        <<ABC>>
        +adicionar(telemetria) bool
        +listar(sessao) list
        +exportar_csv(sessao) str
    }
    class RepositorioSQLite

    PoliticaControle <|.. PoliticaHisterese
    PoliticaControle <|.. PoliticaProporcional
    Controlador *-- PoliticaControle
    RepositorioHistorico <|.. RepositorioSQLite
```

## Padrões adotados e justificativa

1. **Strategy (`PoliticaControle`):** permite alternar entre `PoliticaHisterese` (zona morta `[45, 55]%` e `[28, 32] C`) e `PoliticaProporcional` (erro proporcional ao setpoint `50%` e `30 C`) sem alterar `Controlador`. Alternativa mais simples: `if/else` dentro de `executar_ciclo`.
2. **Repository (`RepositorioHistorico` / `RepositorioSQLite`):** isola o SQLite da tela Streamlit, garante deduplicação por `(sessao, ciclo)` e centraliza a exportação CSV. Alternativa mais simples: SQL direto em `supervisor/app.py`.

## Matriz de testes e lacunas conhecidas

| Objeto / método | Comportamento | Caso (comum / fronteira / falha) | Resultado esperado | Teste | Lacuna conhecida |
|---|---|---|---|---|---|
| `PoliticaHisterese` / `PoliticaProporcional` | Decisão Strategy | Comum (saídas distintas), Fronteira (`44%`), Falha (`status="falha"`) | Histerese mantém zona morta; Proporcional ajusta; falha zera atuador | `tests/cpp/autorais_controlador.cpp` | Ganhos customizados testados apenas nos valores padrão |
| `Controlador::validar_planta` | Validação de contrato | Falha (unidade errada para nível) | Lança exceção sem gerar telemetria | `tests/cpp/autorais_controlador.cpp` | Campos extras não previstos são ignorados |
| `Controlador::avaliar_alarmes` | Alarmes e obsolescência | Fronteira (`25%`, `45 C`, `15s`) e Disparo (`20%`, `50 C`, `20s`) | 0 alarmes nas fronteiras; 3 alarmes fora da faixa | `tests/cpp/autorais_controlador.cpp` | Não há alarme de nível alto / temperatura baixa |
| `Controlador::executar_ciclo` | Unicidade por ciclo | Comum (ciclo 1) e Fronteira (mesmo ciclo relido) | Emite `id=1` uma vez e não duplica ao reler | `tests/cpp/autorais_controlador.cpp` | Loop contínuo testado manualmente no terminal |
| `carregar_telemetria` | Validação e obsolescência | Fronteira (`15s` vs `20s`) e Falha (ausente, `{`) | Lança `FileNotFoundError` / `ValueError` | `tests/autorais_supervisor.py` | Não testa `status="falha"` com valor nulo |
| `RepositorioSQLite` | Persistência e CSV | Comum e Fronteira (releitura do mesmo `(sessao, ciclo)`) | Deduplica com `ON CONFLICT DO NOTHING` e exporta CSV | `tests/autorais_supervisor.py` | Teste de tela `AppTest` exige `.venv` com Streamlit |

## Divisão de trabalho e limitações

- **Integrante 1:** `[Nome]` — Controlador C++, políticas Strategy e testes C++.
- **Integrante 2:** `[Nome]` — Supervisório Streamlit, Repository SQLite, testes Python e README.
- **Limitações:** snapshots locais podem perder ciclos se o consumidor rodar mais devagar que a planta; extensão opcional TCP não implementada.
