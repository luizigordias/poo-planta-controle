#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "controlador.hpp"

static int falhas = 0;

static void checar(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "FALHA: " << msg << '\n';
        ++falhas;
    }
}

static bool perto(double a, double b) { return std::fabs(a - b) < 0.05; }

int main() {
    // 1. Duas politicas (Strategy) com decisoes distintas para a mesma entrada
    Medicao nivel{"LT-01", "nivel", 48.0, "%", "operando"};
    Medicao temp{"TT-01", "temperatura", 29.0, "C", "operando"};
    Atuadores atual{10.0, 15.0};

    auto hist = criar_politica("histerese");
    auto prop = criar_politica("proporcional");
    auto d_hist = hist->decidir(nivel, temp, atual);
    auto d_prop = prop->decidir(nivel, temp, atual);

    checar(perto(d_hist.bomba, 10.0), "Histerese preserva estado na zona morta");
    checar(perto(d_prop.bomba, 45.33), "Proporcional calcula atuacao pelo erro");
    checar(!perto(d_hist.bomba, d_prop.bomba), "Politicas devem decidir diferente");

    // 2. Fronteiras e falha de sensor
    Medicao nivel_baixo{"LT-01", "nivel", 44.0, "%", "operando"};
    checar(perto(hist->decidir(nivel_baixo, temp, atual).bomba, 80.0), "Histerese liga abaixo de 45%");
    Medicao nivel_falha{"LT-01", "nivel", std::nullopt, "%", "falha"};
    checar(perto(prop->decidir(nivel_falha, temp, atual).bomba, 0.0), "Falha de sensor zera bomba");

    // 3. Validacao de unidade incompativel
    bool rejeitou = false;
    try {
        (void)Controlador::validar_planta(
            R"({"versao":1,"sessao":"s1","ciclo":1,"timestamp":"2026-11-30T00:00:00Z",)"
            R"("leituras":[{"tag":"LT-01","tipo":"nivel","valor":50,"unidade":"C","status":"operando"},)"
            R"({"tag":"TT-01","tipo":"temperatura","valor":25,"unidade":"C","status":"operando"}],)"
            R"("atuadores":{"bomba":0,"aquecedor":0},"ultimo_comando":0,"erro_comando":null,"motivo_seguro":null})");
    } catch (const std::exception&) {
        rejeitou = true;
    }
    checar(rejeitou, "Unidade invalida deve ser rejeitada");

    // 4. Alarmes (fronteiras 25% e 45 C + disparo + obsolescencia)
    Controlador ctrl(criar_politica("histerese"), 15);
    SnapshotPlanta snap{"s1", 1, "2026-11-30T00:00:00Z",
                        {"LT-01", "nivel", 25.0, "%", "operando"},
                        {"TT-01", "temperatura", 45.0, "C", "operando"},
                        {0.0, 0.0}, 0, std::nullopt, std::nullopt};
    std::tm t{}; t.tm_year = 126; t.tm_mon = 10; t.tm_mday = 30;
    std::time_t base = timegm(&t);
    checar(ctrl.avaliar_alarmes(snap, base + 15).empty(), "Fronteiras exatas nao disparam alarme");

    snap.nivel.valor = 20.0;
    snap.temperatura.valor = 50.0;
    checar(ctrl.avaliar_alarmes(snap, base + 20).size() == 3,
           "Deve disparar NIVEL_BAIXO, TEMP_ALTA e AQUISICAO_OBSOLETA");

    // 5. Unicidade de ciclo e reinicio de sessao
    auto dir = std::filesystem::temp_directory_path() / "teste_ctrl_simples";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string p1 =
        R"({"versao":1,"sessao":"sA","ciclo":1,"timestamp":"2026-11-30T00:00:00Z",)"
        R"("leituras":[{"tag":"LT-01","tipo":"nivel","valor":40,"unidade":"%","status":"operando"},)"
        R"({"tag":"TT-01","tipo":"temperatura","valor":25,"unidade":"C","status":"operando"}],)"
        R"("atuadores":{"bomba":0,"aquecedor":0},"ultimo_comando":0,"erro_comando":null,"motivo_seguro":null})";
    { std::ofstream f(dir / "planta.json"); f << p1; }
    auto r1 = ctrl.executar_ciclo(dir, base);
    auto r1_dup = ctrl.executar_ciclo(dir, base);
    checar(r1.id_comando_emitido == 1, "Ciclo 1 emite id 1");
    checar(!r1_dup.id_comando_emitido.has_value(), "Mesmo ciclo nao emite novo comando");

    std::filesystem::remove_all(dir);
    if (falhas == 0) {
        std::cout << "OK: testes autorais do controlador simplificado\n";
        return 0;
    }
    return 1;
}
