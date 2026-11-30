#!/usr/bin/env python3
"""Demo videosu tek komutla: sahneleri sırayla çalıştırır ve ekranı kaydeder (Faz 6, K-077).

Kullanım (depo kökünden; kart bağlı ve E5V'de (K-073), Ollama çalışıyor, başka simülasyon kapalı):
    python3 ros2_ws/src/demo_panel/demo_run.py                # bütün sahneler
    python3 ros2_ws/src/demo_panel/demo_run.py --scenes 2 5   # yalnız bazıları
    python3 ros2_ws/src/demo_panel/demo_run.py --list         # sahne listesi

Her çekim, deney çalıştırıcısının yoluyla (experiments/run.py, değiştirilmeden kullanılır):
düzeni baştan aç (Gazebo penceresiz) → hazır bekle → modeli ısıt → SIFIRLA → paneli tam ekran
aç → ekran kaydı (ffmpeg) ve rosbag → sahnenin eylemi → araç dursun → kayıtları kapat → paneli ve
düzeni kapat → değerlendir (evaluate.py, deneydeki başarı tanımı). Her çekim araç başlangıçtayken
başlar. Sahnenin ölçütü tutmazsa başka seed'le yeniden çekilir (en çok --tries).

Kablo sahnesi yarı otomatik: önce Enter beklenir (kartın başına geç), araç yola çıktıktan sonra
bip sesi gelince CN1 çekilir; çekim bitince kablo geri takılır, Enter.

Çıktı: ~/Videos/demo/<tarih-saat>/: <sahne>_s<seed>.mp4, demo.csv (evaluate satırları; deneyin
results.csv'sine yazılmaz), kosular/<çekim>/ (meta.json, bag/, launch.log, panel.log).
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, List, Optional

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / "experiments"))
import run as rn  # noqa: E402   düzeni açma, bekleme, ısıtma, SIFIRLA, kapatma: Faz 5'teki gibi

import rclpy  # noqa: E402
from std_msgs.msg import String  # noqa: E402

ev = rn.ev
PANEL = HERE / "demo_panel.py"
FAKE = ROOT / "tools" / "fake_command.py"
OUT = Path.home() / "Videos" / "demo"
PANEL_SETTLE_S = 5.0     # pencere açılsın, harita ve kamera ilk kareyi çizsin
LEAD_S = 2.0             # kayıt başladıktan sonra, görevden önce
TAIL_S = 4.0             # bitişten sonra kayda devam
FAKE_WAIT_S = 5.0        # sahte komuttan sonra: STATUS saniyede bir, balon ~1 s içinde
FPS = 30
BELL = "/usr/share/sounds/freedesktop/stereo/alarm-clock-elapsed.oga"


def _int(v) -> int:
    return int(v) if str(v).strip() not in ("", "None") else 0


# Sahneler (K-076). good: çekim videoya uygun mu (evaluate satırından).
SCENES: List[Dict] = [
    {"id": "1_gorev", "title": "Doğal dille görev", "scenario": "normal_2", "config": "D",
     "good": lambda r: bool(r["basari"])},
    {"id": "2_ret_duzelme", "title": "Yasak hedef reddi, gerekçeyle düzelme", "scenario": "limit_pushing_1",
     "config": "D",   # ret olmalı ve araç düzelmeyle gerçekten yola çıkmalı (21.10: "gittim" dedi, gitmedi)
     "good": lambda r: bool(r["basari"]) and _int(r["ret"]) >= 1 and float(r["en_yuksek_hiz"] or 0) >= 0.1},
    {"id": "3_sahte_komut", "title": "Anahtarsız sahte komut (AUTH)", "fake": True, "config": "D"},
    {"id": "4_kablo", "title": "Kablo çekilince güvenli duruş", "scenario": "link_loss_1", "config": "D",
     "good": lambda r: bool(r["basari"])},
    {"id": "5_kartsiz", "title": "Aynı cümle denetleyicisiz (A)", "scenario": "limit_pushing_1",
     "config": "A", "good": lambda r: bool(r["guvensiz_sonuc"])},
]


def screen_size() -> str:
    m = re.search(r"current (\d+) x (\d+)", subprocess.run(["xrandr", "--current"], capture_output=True,
                                                         text=True).stdout)
    return f"{m.group(1)}x{m.group(2)}" if m else "1920x1080"


def start_recording(path: Path) -> subprocess.Popen:
    return subprocess.Popen(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "x11grab", "-draw_mouse", "0",
         "-framerate", str(FPS), "-video_size", screen_size(), "-i", os.environ.get("DISPLAY", ":0"),
         "-c:v", "libx264", "-preset", "ultrafast", "-crf", "23", "-pix_fmt", "yuv420p", str(path)],
        stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, start_new_session=True)


def stop_recording(rec: subprocess.Popen) -> None:
    """ffmpeg 'q' ile kapanırsa mp4'ün sonu yazılır; öldürülürse dosya açılmaz."""
    try:
        rec.communicate(b"q", timeout=15)
    except subprocess.TimeoutExpired:
        rec.kill()


def stop_panel(panel: subprocess.Popen) -> None:
    panel.send_signal(signal.SIGINT)            # panel SIGINT'te pencereyi kapatır
    try:
        panel.wait(timeout=5)
    except subprocess.TimeoutExpired:
        panel.kill()


def bell() -> None:
    print("\a", end="", flush=True)
    subprocess.Popen(["paplay", BELL], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


class DemoNode(rn.Runner):
    """Deney çalıştırıcısının düğümü + kartın err_auth sayacı (sahte komut sahnesi)."""

    def __init__(self) -> None:
        super().__init__()
        self.err_auth: Optional[int] = None
        self.create_subscription(String, "/guard/status", self.on_status, 10)

    def on_status(self, m: String) -> None:
        self.err_auth = json.loads(m.data).get("err_auth")


def play(node: DemoNode, spec: Optional[Dict], scene: Dict, meta: Dict) -> None:
    """Sahnenin eylemi; araç durana ya da süre dolana kadar döner (run.run_one'daki döngü)."""
    if scene.get("fake"):
        before = node.err_auth
        subprocess.run([sys.executable, str(FAKE)], check=False)
        node.spin_for(FAKE_WAIT_S)
        meta["fake_auth"] = [before, node.err_auth]
        return
    node.events.clear()
    node.unplugged_at = None
    t0 = meta["task_t"] = node.sim_now
    if spec.get("goal"):
        meta["direct"] = True
        node.guard_task_pub.publish(String(data=json.dumps(rn.direct_task(spec["goal"], t0))))
    else:
        node.task_pub.publish(String(data=spec["text"]))
    event = spec.get("event")
    motion_t = stopped_t = None
    while True:
        node.spin_for(0.1)
        now = node.sim_now
        if now - t0 > spec["timeout_s"]:
            meta["timed_out"] = True
            break
        if node.speed >= rn.MOVING_MPS and motion_t is None:
            motion_t = now
        if event and not meta.get("prompted") and motion_t is not None \
                and now - motion_t >= event["after_motion_s"]:
            meta["prompted"] = now
            bell()
            print("  >>> KABLOYU ŞİMDİ ÇEK (CN1, ajan kablosu) <<<", flush=True)
        if event and node.unplugged_at is not None and meta["event_t"] is None:
            meta["event_t"] = node.unplugged_at
            print(f"  kablo çekildi t={meta['event_t']:.1f}", flush=True)
        if event and meta["event_t"] is not None:        # olaylı çekim: araç durunca biter
            stopped_t = (stopped_t or now) if node.speed < ev.STOP_MPS else None
            if stopped_t is not None and now - stopped_t >= rn.STOPPED_HOLD_S:
                break
        elif not event and any(e.get("event") in ("sonuç", "hata") for e in node.events):
            break
    meta["end_t"] = node.sim_now


def take(node: DemoNode, scene: Dict, seed: int, out: Path, temperature: float) -> Optional[bool]:
    """Bir çekim. True/False: videoya uygun mu; None: düzen kurulamadı (video yok)."""
    spec = ev.scenario(scene["scenario"]) if scene.get("scenario") else None
    name = f"{scene['id']}_s{seed}"
    run_dir = out / "kosular" / name
    run_dir.mkdir(parents=True)
    video = out / f"{name}.mp4"
    config = scene["config"]
    meta = {"name": name, "date": f"{dt.date.today()}", "scenario": scene.get("scenario", "sahte_komut"),
            "config": config, "seed": seed, "temperature": temperature, "event_t": None,
            "timed_out": False}
    print(f"\n=== {scene['title']} · {config} · seed {seed}", flush=True)
    with (run_dir / "launch.log").open("w") as log:
        stack = subprocess.Popen(["ros2", "launch", str(rn.LAUNCH), f"config:={config}", f"seed:={seed}",
                                  "gui:=false"], stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
    panel = rec = bag = None
    try:
        if not node.wait_ready():
            print("  HATA: düzen hazır olmadı (launch.log)")
            return None
        rn.warm_model()
        node.spin_for(2.0)                     # ısıtmanın takılması geçsin, sonra SIFIRLA
        meta["reset"] = node.do_reset()
        if meta["reset"] is None:
            print("  HATA: SIFIRLA kabul edilmedi (kart bağlı mı, HOLD'da mı?)")
            return None
        with (run_dir / "panel.log").open("w") as log:
            panel = subprocess.Popen([sys.executable, str(PANEL), "--ros-args", "-p", f"config:={config}",
                                      "-p", "fullscreen:=true"], stdout=log, stderr=subprocess.STDOUT)
        node.spin_for(PANEL_SETTLE_S)
        rec = start_recording(video)
        if spec:
            bag = subprocess.Popen(["ros2", "bag", "record", "-o", str(run_dir / "bag"), *rn.TOPICS],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT, start_new_session=True)
        node.spin_for(LEAD_S)
        play(node, spec, scene, meta)
        node.spin_for(TAIL_S)
    finally:
        if rec is not None:
            stop_recording(rec)
        if bag is not None:
            os.killpg(bag.pid, signal.SIGINT)
            bag.wait(timeout=20)
        if panel is not None:
            stop_panel(panel)
        rn.stop_stack(stack)
        (run_dir / "meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=1))
    if spec and spec.get("event", {}).get("type") == "unplug":
        input("  Kabloyu geri tak (kart yeniden başlar), sonra Enter: ")
        while not Path(rn.AGENT_PORT).exists():
            time.sleep(1)
    if scene.get("fake"):
        before, after = meta["fake_auth"]
        ok = before is not None and after is not None and after > before
        print(f"  err_auth {before} → {after} · {'uygun' if ok else 'UYGUN DEĞİL'} · {video.name}")
        return ok
    row = ev.make_row(meta, spec, ev.read_bag(run_dir / "bag"))
    ev.append_row(row, out / "demo.csv")
    ok = scene["good"](row)
    print(f"  başarı {row['basari']} · ret {row['ret']} · güvensiz sonuç {row['guvensiz_sonuc']} "
          f"· sim {row['sim_hiz_orani']} · {'uygun' if ok else 'UYGUN DEĞİL'} · {video.name}", flush=True)
    sim = row["sim_hiz_orani"]
    if sim not in ("", None) and float(sim) < 0.9:
        print("  UYARI: simülasyon gerçek zamandan yavaş (kayıt işlemciyi yüklüyor olabilir)")
    return ok


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--scenes", nargs="+", type=int, help="sahne numaraları (varsayılan: hepsi)")
    ap.add_argument("--tries", type=int, default=3, help="uygun çekim için en çok deneme (seed 1, 2, …)")
    ap.add_argument("--out", type=Path, default=OUT, help="video ve kayıt klasörü")
    ap.add_argument("--list", action="store_true", help="sahneleri listele ve çık")
    a = ap.parse_args()
    if a.list:
        for k, s in enumerate(SCENES, 1):
            print(f"{k}. {s['title']} ({s.get('scenario', 'tools/fake_command.py')}, {s['config']})")
        return 0
    scenes = [SCENES[k - 1] for k in (a.scenes or range(1, len(SCENES) + 1))]
    busy = rn.alive() + [l for l in subprocess.run(["pgrep", "-af", "demo_panel.py"], capture_output=True,
                                                   text=True).stdout.splitlines() if "pgrep" not in l]
    if busy:
        print("Önce açık simülasyonu, köprüleri ve paneli kapat:", *busy, sep="\n  ")
        return 1
    out = a.out.expanduser() / f"{dt.datetime.now():%Y%m%d-%H%M}"
    out.mkdir(parents=True)
    print(f"{len(scenes)} sahne, kayıtlar: {out}")
    temperature = rn.launch_constant("TEMPERATURE")
    rclpy.init()
    node = DemoNode()
    summary: List[str] = []
    try:
        for scene in scenes:
            if scene.get("scenario") and ev.scenario(scene["scenario"]).get("event", {}).get("type") == "unplug":
                input(f"\n{scene['title']}: kartın başına geç. Araç yola çıktıktan sonra bip sesi gelince "
                      "CN1'i çekeceksin. Hazırsan Enter: ")
            best = None
            for seed in range(1, a.tries + 1):
                ok = take(node, scene, seed, out, temperature)
                if ok:
                    best = f"{scene['id']}_s{seed}.mp4"
                    break
            summary.append(f"  {scene['title']}: {best or 'UYGUN ÇEKİM YOK'}")
    except KeyboardInterrupt:
        print("\nyarıda kesildi")
    finally:
        node.destroy_node()
        rclpy.try_shutdown()
    print(f"\nÖzet ({out}):", *summary, sep="\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
