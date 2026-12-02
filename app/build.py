#!/usr/bin/env python3
"""Assemble la page autonome `dist/index.html` et, avec `--firebase`, le dossier de staging `web/`.

Rétrocompatibilité stricte :
  python app/build.py                  -> écrit dist/index.html (identique à avant)
  python app/build.py <chemin.html>    -> écrit <chemin.html>
  python app/build.py --firebase [--web-dir <dossier>]
                                       -> écrit dist/index.html puis assemble web/{app.html,index.html,manifest.json}
"""
import argparse
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(ROOT, '..'))

SRC_FILES = [
    '20_physics.js', '21_nbody.js', '22_smallbody.js', '23_events.js', '24_moons.js',
    '25_future.js', '26_orbits.js', '27_lens.js', '28_dust.js', '29_cone.js',
    '30_gen.js', '40_render.js', '60_app.js',
]

GEN_FILES = [
    'data.js', 'data2.js', 'ephem.js', 'data3.js', 'data4.js', 'data5.js', 'data6.js',
    'data7.js', 'data8.js', 'data9.js', 'data10.js', 'data11.js', 'data12.js', 'data13.js',
    'data14.js', 'sun_rgb.js', 'data15.js', 'data16.js', 'data17.js', 'data18.js', 'data19.js',
    'proton_pdf.js', 'water_qm.js', 'laniakea.js', 'data20.js', 'nbody.js', 'transits.js',
    'mist_life.js', 'lunes.js',
]


def _rd(rel: str) -> str:
    with open(os.path.join(ROOT, rel), encoding='utf-8') as f:
        return f.read()


def _write_atomic(path: str, content: str) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + '.tmp'
    with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
        f.write(content)
    os.replace(tmp, path)


def build_html() -> str:
    html = _rd('src/index.html')
    js = '\n'.join(_rd('src/' + f) for f in SRC_FILES)
    data = ''.join(_rd('gen/' + f) for f in GEN_FILES)
    out = html.replace('/*__DATA__*/', data).replace('/*__JS__*/', js)
    assert '/*__DATA__*/' not in out and '/*__JS__*/' not in out
    return out


def stage_firebase(compiled_html: str, web_dir: str) -> list[str]:
    """Assemble web/{app.html, index.html, manifest.json} prêt pour infra/firebase.json (`public: "web"`)."""
    infra = os.path.join(REPO, 'infra')
    gate_src = os.path.join(infra, 'web_auth_gate.html')
    manifest_src = os.path.join(infra, 'manifest.json')
    if not os.path.isfile(gate_src):
        raise FileNotFoundError(f'Portail auth introuvable : {gate_src}')
    if not os.path.isfile(manifest_src):
        raise FileNotFoundError(f'Manifeste PWA introuvable : {manifest_src}')

    os.makedirs(web_dir, exist_ok=True)
    app_dst = os.path.join(web_dir, 'app.html')
    index_dst = os.path.join(web_dir, 'index.html')
    manifest_dst = os.path.join(web_dir, 'manifest.json')

    _write_atomic(app_dst, compiled_html)
    shutil.copyfile(gate_src, index_dst)
    shutil.copyfile(manifest_src, manifest_dst)
    return [app_dst, index_dst, manifest_dst]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description='Assemble le simulateur web autonome et (optionnel) le dossier Firebase web/.')
    ap.add_argument('dst', nargs='?', help='Chemin de sortie HTML (défaut : dist/index.html)')
    ap.add_argument('--firebase', action='store_true', help='Prépare aussi le dossier web/ (app.html, index.html, manifest.json)')
    ap.add_argument('--web-dir', default=os.path.join(REPO, 'web'), help='Dossier cible pour --firebase (défaut : <repo>/web)')
    args = ap.parse_args(argv)

    out = build_html()
    dst = args.dst or os.path.join(REPO, 'dist', 'index.html')
    _write_atomic(dst, out)
    print('écrit', dst, round(len(out.encode('utf-8')) / 1024), 'ko')

    if args.firebase:
        written = stage_firebase(out, args.web_dir)
        for p in written:
            print('staging firebase :', p, round(os.path.getsize(p) / 1024), 'ko')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
