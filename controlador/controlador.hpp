#ifndef CONTROLADOR_CONTROLADOR_HPP
#define CONTROLADOR_CONTROLADOR_HPP

#include <ctime>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "politica.hpp"

struct Alarme {
    std::string codigo;
    std::string mensagem;
    std::string severidade;
};

struct SnapshotPlanta {
    std::string sessao;
    long long ciclo = 0;
    std::string timestamp;
    Medicao nivel;
    Medicao temperatura;
    Atuadores atuadores;
    long long ultimo_comando = 0;
    std::optional<std::string> erro_comando;
    std::optional<std::string> motivo_seguro;
};

struct ResultadoCiclo {
    SnapshotPlanta snapshot;
    std::vector<Alarme> alarmes;
    std::optional<long long> id_comando_emitido;
    Atuadores atuacao_solicitada;
};

class Controlador {
public:
    explicit Controlador(std::unique_ptr<PoliticaControle> politica,
                         int limite_obsolescencia_seg = 15);

    std::string nome_politica() const { return politica_->nome(); }

    // Funcoes puras/testaveis de dominio
    static SnapshotPlanta validar_planta(const std::string& texto_json);
    std::vector<Alarme> avaliar_alarmes(const SnapshotPlanta& snap, std::time_t agora_utc) const;

    // Executa 1 ciclo completo lendo dados/planta.json e publicando comando e telemetria.
    ResultadoCiclo executar_ciclo(const std::filesystem::path& diretorio_dados,
                                  std::time_t agora_utc = std::time(nullptr));

private:
    std::unique_ptr<PoliticaControle> politica_;
    int limite_obsolescencia_seg_;

    std::string ultima_sessao_;
    long long ultimo_ciclo_ = 0;
    long long ultimo_id_emitido_ = 0;

    void carregar_estado(const std::filesystem::path& caminho_estado);
    void salvar_estado(const std::filesystem::path& caminho_estado) const;
};

#endif
