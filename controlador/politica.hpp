#ifndef CONTROLADOR_POLITICA_HPP
#define CONTROLADOR_POLITICA_HPP

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

struct Medicao {
    std::string tag;
    std::string tipo;
    std::optional<double> valor;
    std::string unidade;
    std::string status;

    bool operando() const { return status == "operando" && valor.has_value(); }
};

struct Atuadores {
    double bomba = 0.0;
    double aquecedor = 0.0;
};

// Padrao Strategy (modulo 05 do curso): interface comum para politicas de controle.
class PoliticaControle {
public:
    virtual ~PoliticaControle() = default;
    virtual std::string nome() const = 0;
    virtual Atuadores decidir(const Medicao& nivel,
                              const Medicao& temperatura,
                              const Atuadores& atuacao_atual) const = 0;
};

// Estrategia 1: On-Off com histerese (zona morta).
// Liga abaixo do minimo, desliga acima do maximo e mantem o estado dentro da faixa.
class PoliticaHisterese : public PoliticaControle {
public:
    PoliticaHisterese(double nivel_min = 45.0, double nivel_max = 55.0,
                      double temp_min = 28.0, double temp_max = 32.0)
        : nivel_min_(nivel_min), nivel_max_(nivel_max),
          temp_min_(temp_min), temp_max_(temp_max) {
        if (nivel_min_ >= nivel_max_ || temp_min_ >= temp_max_) {
            throw std::invalid_argument("faixa de histerese invalida");
        }
    }

    std::string nome() const override { return "histerese"; }

    Atuadores decidir(const Medicao& nivel,
                      const Medicao& temperatura,
                      const Atuadores& atuacao_atual) const override {
        Atuadores saida{0.0, 0.0};
        if (nivel.operando()) {
            if (*nivel.valor < nivel_min_) saida.bomba = 80.0;
            else if (*nivel.valor > nivel_max_) saida.bomba = 0.0;
            else saida.bomba = atuacao_atual.bomba;
        }
        if (temperatura.operando()) {
            if (*temperatura.valor < temp_min_) saida.aquecedor = 75.0;
            else if (*temperatura.valor > temp_max_) saida.aquecedor = 0.0;
            else saida.aquecedor = atuacao_atual.aquecedor;
        }
        return saida;
    }

private:
    double nivel_min_;
    double nivel_max_;
    double temp_min_;
    double temp_max_;
};

// Estrategia 2: Controle proporcional simples.
// Calcula atuacao proporcional ao erro (setpoint - medicao), limitado em [0, 100].
class PoliticaProporcional : public PoliticaControle {
public:
    PoliticaProporcional(double setpoint_nivel = 50.0, double kp_nivel = 6.0,
                         double setpoint_temp = 30.0, double kp_temp = 8.0)
        : sp_nivel_(setpoint_nivel), kp_nivel_(kp_nivel),
          sp_temp_(setpoint_temp), kp_temp_(kp_temp) {
        if (kp_nivel_ < 0.0 || kp_temp_ < 0.0) {
            throw std::invalid_argument("ganho proporcional nao pode ser negativo");
        }
    }

    std::string nome() const override { return "proporcional"; }

    Atuadores decidir(const Medicao& nivel,
                      const Medicao& temperatura,
                      const Atuadores& /*atuacao_atual*/) const override {
        Atuadores saida{0.0, 0.0};
        if (nivel.operando()) {
            double u = 33.33 + kp_nivel_ * (sp_nivel_ - *nivel.valor);
            saida.bomba = std::round(std::clamp(u, 0.0, 100.0) * 100.0) / 100.0;
        }
        if (temperatura.operando()) {
            double u = 26.67 + kp_temp_ * (sp_temp_ - *temperatura.valor);
            saida.aquecedor = std::round(std::clamp(u, 0.0, 100.0) * 100.0) / 100.0;
        }
        return saida;
    }

private:
    double sp_nivel_;
    double kp_nivel_;
    double sp_temp_;
    double kp_temp_;
};

inline std::unique_ptr<PoliticaControle> criar_politica(const std::string& nome) {
    if (nome == "histerese") return std::make_unique<PoliticaHisterese>();
    if (nome == "proporcional") return std::make_unique<PoliticaProporcional>();
    throw std::invalid_argument("politica desconhecida: " + nome);
}

#endif
