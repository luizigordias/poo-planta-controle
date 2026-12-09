# Registro de uso de IA da equipe

O código inicial fornecido pelo docente é identificado pelo primeiro commit.
Registre abaixo o uso de IA nas alterações da equipe; se não houve, registre isso.

| Data e ferramenta | Pedido | Aceito | Rejeitado | Justificativa técnica e validação |
|---|---|---|---|---|
| 2026-11-30 — Gemini | Simplificar o projeto `poo-planta-controle` para o mínimo exigido no enunciado (2 padrões: Strategy em C++ e Repository em Python; 2 alarmes + obsolescência; poucos arquivos fáceis de explicar na entrevista). | Estrutura enxuta com 5 arquivos em `controlador/`, 3 arquivos em `supervisor/`, testes autorais curtos e README com UML. | Arquitetura anterior com 13 arquivos C++ e 3º padrão Command com fila separada (complexidade acima do necessário para o requisito mínimo). | Validado localmente com `g++ -std=c++17 -Wall -Wextra -Werror -pedantic`, `make test ETAPA=02` (planta, controlador e testes autorais C++/Python passando) e smoke test de `supervisor/app.py`. Pendente rodar `make test ETAPA=03` e `make cobertura` no `.venv` local. |
