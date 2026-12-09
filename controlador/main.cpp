#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

#include "controlador.hpp"

int main(int argc, char* argv[]) {
    std::filesystem::path dados = "dados";
    bool uma_vez = false;
    std::string politica = "proporcional";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--ajuda") {
            std::cout << "Uso: controlador --dados dados [--uma-vez] [--politica proporcional|histerese]\n";
            return 0;
        } else if (arg == "--uma-vez") {
            uma_vez = true;
        } else if (arg == "--dados" && i + 1 < argc) {
            dados = argv[++i];
        } else if (arg == "--politica" && i + 1 < argc) {
            politica = argv[++i];
        } else {
            std::cerr << "Argumento invalido: " << arg << '\n';
            return 2;
        }
    }

    try {
        Controlador ctrl(criar_politica(politica));
        if (uma_vez) {
            auto r = ctrl.executar_ciclo(dados);
            std::cout << "ciclo=" << r.snapshot.ciclo << " politica=" << ctrl.nome_politica()
                      << " alarmes=" << r.alarmes.size() << '\n';
            return 0;
        }
        std::cout << "Controlador rodando (" << ctrl.nome_politica() << "). Ctrl+C para sair.\n";
        while (true) {
            try {
                auto r = ctrl.executar_ciclo(dados);
                if (r.id_comando_emitido.has_value()) {
                    std::cout << "ciclo=" << r.snapshot.ciclo << " cmd=" << *r.id_comando_emitido
                              << " ack=" << r.snapshot.ultimo_comando << '\n' << std::flush;
                }
            } catch (const std::exception& e) {
                std::cerr << "[aviso] " << e.what() << '\n' << std::flush;
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << '\n';
        return 1;
    }
}
