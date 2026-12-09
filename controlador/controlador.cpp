#include "controlador.hpp"
#include "json_util.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

bool na_faixa(double v) { return std::isfinite(v) && v >= 0.0 && v <= 100.0; }

std::string ler_arquivo(const std::filesystem::path& caminho) {
    std::ifstream in(caminho, std::ios::binary);
    if (!in) throw std::runtime_error("arquivo ausente: " + caminho.string());
    std::ostringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

void gravar_atomico(const std::filesystem::path& caminho, const Json& doc) {
    if (caminho.has_parent_path()) std::filesystem::create_directories(caminho.parent_path());
    auto tmp = caminho.parent_path() / ("." + caminho.filename().string() + ".tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("erro ao abrir temporario");
        out << doc.serializar() << '\n';
    }
    std::filesystem::rename(tmp, caminho);
}

std::optional<std::time_t> ler_timestamp_utc(const std::string& ts) {
    if (ts.size() != 20 || ts[4] != '-' || ts[7] != '-' || ts[10] != 'T' ||
        ts[13] != ':' || ts[16] != ':' || ts[19] != 'Z') {
        return std::nullopt;
    }
    try {
        std::tm tm_utc{};
        tm_utc.tm_year = std::stoi(ts.substr(0, 4)) - 1900;
        tm_utc.tm_mon = std::stoi(ts.substr(5, 2)) - 1;
        tm_utc.tm_mday = std::stoi(ts.substr(8, 2));
        tm_utc.tm_hour = std::stoi(ts.substr(11, 2));
        tm_utc.tm_min = std::stoi(ts.substr(14, 2));
        tm_utc.tm_sec = std::stoi(ts.substr(17, 2));
        if (tm_utc.tm_mon < 0 || tm_utc.tm_mon > 11 || tm_utc.tm_mday < 1 || tm_utc.tm_mday > 31 ||
            tm_utc.tm_hour < 0 || tm_utc.tm_hour > 23 || tm_utc.tm_min < 0 || tm_utc.tm_min > 59 ||
            tm_utc.tm_sec < 0 || tm_utc.tm_sec > 59) {
            return std::nullopt;
        }
        return timegm(&tm_utc);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

Json medicao_para_json(const Medicao& m) {
    Json j = Json::novo_objeto();
    j.obj["tag"] = Json::texto(m.tag);
    j.obj["tipo"] = Json::texto(m.tipo);
    j.obj["valor"] = m.valor.has_value() ? Json::real(*m.valor) : Json::nulo();
    j.obj["unidade"] = Json::texto(m.unidade);
    j.obj["status"] = Json::texto(m.status);
    return j;
}

Json atuadores_para_json(const Atuadores& a) {
    Json j = Json::novo_objeto();
    j.obj["bomba"] = Json::real(a.bomba);
    j.obj["aquecedor"] = Json::real(a.aquecedor);
    return j;
}

}  // namespace

Controlador::Controlador(std::unique_ptr<PoliticaControle> politica, int limite_obsolescencia_seg)
    : politica_(std::move(politica)), limite_obsolescencia_seg_(limite_obsolescencia_seg) {
    if (!politica_) throw std::invalid_argument("politica nao pode ser nula");
}

SnapshotPlanta Controlador::validar_planta(const std::string& texto_json) {
    Json doc = Json::analisar(texto_json);
    if (doc.em("versao").como_inteiro() != 1) throw std::invalid_argument("versao deve ser 1");

    SnapshotPlanta snap;
    snap.sessao = doc.em("sessao").como_texto();
    snap.ciclo = doc.em("ciclo").como_inteiro();
    snap.timestamp = doc.em("timestamp").como_texto();
    snap.ultimo_comando = doc.em("ultimo_comando").como_inteiro();

    if (snap.sessao.empty() || snap.ciclo <= 0 || snap.ultimo_comando < 0 ||
        !ler_timestamp_utc(snap.timestamp).has_value()) {
        throw std::invalid_argument("cabecalho do snapshot invalido");
    }

    const Json& j_leituras = doc.em("leituras");
    if (j_leituras.tipo != Json::Tipo::Lista || j_leituras.lista.size() < 2) {
        throw std::invalid_argument("leituras invalidas");
    }

    bool tem_nivel = false, tem_temp = false;
    for (const auto& item : j_leituras.lista) {
        Medicao m;
        m.tag = item.em("tag").como_texto();
        m.tipo = item.em("tipo").como_texto();
        m.unidade = item.em("unidade").como_texto();
        m.status = item.em("status").como_texto();
        const Json& jv = item.em("valor");
        if (jv.tipo != Json::Tipo::Nulo) m.valor = jv.como_numero();

        if (m.status == "operando" && (!m.valor.has_value() || !na_faixa(*m.valor))) {
            throw std::invalid_argument("valor fora da faixa [0, 100]");
        }
        if (m.tipo == "nivel" && m.unidade == "%") {
            snap.nivel = m; tem_nivel = true;
        } else if (m.tipo == "temperatura" && m.unidade == "C") {
            snap.temperatura = m; tem_temp = true;
        } else {
            throw std::invalid_argument("tipo ou unidade incompativel");
        }
    }
    if (!tem_nivel || !tem_temp) throw std::invalid_argument("faltam leituras de nivel/temperatura");

    const Json& ja = doc.em("atuadores");
    snap.atuadores.bomba = ja.em("bomba").como_numero();
    snap.atuadores.aquecedor = ja.em("aquecedor").como_numero();
    if (!na_faixa(snap.atuadores.bomba) || !na_faixa(snap.atuadores.aquecedor)) {
        throw std::invalid_argument("atuadores fora de [0, 100]");
    }

    if (doc.em("erro_comando").tipo != Json::Tipo::Nulo) {
        snap.erro_comando = doc.em("erro_comando").como_texto();
    }
    if (doc.em("motivo_seguro").tipo != Json::Tipo::Nulo) {
        snap.motivo_seguro = doc.em("motivo_seguro").como_texto();
    }
    return snap;
}

std::vector<Alarme> Controlador::avaliar_alarmes(const SnapshotPlanta& snap, std::time_t agora_utc) const {
    std::vector<Alarme> alarmes;

    if (!snap.nivel.operando() || !snap.temperatura.operando()) {
        alarmes.push_back({"SENSOR_FALHA", "Sensor fora de operacao", "critico"});
    }
    if (snap.nivel.operando() && *snap.nivel.valor < 25.0) {
        alarmes.push_back({"NIVEL_BAIXO", "Nivel abaixo de 25%", "aviso"});
    }
    if (snap.temperatura.operando() && *snap.temperatura.valor > 45.0) {
        alarmes.push_back({"TEMP_ALTA", "Temperatura acima de 45 C", "aviso"});
    }
    auto instante = ler_timestamp_utc(snap.timestamp);
    if (instante.has_value() && std::difftime(agora_utc, *instante) > limite_obsolescencia_seg_) {
        alarmes.push_back({"AQUISICAO_OBSOLETA", "Dados antigos na planta", "aviso"});
    }
    return alarmes;
}

void Controlador::carregar_estado(const std::filesystem::path& caminho_estado) {
    if (!std::filesystem::exists(caminho_estado)) return;
    try {
        Json st = Json::analisar(ler_arquivo(caminho_estado));
        ultima_sessao_ = st.em("sessao").como_texto();
        ultimo_ciclo_ = st.em("ultimo_ciclo").como_inteiro();
        ultimo_id_emitido_ = st.em("ultimo_id").como_inteiro();
    } catch (const std::exception&) {
        ultima_sessao_.clear();
        ultimo_ciclo_ = 0;
        ultimo_id_emitido_ = 0;
    }
}

void Controlador::salvar_estado(const std::filesystem::path& caminho_estado) const {
    Json st = Json::novo_objeto();
    st.obj["sessao"] = Json::texto(ultima_sessao_);
    st.obj["ultimo_ciclo"] = Json::inteiro(ultimo_ciclo_);
    st.obj["ultimo_id"] = Json::inteiro(ultimo_id_emitido_);
    gravar_atomico(caminho_estado, st);
}

ResultadoCiclo Controlador::executar_ciclo(const std::filesystem::path& diretorio_dados,
                                           std::time_t agora_utc) {
    // 1. Ler e validar planta.json (se falhar, nao sobrescreve telemetria nem comando).
    SnapshotPlanta snap = validar_planta(ler_arquivo(diretorio_dados / "planta.json"));

    // 2. Restaurar estado salvo entre chamadas --uma-vez e detectar reinicio de sessao.
    auto caminho_estado = diretorio_dados / "controlador_estado.json";
    carregar_estado(caminho_estado);
    if (ultima_sessao_ != snap.sessao) {
        ultima_sessao_ = snap.sessao;
        ultimo_ciclo_ = 0;
        ultimo_id_emitido_ = snap.ultimo_comando;
    }

    // 3. Avaliar alarmes e aplicar politica de controle (Strategy).
    auto alarmes = avaliar_alarmes(snap, agora_utc);
    Atuadores desejada = politica_->decidir(snap.nivel, snap.temperatura, snap.atuadores);

    // 4. Emitir comando somente se for um ciclo novo (evita duplicar ao reler o mesmo ciclo).
    std::optional<long long> id_emitido;
    if (snap.ciclo > ultimo_ciclo_) {
        long long novo_id = std::max(ultimo_id_emitido_, snap.ultimo_comando) + 1;
        Json cmd = Json::novo_objeto();
        cmd.obj["versao"] = Json::inteiro(1);
        cmd.obj["sessao"] = Json::texto(snap.sessao);
        cmd.obj["id"] = Json::inteiro(novo_id);
        cmd.obj["atuadores"] = atuadores_para_json(desejada);
        gravar_atomico(diretorio_dados / "comando_planta.json", cmd);

        ultimo_ciclo_ = snap.ciclo;
        ultimo_id_emitido_ = novo_id;
        id_emitido = novo_id;
        salvar_estado(caminho_estado);
    }

    // 5. Publicar telemetria validada para o supervisor.
    Json tel = Json::novo_objeto();
    tel.obj["versao"] = Json::inteiro(1);
    tel.obj["sessao"] = Json::texto(snap.sessao);
    tel.obj["ciclo"] = Json::inteiro(snap.ciclo);
    tel.obj["timestamp"] = Json::texto(snap.timestamp);
    Json leituras = Json::nova_lista();
    leituras.lista.push_back(medicao_para_json(snap.nivel));
    leituras.lista.push_back(medicao_para_json(snap.temperatura));
    tel.obj["leituras"] = leituras;
    tel.obj["atuadores"] = atuadores_para_json(snap.atuadores);
    tel.obj["ultimo_comando"] = Json::inteiro(snap.ultimo_comando);
    tel.obj["erro_comando"] = snap.erro_comando.has_value() ? Json::texto(*snap.erro_comando) : Json::nulo();
    tel.obj["motivo_seguro"] = snap.motivo_seguro.has_value() ? Json::texto(*snap.motivo_seguro) : Json::nulo();
    tel.obj["politica"] = Json::texto(politica_->nome());

    Json j_alarmes = Json::nova_lista();
    for (const auto& a : alarmes) {
        Json ja = Json::novo_objeto();
        ja.obj["codigo"] = Json::texto(a.codigo);
        ja.obj["mensagem"] = Json::texto(a.mensagem);
        ja.obj["severidade"] = Json::texto(a.severidade);
        j_alarmes.lista.push_back(ja);
    }
    tel.obj["alarmes"] = j_alarmes;
    gravar_atomico(diretorio_dados / "telemetria.json", tel);

    return ResultadoCiclo{snap, alarmes, id_emitido, desejada};
}
