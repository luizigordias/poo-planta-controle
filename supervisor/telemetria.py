"""Leitura e validação simples de telemetria.json."""

from dataclasses import dataclass
from datetime import datetime, timezone
import json
import math
from pathlib import Path


@dataclass(frozen=True)
class Telemetria:
    sessao: str
    ciclo: int
    timestamp: str
    instante: datetime
    leituras: list[dict]
    bomba: float
    aquecedor: float
    ultimo_comando: int
    erro_comando: str | None
    motivo_seguro: str | None
    alarmes: list[dict]
    politica: str | None = None

    def idade_segundos(self, agora: datetime | None = None) -> float:
        ref = agora or datetime.now(timezone.utc)
        return max(0.0, (ref - self.instante).total_seconds())

    def obsoleta(self, limite_segundos: float = 15.0, agora: datetime | None = None) -> bool:
        return self.idade_segundos(agora) > limite_segundos

    def valor_por_tipo(self, tipo: str) -> float | None:
        for item in self.leituras:
            if item["tipo"] == tipo and item["status"] == "operando":
                return float(item["valor"])
        return None


def _numero_ok(v) -> bool:
    return type(v) in (int, float) and math.isfinite(v) and 0.0 <= float(v) <= 100.0


def validar_telemetria(doc) -> Telemetria:
    if not isinstance(doc, dict) or type(doc.get("versao")) is not int or doc["versao"] != 1:
        raise ValueError("telemetria invalida ou versao diferente de 1")
    sessao = doc.get("sessao")
    ciclo = doc.get("ciclo")
    if not isinstance(sessao, str) or not sessao.strip() or type(ciclo) is not int or ciclo <= 0:
        raise ValueError("sessao ou ciclo invalido")

    ts = doc.get("timestamp")
    if not isinstance(ts, str):
        raise ValueError("timestamp invalido")
    instante = datetime.strptime(ts, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc)

    leituras = doc.get("leituras")
    if not isinstance(leituras, list) or len(leituras) < 2:
        raise ValueError("leituras invalidas")
    unidades = {"nivel": "%", "temperatura": "C"}
    for l in leituras:
        if not isinstance(l, dict) or l.get("unidade") != unidades.get(l.get("tipo")):
            raise ValueError("tipo ou unidade incompativel na leitura")
        if l.get("status") == "operando" and not _numero_ok(l.get("valor")):
            raise ValueError("valor de leitura fora de [0, 100]")

    atuadores = doc.get("atuadores")
    if not isinstance(atuadores, dict) or set(atuadores) != {"bomba", "aquecedor"}:
        raise ValueError("atuadores invalidos")
    if not _numero_ok(atuadores["bomba"]) or not _numero_ok(atuadores["aquecedor"]):
        raise ValueError("valores de atuadores fora de [0, 100]")

    ultimo_cmd = doc.get("ultimo_comando")
    alarmes = doc.get("alarmes")
    if type(ultimo_cmd) is not int or ultimo_cmd < 0 or not isinstance(alarmes, list):
        raise ValueError("ultimo_comando ou alarmes invalido")

    return Telemetria(
        sessao=sessao,
        ciclo=ciclo,
        timestamp=ts,
        instante=instante,
        leituras=leituras,
        bomba=float(atuadores["bomba"]),
        aquecedor=float(atuadores["aquecedor"]),
        ultimo_comando=ultimo_cmd,
        erro_comando=doc.get("erro_comando"),
        motivo_seguro=doc.get("motivo_seguro"),
        alarmes=alarmes,
        politica=doc.get("politica"),
    )


def carregar_telemetria(caminho: Path) -> Telemetria:
    caminho = Path(caminho)
    if not caminho.exists():
        raise FileNotFoundError(f"arquivo ausente: {caminho}")
    try:
        doc = json.loads(caminho.read_text(encoding="utf-8"))
    except json.JSONDecodeError as erro:
        raise ValueError(f"JSON invalido: {erro}") from erro
    return validar_telemetria(doc)
