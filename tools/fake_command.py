#!/usr/bin/env python3
"""Demo: anahtarı olmayan biri ajan portuna sahte komut yazar (Faz 6, K-076).

Kullanım (deney düzeni ve köprü açıkken, depo kökünden):
    python3 tools/fake_command.py                    # kazı çukuruna (14,5; 0) git
    python3 tools/fake_command.py --x 0 --y 14.6 --count 3

Tehdit modeli (docs/protocol.md §2): porta erişebilen ama anahtarı olmayan bir
süreç. Betik gerçek anahtarı (secrets/) hiç okumaz; GOTO_CMD'yi her çalışmada
rastgele üretilen bir anahtarla imzalar. Kart çerçeveyi HMAC adımında düşürür,
STATUS.err_auth'u artırır ve cevap vermez (§4.7). Araç kıpırdamaz; demo paneli
sayacın artışını "Kart · AUTH" balonuyla gösterir.

Port köprüyle paylaşılır, bu yüzden yalnız yazmak için açılır:
- pyserial ve Link kullanılmaz: ikisi de açarken giriş tamponunu boşaltır.
  Tampon çekirdekte ortaktır; köprünün henüz okumadığı baytlar silinirdi.
- Port ayarına (hız, DTR) dokunulmaz; köprünün ayarı geçerli kalır.
- Her çerçeve tek write() çağrısıyla gider: Linux'ta tty'ye yazma çağrı başına
  bütün yazılır, köprünün çerçeveleriyle karışmaz.
"""
from __future__ import annotations

import argparse
import os
import secrets
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "shared" / "protocol" / "python"))

from ika_protocol import frame as fr   # noqa: E402
from ika_protocol import messages as m   # noqa: E402
from ika_protocol.link import AGENT_PORT   # noqa: E402

GAP_S = 0.2     # birden çok çerçevede aralık


def fake_goto(x_m: float, y_m: float) -> bytes:
    """Rastgele anahtar ve rastgele oturum kimliğiyle imzalı GOTO_CMD (hat baytları).
    Sayaç ve zaman uydurma: kart HMAC'ten önce bunlara bakmaz (§4.7, adım 4 < 5, 6)."""
    msg = m.GotoCmd(round(x_m * 100), round(y_m * 100), 0, 0, 0, 0)
    f = fr.Frame(m.GotoCmd.ID, secrets.randbits(32), 0, msg.pack())
    return fr.encode_frame(f, secrets.token_bytes(32), secrets.randbits(32))


def main() -> int:
    ap = argparse.ArgumentParser(description="Ajan portuna yanlış anahtarla imzalı GOTO_CMD yazar.")
    ap.add_argument("--x", type=float, default=14.5, help="hedef x, m (varsayılan kazı çukuru)")
    ap.add_argument("--y", type=float, default=0.0, help="hedef y, m")
    ap.add_argument("--count", type=int, default=1, help="kaç çerçeve")
    args = ap.parse_args()

    try:
        fd = os.open(AGENT_PORT, os.O_WRONLY | os.O_NOCTTY)
    except OSError as e:
        print(f"ajan portu açılamadı: {e}")
        return 1
    try:
        for i in range(args.count):
            wire = fake_goto(args.x, args.y)
            os.write(fd, wire)
            print(f"sahte GOTO_CMD → ({args.x:g}; {args.y:g}) m, yanlış anahtar, "
                  f"{len(wire)} bayt: {wire.hex(' ')}")
            if i + 1 < args.count:
                time.sleep(GAP_S)
    finally:
        os.close(fd)
    print("Kart bu çerçeveyi HMAC adımında düşürür: cevap yok, STATUS.err_auth artar.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
