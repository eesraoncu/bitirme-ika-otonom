"""link.py'deki port adresleri: gerçek kart ya da sanal kart (K-075).

Adres modül yüklenirken okunur (köprü ve araçlar AGENT_PORT'u içe aktarır), bu
yüzden her durum modülün taze yüklenmesiyle denenir.
"""
from __future__ import annotations

import importlib
import sys
from pathlib import Path

import pytest

PROTO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(PROTO / "python"))

pytest.importorskip("serial")
from ika_protocol import link   # noqa: E402

SIM_AGENT = "/tmp/ika_sanal_kart/agent"
SIM_VEHICLE = "/tmp/ika_sanal_kart/vehicle"


def _reload(monkeypatch, agent, vehicle):
    for name, value in (("IKA_AGENT_PORT", agent), ("IKA_VEHICLE_PORT", vehicle)):
        if value is None:
            monkeypatch.delenv(name, raising=False)
        else:
            monkeypatch.setenv(name, value)
    return importlib.reload(link)


@pytest.fixture(autouse=True)
def _restore(monkeypatch):
    yield
    monkeypatch.undo()
    importlib.reload(link)   # sonraki testler ortamın gerçek hâlini görsün


def test_unset_is_real_board(monkeypatch):
    m = _reload(monkeypatch, None, None)
    assert m.AGENT_PORT == m.BOARD_AGENT_PORT
    assert m.VEHICLE_PORT == m.BOARD_VEHICLE_PORT
    assert m.AGENT_PORT.startswith("/dev/serial/by-id/")


def test_set_is_virtual_board(monkeypatch):
    m = _reload(monkeypatch, SIM_AGENT, SIM_VEHICLE)
    assert m.AGENT_PORT == SIM_AGENT
    assert m.VEHICLE_PORT == SIM_VEHICLE


def test_empty_is_real_board(monkeypatch):
    # IKA_AGENT_PORT= (boş) yanlışlıkla boş adrese bağlanmaya kalkmasın
    m = _reload(monkeypatch, "", "")
    assert m.AGENT_PORT == m.BOARD_AGENT_PORT
    assert m.VEHICLE_PORT == m.BOARD_VEHICLE_PORT


def test_channels_independent(monkeypatch):
    m = _reload(monkeypatch, SIM_AGENT, None)
    assert m.AGENT_PORT == SIM_AGENT
    assert m.VEHICLE_PORT == m.BOARD_VEHICLE_PORT
