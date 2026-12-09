"""Padrão Repository: contrato abstrato e persistência SQLite deduplicada por (sessao, ciclo)."""

from abc import ABC, abstractmethod
import csv
import io
import sqlite3

from supervisor.telemetria import Telemetria


class RepositorioHistorico(ABC):
    @abstractmethod
    def adicionar(self, telemetria: Telemetria) -> bool:
        """Insere leitura; retorna True se inserida ou False se (sessao, ciclo) já existia."""

    @abstractmethod
    def listar(self, sessao: str | None = None) -> list[dict]:
        """Retorna registros em ordem crescente de ciclo."""

    @abstractmethod
    def listar_sessoes(self) -> list[str]:
        """Retorna sessões salvas no histórico."""

    def exportar_csv(self, sessao: str | None = None) -> str:
        registros = self.listar(sessao=sessao)
        buf = io.StringIO()
        campos = ["sessao", "ciclo", "timestamp", "nivel", "temperatura", "bomba", "aquecedor", "ultimo_comando"]
        writer = csv.DictWriter(buf, fieldnames=campos)
        writer.writeheader()
        for r in registros:
            writer.writerow({k: r[k] for k in campos})
        return buf.getvalue()


class RepositorioSQLite(RepositorioHistorico):
    def __init__(self, conexao: sqlite3.Connection):
        self._conexao = conexao
        with self._conexao:
            self._conexao.execute(
                """
                CREATE TABLE IF NOT EXISTS historico (
                    sessao TEXT NOT NULL,
                    ciclo INTEGER NOT NULL,
                    timestamp TEXT NOT NULL,
                    nivel REAL,
                    temperatura REAL,
                    bomba REAL NOT NULL,
                    aquecedor REAL NOT NULL,
                    ultimo_comando INTEGER NOT NULL,
                    PRIMARY KEY (sessao, ciclo)
                )
                """
            )

    def adicionar(self, telemetria: Telemetria) -> bool:
        with self._conexao:
            cur = self._conexao.execute(
                """
                INSERT INTO historico (sessao, ciclo, timestamp, nivel, temperatura, bomba, aquecedor, ultimo_comando)
                VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                ON CONFLICT (sessao, ciclo) DO NOTHING
                """,
                (
                    telemetria.sessao,
                    telemetria.ciclo,
                    telemetria.timestamp,
                    telemetria.valor_por_tipo("nivel"),
                    telemetria.valor_por_tipo("temperatura"),
                    telemetria.bomba,
                    telemetria.aquecedor,
                    telemetria.ultimo_comando,
                ),
            )
            return cur.rowcount == 1

    def listar(self, sessao: str | None = None) -> list[dict]:
        if sessao:
            sql = "SELECT sessao, ciclo, timestamp, nivel, temperatura, bomba, aquecedor, ultimo_comando FROM historico WHERE sessao = ? ORDER BY ciclo ASC"
            linhas = self._conexao.execute(sql, (sessao,)).fetchall()
        else:
            sql = "SELECT sessao, ciclo, timestamp, nivel, temperatura, bomba, aquecedor, ultimo_comando FROM historico ORDER BY rowid ASC"
            linhas = self._conexao.execute(sql).fetchall()
        chaves = ["sessao", "ciclo", "timestamp", "nivel", "temperatura", "bomba", "aquecedor", "ultimo_comando"]
        return [dict(zip(chaves, linha)) for linha in linhas]

    def listar_sessoes(self) -> list[str]:
        linhas = self._conexao.execute("SELECT DISTINCT sessao FROM historico ORDER BY rowid DESC").fetchall()
        return [linha[0] for linha in linhas]
