#ifndef CONTROLADOR_JSON_UTIL_HPP
#define CONTROLADOR_JSON_UTIL_HPP

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// Utilitario JSON minimo (sem regex e sem dependencias externas) para compilar direto na CI.
class Json {
public:
    enum class Tipo { Nulo, Booleano, Inteiro, Real, Texto, Lista, Objeto };

    Tipo tipo = Tipo::Nulo;
    bool b = false;
    long long i = 0;
    double d = 0.0;
    std::string s;
    std::vector<Json> lista;
    std::map<std::string, Json> obj;

    static Json nulo() { return Json{}; }
    static Json booleano(bool v) { Json j; j.tipo = Tipo::Booleano; j.b = v; return j; }
    static Json inteiro(long long v) { Json j; j.tipo = Tipo::Inteiro; j.i = v; return j; }
    static Json real(double v) {
        if (!std::isfinite(v)) throw std::invalid_argument("numero nao finito");
        Json j; j.tipo = Tipo::Real; j.d = v; return j;
    }
    static Json texto(const std::string& v) { Json j; j.tipo = Tipo::Texto; j.s = v; return j; }
    static Json nova_lista() { Json j; j.tipo = Tipo::Lista; return j; }
    static Json novo_objeto() { Json j; j.tipo = Tipo::Objeto; return j; }

    bool eh_numero() const { return tipo == Tipo::Inteiro || tipo == Tipo::Real; }
    double como_numero() const {
        if (tipo == Tipo::Inteiro) return static_cast<double>(i);
        if (tipo == Tipo::Real) return d;
        throw std::invalid_argument("campo nao e numerico");
    }
    long long como_inteiro() const {
        if (tipo != Tipo::Inteiro) throw std::invalid_argument("campo nao e inteiro");
        return i;
    }
    const std::string& como_texto() const {
        if (tipo != Tipo::Texto) throw std::invalid_argument("campo nao e texto");
        return s;
    }
    const Json& em(const std::string& chave) const {
        if (tipo != Tipo::Objeto) throw std::invalid_argument("esperado objeto JSON");
        auto it = obj.find(chave);
        if (it == obj.end()) throw std::invalid_argument("campo ausente: " + chave);
        return it->second;
    }

    std::string serializar() const {
        std::ostringstream out;
        if (tipo == Tipo::Nulo) {
            out << "null";
        } else if (tipo == Tipo::Booleano) {
            out << (b ? "true" : "false");
        } else if (tipo == Tipo::Inteiro) {
            out << i;
        } else if (tipo == Tipo::Real) {
            std::ostringstream f;
            f << std::setprecision(15) << d;
            std::string txt = f.str();
            if (txt.find('.') == std::string::npos && txt.find('e') == std::string::npos) txt += ".0";
            out << txt;
        } else if (tipo == Tipo::Texto) {
            out << '"';
            for (char c : s) {
                if (c == '"') out << "\\\"";
                else if (c == '\\') out << "\\\\";
                else if (c == '\n') out << "\\n";
                else out << c;
            }
            out << '"';
        } else if (tipo == Tipo::Lista) {
            out << '[';
            for (std::size_t k = 0; k < lista.size(); ++k) {
                if (k > 0) out << ", ";
                out << lista[k].serializar();
            }
            out << ']';
        } else {
            out << '{';
            bool primeiro = true;
            for (const auto& par : obj) {
                if (!primeiro) out << ", ";
                primeiro = false;
                out << texto(par.first).serializar() << ": " << par.second.serializar();
            }
            out << '}';
        }
        return out.str();
    }

    static Json analisar(const std::string& entrada) {
        std::size_t pos = 0;
        Json raiz = ler_valor(entrada, pos);
        pular_espacos(entrada, pos);
        if (pos != entrada.size()) throw std::runtime_error("conteudo extra no JSON");
        return raiz;
    }

private:
    static void pular_espacos(const std::string& e, std::size_t& p) {
        while (p < e.size() && std::isspace(static_cast<unsigned char>(e[p]))) ++p;
    }

    static std::string ler_texto(const std::string& e, std::size_t& p) {
        if (p >= e.size() || e[p++] != '"') throw std::runtime_error("string invalida");
        std::string res;
        while (p < e.size()) {
            char c = e[p++];
            if (c == '"') return res;
            if (c == '\\') {
                if (p >= e.size()) throw std::runtime_error("escape incompleto");
                char esc = e[p++];
                if (esc == 'n') res.push_back('\n');
                else if (esc == 't') res.push_back('\t');
                else if (esc == 'r') res.push_back('\r');
                else res.push_back(esc);
            } else {
                res.push_back(c);
            }
        }
        throw std::runtime_error("string nao fechada");
    }

    static Json ler_numero(const std::string& e, std::size_t& p) {
        std::size_t ini = p;
        bool real_flag = false;
        if (e[p] == '-') ++p;
        while (p < e.size() && std::isdigit(static_cast<unsigned char>(e[p]))) ++p;
        if (p < e.size() && e[p] == '.') {
            real_flag = true; ++p;
            while (p < e.size() && std::isdigit(static_cast<unsigned char>(e[p]))) ++p;
        }
        if (p < e.size() && (e[p] == 'e' || e[p] == 'E')) {
            real_flag = true; ++p;
            if (p < e.size() && (e[p] == '+' || e[p] == '-')) ++p;
            while (p < e.size() && std::isdigit(static_cast<unsigned char>(e[p]))) ++p;
        }
        std::string tok = e.substr(ini, p - ini);
        if (tok.empty() || tok == "-") throw std::runtime_error("numero invalido");
        if (!real_flag) {
            std::size_t idx = 0;
            long long v = std::stoll(tok, &idx);
            if (idx == tok.size()) return inteiro(v);
        }
        char* fim = nullptr;
        double v = std::strtod(tok.c_str(), &fim);
        if (fim != tok.c_str() + tok.size() || !std::isfinite(v)) throw std::runtime_error("real invalido");
        return real(v);
    }

    static Json ler_valor(const std::string& e, std::size_t& p) {
        pular_espacos(e, p);
        if (p >= e.size()) throw std::runtime_error("JSON vazio ou incompleto");
        char c = e[p];
        if (c == '"') return texto(ler_texto(e, p));
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return ler_numero(e, p);
        if (e.compare(p, 4, "true") == 0) { p += 4; return booleano(true); }
        if (e.compare(p, 5, "false") == 0) { p += 5; return booleano(false); }
        if (e.compare(p, 4, "null") == 0) { p += 4; return nulo(); }
        if (c == '[') {
            ++p;
            Json j = nova_lista();
            pular_espacos(e, p);
            if (p < e.size() && e[p] == ']') { ++p; return j; }
            while (true) {
                j.lista.push_back(ler_valor(e, p));
                pular_espacos(e, p);
                if (p >= e.size()) throw std::runtime_error("lista nao fechada");
                if (e[p] == ']') { ++p; return j; }
                if (e[p++] != ',') throw std::runtime_error("esperada ',' na lista");
            }
        }
        if (c == '{') {
            ++p;
            Json j = novo_objeto();
            pular_espacos(e, p);
            if (p < e.size() && e[p] == '}') { ++p; return j; }
            while (true) {
                pular_espacos(e, p);
                std::string chave = ler_texto(e, p);
                pular_espacos(e, p);
                if (p >= e.size() || e[p++] != ':') throw std::runtime_error("esperado ':'");
                j.obj[chave] = ler_valor(e, p);
                pular_espacos(e, p);
                if (p >= e.size()) throw std::runtime_error("objeto nao fechado");
                if (e[p] == '}') { ++p; return j; }
                if (e[p++] != ',') throw std::runtime_error("esperada ',' no objeto");
            }
        }
        throw std::runtime_error("caractere invalido no JSON");
    }
};

#endif
