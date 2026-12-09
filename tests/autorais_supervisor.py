"""Testes autorais Python: telemetria, RepositorioSQLite e integração ponta a ponta."""

from contextlib import closing
import csv
from datetime import datetime, timedelta, timezone
import io
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import unittest

from planta.simulador import Planta, gravar_json
from supervisor.repositorio import RepositorioSQLite
from supervisor.telemetria import carregar_telemetria, validar_telemetria


def _exemplo_tel(sessao="s1", ciclo=1, nivel=50.0, temp=25.0, ts=None):
    ts = ts or datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    return {
        "versao": 1, "sessao": sessao, "ciclo": ciclo, "timestamp": ts,
        "leituras": [
            {"tag": "LT-01", "tipo": "nivel", "valor": nivel, "unidade": "%", "status": "operando"},
            {"tag": "TT-01", "tipo": "temperatura", "valor": temp, "unidade": "C", "status": "operando"},
        ],
        "atuadores": {"bomba": 30.0, "aquecedor": 20.0},
        "ultimo_comando": 0, "erro_comando": None, "motivo_seguro": None, "alarmes": [],
    }


class TestSupervisorSimples(unittest.TestCase):
    def test_validacao_e_obsolescencia(self):
        agora = datetime(2026, 11, 30, 0, 0, 20, tzinfo=timezone.utc)
        ts = (agora - timedelta(seconds=16)).strftime("%Y-%m-%dT%H:%M:%SZ")
        tel = validar_telemetria(_exemplo_tel(ts=ts))
        self.assertTrue(tel.obsoleta(15.0, agora))
        self.assertFalse(tel.obsoleta(20.0, agora))

        with tempfile.TemporaryDirectory() as td:
            with self.assertRaises(FileNotFoundError):
                carregar_telemetria(Path(td) / "telemetria.json")
            (Path(td) / "telemetria.json").write_text("{", encoding="utf-8")
            with self.assertRaises(ValueError):
                carregar_telemetria(Path(td) / "telemetria.json")

    def test_sqlite_deduplica_e_exporta_csv(self):
        with closing(sqlite3.connect(":memory:")) as conn:
            repo = RepositorioSQLite(conn)
            t1 = validar_telemetria(_exemplo_tel("sA", 1, 48.0, 26.0))
            t2 = validar_telemetria(_exemplo_tel("sA", 2, 51.0, 27.0))

            self.assertTrue(repo.adicionar(t1))
            self.assertFalse(repo.adicionar(t1))  # atualizar a tela não duplica
            self.assertTrue(repo.adicionar(t2))
            self.assertEqual(len(repo.listar("sA")), 2)

            linhas = list(csv.DictReader(io.StringIO(repo.exportar_csv("sA"))))
            self.assertEqual(len(linhas), 2)
            self.assertEqual(linhas[1]["nivel"], "51.0")

    def test_fluxo_completo_planta_controlador_sqlite(self):
        binario = Path(os.environ.get("POO_CONTROLADOR", str(Path("build/controlador").resolve())))
        if not binario.exists():
            self.skipTest("Controlador nao compilado")

        with tempfile.TemporaryDirectory() as td:
            dados = Path(td)
            planta = Planta(seed=7, sessao="e2e")
            with closing(sqlite3.connect(dados / "historico.db")) as conn:
                repo = RepositorioSQLite(conn)
                for ciclo_esperado in (1, 2):
                    est = planta.passo(dados / "comando_planta.json")
                    gravar_json(dados / "planta.json", est)
                    res = subprocess.run([str(binario), "--dados", str(dados), "--uma-vez"],
                                         capture_output=True, text=True, timeout=10)
                    self.assertEqual(res.returncode, 0, res.stderr)
                    tel = carregar_telemetria(dados / "telemetria.json")
                    self.assertEqual(tel.ciclo, ciclo_esperado)
                    self.assertTrue(repo.adicionar(tel))
                self.assertEqual(len(repo.listar("e2e")), 2)
