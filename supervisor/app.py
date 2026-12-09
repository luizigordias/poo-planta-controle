"""Supervisório Streamlit enxuto: lê telemetria.json e salva histórico em SQLite."""

from contextlib import closing
import os
from pathlib import Path
import sqlite3
import sys

RAIZ = Path(__file__).resolve().parents[1]
if str(RAIZ) not in sys.path:
    sys.path.insert(0, str(RAIZ))

import pandas as pd
import streamlit as st

from supervisor.repositorio import RepositorioSQLite
from supervisor.telemetria import carregar_telemetria


def main():
    dados = Path(os.environ.get("POO_DADOS", "dados"))
    dados.mkdir(parents=True, exist_ok=True)
    limite_obs = float(os.environ.get("POO_LIMITE_OBSOLESCENCIA_S", "15"))

    st.title("Supervisório da planta didática")
    st.caption(f"Diretório: {dados}")

    if st.button("Atualizar"):
        st.rerun()

    with closing(sqlite3.connect(dados / "historico.db")) as conexao:
        repo = RepositorioSQLite(conexao)
        try:
            tel = carregar_telemetria(dados / "telemetria.json")
        except (FileNotFoundError, ValueError) as erro:
            st.error(f"Telemetria indisponível ou inválida: {erro}")
            return

        repo.adicionar(tel)

        idade = tel.idade_segundos()
        if tel.obsoleta(limite_obs):
            st.warning(f"Aquisição obsoleta: {idade:.1f}s (limite: {limite_obs:.0f}s).")

        c1, c2, c3, c4 = st.columns(4)
        c1.metric("Ciclo", tel.ciclo)
        c2.metric("Comando confirmado", tel.ultimo_comando)
        c3.metric("Bomba / Aquecedor", f"{tel.bomba:.0f}% / {tel.aquecedor:.0f}%")
        c4.metric("Idade", f"{idade:.1f} s")

        st.caption(f"Sessão: `{tel.sessao}` | UTC: `{tel.timestamp}` | Política: `{tel.politica or '-'}`")
        st.dataframe(pd.DataFrame(tel.leituras), use_container_width=True)

        if tel.alarmes:
            for a in tel.alarmes:
                st.warning(f"[{a['codigo']}] {a['mensagem']}")
        else:
            st.success("Sem alarmes ativos.")

        registros = repo.listar(sessao=tel.sessao)
        if registros:
            df = pd.DataFrame(registros).set_index("ciclo")
            g1, g2 = st.columns(2)
            with g1:
                st.line_chart(df[["nivel"]])
            with g2:
                st.line_chart(df[["temperatura"]])
            st.download_button("Exportar CSV", repo.exportar_csv(tel.sessao), "historico.csv", "text/csv")


if __name__ == "__main__":
    main()
