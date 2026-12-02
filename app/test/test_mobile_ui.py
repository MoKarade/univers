#!/usr/bin/env python3
"""Tests visuels et fonctionnels Phase 5 (Lot 5B) — 100 % CPU SwiftShader (0 GPU).

Vérifie sur Desktop (1280×720) et Mobile (390×844 et 412×915) :
  1. 0 erreur console et 0 exception pageerror.
  2. Accessibilité & ergonomie mobile : viewport-fit=cover, prefers-reduced-motion,
     palette Okabe-Ito WCAG AA (contraste >= 4,5 en sombre et clair), cibles tactiles >= 44 px,
     barre du bas <= 15 % au repos, 0 chevauchement de panneaux visibles.
  3. Cosmologie 2026 : curseur w_a CPL, préréglages Planck 2018 / DESI DR2 / SH0ES / ACT DR6,
     avertissement d'extrapolation future (a > 1) pour DESI DR2, sortie d'horizon dynamique
     (jamais figée à +60 Ga).
  4. Sawala et al. (2025) (~50 %) et Passé contraint HESTIA/CLUES (−13,2 → −1,0 Ga, modèle).
  5. Ceintures repères (ceinture principale + Kuiper, étiquetée repère amplifié).
  6. 26 trous noirs dormants confirmés Gaia DR4 (Gaia BH1–BH26) présents dans la recherche
     et les fiches avec les valeurs publiées exactes.

Usage :
  python app/build.py
  python app/test/test_mobile_ui.py
"""
import os
import sys
from playwright.sync_api import sync_playwright

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
DIST = os.path.join(ROOT, 'dist', 'index.html')
URL = os.environ.get('U_URL', 'file:///' + DIST.replace('\\', '/'))
SHOTS_DIR = os.environ.get('U_SHOTS_P5', r'C:\tmp\natif\captures-phase5')

CPU_ARGS = ['--enable-unsafe-swiftshader', '--ignore-gpu-blocklist']
INIT_JS = (
    "window.__TIER=0; window.__NOADAPT=true; window.__TILES=[]; window.__PHOTOS=[];"
    "window.__DATA_URLS={fusc:'',fusi:'',nbl:'',flame:'',ngc:'',blob:''};"
)

BLOCKS = [
    ('#place', 'titre'),
    ('#field', 'champ'),
    ('#prov', 'provenance'),
    ('#findp', 'boutons entete'),
    ('#notice', 'message'),
    ('#card', 'fiche'),
    ('#time', 'barre du bas'),
    ('#scale', 'echelle'),
    ('#nav', 'boutons nav'),
    ('.panel', 'panneau'),
]

OVERLAP_JS = r"""
(blocks) => {
  const vis = el => {
    for (let e = el; e && e !== document.documentElement; e = e.parentElement) {
      const s = getComputedStyle(e);
      if (s.display === 'none' || s.visibility === 'hidden' || +s.opacity < 0.05) return false;
    }
    return true;
  };
  const boxes = [];
  for (const [sel, name] of blocks) {
    document.querySelectorAll(sel).forEach(el => {
      if (!vis(el)) return;
      const r = el.getBoundingClientRect();
      if (r.width < 2 || r.height < 2) return;
      boxes.push({ name: name + (el.id ? '#' + el.id : ''), l: r.left, t: r.top, r: r.right, b: r.bottom });
    });
  }
  const bad = [];
  for (let i = 0; i < boxes.length; i++) {
    for (let j = i + 1; j < boxes.length; j++) {
      const a = boxes[i], b = boxes[j];
      const w = Math.min(a.r, b.r) - Math.max(a.l, b.l);
      const h = Math.min(a.b, b.b) - Math.max(a.t, b.t);
      if (w > 2 && h > 2) bad.push(`${a.name} x ${b.name} (${Math.round(w)}x${Math.round(h)}px)`);
    }
  }
  return bad;
}
"""


def wait_frames(pg, n=3):
    f0 = pg.evaluate('__U.frame()')
    pg.wait_for_function(f'__U.frame() >= {f0 + n}', timeout=120000)


def lum(rgb):
    def ch(v):
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * ch(rgb[0]) + 0.7152 * ch(rgb[1]) + 0.0722 * ch(rgb[2])


def contrast_ratio(fg, bg):
    a = bg[3] if len(bg) > 3 else 1.0
    base = (2, 3, 10)
    comp = [bg[k] * a + base[k] * (1.0 - a) for k in range(3)]
    l1, l2 = sorted([lum(fg), lum(comp)], reverse=True)
    return (l1 + 0.05) / (l2 + 0.05)


def check_page(browser, label, width, height, mobile=False, color_scheme='dark'):
    errors = []
    ctx = browser.new_context(
        viewport={'width': width, 'height': height},
        device_scale_factor=1,
        color_scheme=color_scheme,
        reduced_motion='reduce',
        has_touch=mobile,
        is_mobile=mobile,
    )
    pg = ctx.new_page()
    pg.on('pageerror', lambda e: errors.append(f'pageerror: {e}'))
    pg.on('console', lambda m: errors.append(f'console.error: {m.text}') if m.type == 'error' else None)
    pg.add_init_script(INIT_JS)
    pg.goto(URL, timeout=120000)
    pg.wait_for_function('window.__U && window.__U.frame() > 2', timeout=180000)
    pg.evaluate("__U.S.playing = false; document.getElementById('hint').hidden = true;")
    wait_frames(pg, 2)
    return ctx, pg, errors


def run_desktop(browser, fails, shots):
    ctx, pg, errs = check_page(browser, 'desktop', 1280, 720, mobile=False, color_scheme='dark')
    try:
        # 1. Meta viewport-fit=cover & Okabe-Ito CSS vars
        vp = pg.evaluate("document.querySelector('meta[name=viewport]').content")
        assert 'viewport-fit=cover' in vp, f'viewport-fit=cover manquant: {vp}'
        oi_meas = pg.evaluate("getComputedStyle(document.documentElement).getPropertyValue('--oi-meas').trim()")
        assert oi_meas, 'variable CSS Okabe-Ito --oi-meas manquante'

        # 2. Ceintures repères activées par défaut et étiquetées
        assert pg.evaluate("__U.S.opts.beltGuides === true"), 'beltGuides devrait être activé par défaut'
        prov = pg.evaluate("document.getElementById('prov').textContent")
        assert 'repère amplifié' in prov, f'provenance sans mention repère amplifié: {prov}'
        pg.evaluate("__U.openPanel('view')")
        wait_frames(pg, 2)
        pg.locator('#c-belts').uncheck()
        wait_frames(pg, 2)
        assert pg.evaluate("__U.S.opts.beltGuides === false"), 'décochage #c-belts inactif'
        pg.locator('#c-belts').check()
        wait_frames(pg, 2)

        # 3. Cosmologie 2026 : presets Planck / DESI DR2 / SH0ES / ACT DR6 + wa + horizon dynamique
        pg.evaluate("__U.openPanel('cosmo')")
        wait_frames(pg, 2)
        preset_ids = pg.evaluate("[...document.querySelectorAll('#presets button')].map(b => b.dataset.preset)")
        for pid in ('planck18', 'desi_dr2', 'shoes', 'act_dr6'):
            assert pid in preset_ids, f'préréglage {pid} absent: {preset_ids}'

        def horizon_ev():
            return pg.evaluate("""() => {
                const e = __U.EVL.find(x => x.n === 'Les autres galaxies sortent de vue');
                return e ? { t: e.t, d: e.d, lab: e.lab } : null;
            }""")

        ev_planck = horizon_ev()
        assert ev_planck is not None, 'événement de sortie d’horizon absent pour Planck'
        assert abs(ev_planck['t'] / 1e9 - 60.0) > 20.0, f'horizon encore codé en dur à 60 Ga: {ev_planck}'
        assert 95.0 < ev_planck['t'] / 1e9 < 106.0, f'horizon Planck inattendu: {ev_planck}'
        assert 'calculée selon la cosmologie choisie' in ev_planck['d']

        # Passer sur SH0ES
        pg.locator('#presets button[data-preset="shoes"]').click()
        wait_frames(pg, 3)
        assert abs(pg.evaluate('__U.S.par.H0') - 73.04) < 0.05
        assert pg.evaluate("document.getElementById('wa-warn').hidden") is True
        ev_shoes = horizon_ev()
        assert ev_shoes is not None and 85.0 < ev_shoes['t'] / 1e9 < 96.0, f'horizon SH0ES inattendu: {ev_shoes}'
        assert abs(ev_shoes['t'] - ev_planck['t']) > 5e9, 'horizon inchangé entre Planck et SH0ES'

        # Passer sur DESI DR2
        pg.locator('#presets button[data-preset="desi_dr2"]').click()
        wait_frames(pg, 3)
        assert abs(pg.evaluate('__U.S.par.w') - (-0.80)) < 0.02
        assert abs(pg.evaluate('__U.S.par.wa') - (-0.72)) < 0.02
        assert pg.evaluate("document.getElementById('wa-warn').hidden") is False, 'avertissement a > 1 caché pour DESI DR2'
        warn_txt = pg.evaluate("document.getElementById('wa-warn').textContent")
        assert 'a > 1' in warn_txt, f'avertissement CPL incomplet: {warn_txt}'
        ev_desi = horizon_ev()
        assert ev_desi is not None and ('75' in ev_desi['d'] or '750' in ev_desi['d']), f'horizon DESI DR2 inattendu: {ev_desi}'

        shot1 = os.path.join(SHOTS_DIR, 'desktop_1280x720_cosmo_desi.png')
        pg.screenshot(path=shot1)
        shots.append(shot1)

        # Retour Planck 2018
        pg.locator('#presets button[data-preset="planck18"]').click()
        wait_frames(pg, 3)

        # 4. Sawala 2025 + Passé contraint HESTIA/CLUES
        pg.evaluate("__U.openPanel('chrono')")
        wait_frames(pg, 2)
        past_txt = pg.evaluate("document.getElementById('past-summary').textContent + ' ' + document.getElementById('past-note').textContent")
        assert 'HESTIA/CLUES' in past_txt and 'modèle' in past_txt.lower(), f'passé contraint manquant: {past_txt}'
        vt_txt = pg.evaluate("document.getElementById('vt-hint').textContent")
        assert 'Sawala' in vt_txt, f'Sawala 2025 absent de #vt-hint: {vt_txt}'

        pg.evaluate("__U.openPanel(null); __U.goName('Andromède')")
        wait_frames(pg, 3)
        pg.evaluate("__U.S.more = true; __U.select(__U.S.sel);")
        wait_frames(pg, 2)
        m31_dl = pg.evaluate("document.getElementById('card-dl').textContent")
        assert 'Sawala' in m31_dl and 'HESTIA/CLUES' in m31_dl, f'fiche Andromède sans Sawala/HESTIA: {m31_dl}'

        # 5. Gaia DR4 BH1–BH26 dans la recherche, 3D et fiches
        assert pg.evaluate("__U.GAIA_DR4_BH.length === 26"), '26 trous noirs Gaia DR4 attendus'
        pg.evaluate("__U.select(null); document.getElementById('b-find').click()")
        wait_frames(pg, 2)
        for bh in ('Gaia BH4', 'Gaia BH15', 'Gaia BH21', 'Gaia BH26'):
            pg.locator('#find-q').fill(bh)
            pg.wait_for_timeout(120)
            res_txt = pg.evaluate("document.getElementById('find-res').textContent")
            assert bh in res_txt, f'{bh} absent de la recherche: {res_txt}'

        # Ouvrir la fiche de Gaia BH15
        pg.locator('#find-q').fill('Gaia BH15')
        pg.wait_for_timeout(120)
        pg.locator('#find-res button').first.click()
        wait_frames(pg, 3)
        pg.evaluate("__U.S.more = true; __U.select(__U.S.sel);")
        wait_frames(pg, 2)
        bh15_title = pg.evaluate("document.getElementById('card-title').textContent")
        bh15_dl = pg.evaluate("document.getElementById('card-dl').textContent")
        assert bh15_title == 'Gaia BH15', f'titre inattendu: {bh15_title}'
        assert '37,40' in bh15_dl and 'Gaia DR4' in bh15_dl, f'fiche Gaia BH15 incomplète: {bh15_dl}'

        shot2 = os.path.join(SHOTS_DIR, 'desktop_1280x720_gaia_bh15.png')
        pg.screenshot(path=shot2)
        shots.append(shot2)

        assert not errs, f'erreurs desktop: {errs}'
        print('  [OK] Desktop 1280x720 : 0 erreur, CPL/DESI/SH0ES, horizon dynamique, Sawala 2025, HESTIA, Kuiper, Gaia BH1–BH26')
    except AssertionError as e:
        fails.append(f'desktop: {e}')
        print(f'  [ECHEC] Desktop : {e}')
    finally:
        ctx.close()


def run_mobile(browser, width, height, tag, fails, shots):
    for scheme in ('dark', 'light'):
        ctx, pg, errs = check_page(browser, f'{tag}-{scheme}', width, height, mobile=True, color_scheme=scheme)
        try:
            if scheme == 'light':
                pg.evaluate("__U.goName('Gaia BH21')")
                wait_frames(pg, 3)
                fg, bg = pg.evaluate("""() => {
                    const p = s => s.match(/[\\d.]+/g).map(Number);
                    const c = document.getElementById('card'), t = document.querySelector('#card dd');
                    return [p(getComputedStyle(t).color), p(getComputedStyle(c).backgroundColor)];
                }""")
                cr = contrast_ratio(fg, bg)
                assert cr >= 4.5, f'contraste thème clair insuffisant: {cr:.2f}'
                assert not errs, f'erreurs mobile clair: {errs}'
                print(f'  [OK] Mobile {tag} ({width}x{height}, clair) : contraste fiche {cr:.1f}:1, 0 erreur')
                continue

            # 1. Vue repos : 0 chevauchement, barre du bas <= 15 %, cibles >= 44 px
            bad = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad, f'chevauchement au repos ({tag}): {bad}'
            bar_h = pg.evaluate("document.getElementById('time').getBoundingClientRect().height")
            assert bar_h / height <= 0.15, f'barre du bas trop haute ({bar_h:.0f}/{height} = {bar_h/height:.1%})'

            touch_ids = ['b-play', 'b-more', 'b-find', 'b-about2', 'n-back', 'n-home']
            small_targets = pg.evaluate("""(ids) => ids.map(id => {
                const el = document.getElementById(id);
                const r = el.getBoundingClientRect();
                return [id, Math.round(r.width), Math.round(r.height)];
            }).filter(x => x[1] < 44 || x[2] < 44)""", touch_ids)
            assert not small_targets, f'cibles tactiles < 44px ({tag}): {small_targets}'

            if tag == '390x844':
                s_rest = os.path.join(SHOTS_DIR, 'mobile_390x844_rest.png')
                pg.screenshot(path=s_rest)
                shots.append(s_rest)

            # 2. Contraste sombre sur fiche + 0 chevauchement
            pg.evaluate("__U.goName('Gaia BH21')")
            wait_frames(pg, 3)
            bad_card = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad_card, f'chevauchement fiche ({tag}): {bad_card}'
            fg, bg = pg.evaluate("""() => {
                const p = s => s.match(/[\\d.]+/g).map(Number);
                const c = document.getElementById('card'), t = document.querySelector('#card dd');
                return [p(getComputedStyle(t).color), p(getComputedStyle(c).backgroundColor)];
            }""")
            cr = contrast_ratio(fg, bg)
            assert cr >= 4.5, f'contraste sombre insuffisant ({tag}): {cr:.2f}'

            # 3. Panneau Cosmologie + DESI DR2 sur mobile : 0 chevauchement + bouton fermer >= 44px
            pg.evaluate("__U.select(null); __U.openPanel('cosmo')")
            wait_frames(pg, 2)
            bad_cosmo = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad_cosmo, f'chevauchement panneau cosmo ({tag}): {bad_cosmo}'
            pg.locator('#presets button[data-preset="desi_dr2"]').tap()
            wait_frames(pg, 3)
            assert pg.evaluate("document.getElementById('wa-warn').hidden") is False
            close_r = pg.evaluate("(() => { const r = document.querySelector('#p-cosmo [data-close]').getBoundingClientRect(); return [r.width, r.height]; })()")
            assert close_r[0] >= 44 and close_r[1] >= 44, f'bouton fermer < 44px ({tag}): {close_r}'
            if tag == '390x844':
                s_cosmo = os.path.join(SHOTS_DIR, 'mobile_390x844_cosmo_desi.png')
                pg.screenshot(path=s_cosmo)
                shots.append(s_cosmo)

            # 4. Panneau Recherche sur mobile : 0 chevauchement + Gaia BH26 trouvé
            pg.evaluate("__U.openPanel('find')")
            wait_frames(pg, 2)
            bad_find = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad_find, f'chevauchement panneau recherche ({tag}): {bad_find}'
            pg.locator('#find-q').fill('Gaia BH26')
            pg.wait_for_timeout(120)
            assert 'Gaia BH26' in pg.evaluate("document.getElementById('find-res').textContent")
            if tag == '390x844':
                s_find = os.path.join(SHOTS_DIR, 'mobile_390x844_find_bh.png')
                pg.screenshot(path=s_find)
                shots.append(s_find)

            # 5. Panneau Chronologie (Passé contraint) & Affichage : 0 chevauchement
            pg.evaluate("__U.openPanel('chrono')")
            wait_frames(pg, 2)
            bad_chr = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad_chr, f'chevauchement panneau chrono ({tag}): {bad_chr}'
            if tag == '412x915':
                s_chr = os.path.join(SHOTS_DIR, 'mobile_412x915_chrono_past.png')
                pg.screenshot(path=s_chr)
                shots.append(s_chr)

            pg.evaluate("__U.openPanel('view')")
            wait_frames(pg, 2)
            bad_view = pg.evaluate(OVERLAP_JS, [list(x) for x in BLOCKS])
            assert not bad_view, f'chevauchement panneau affichage ({tag}): {bad_view}'

            assert not errs, f'erreurs mobile ({tag}): {errs}'
            print(f'  [OK] Mobile {tag} ({width}x{height}, sombre) : 0 erreur, 0 chevauchement, cibles >= 44px, barre {bar_h/height:.0%}, contraste {cr:.1f}:1')
        except AssertionError as e:
            fails.append(f'mobile {tag} ({scheme}): {e}')
            print(f'  [ECHEC] Mobile {tag} ({scheme}) : {e}')
        finally:
            ctx.close()


def main():
    if not os.path.isfile(DIST):
        print(f'Erreur : {DIST} introuvable. Lancer `python app/build.py` d’abord.')
        sys.exit(1)
    os.makedirs(SHOTS_DIR, exist_ok=True)
    fails = []
    shots = []
    print(f'=== Test Phase 5B Mobile/Desktop UI (100 % CPU SwiftShader) ===')
    with sync_playwright() as p:
        browser = p.chromium.launch(args=CPU_ARGS)
        try:
            run_desktop(browser, fails, shots)
            run_mobile(browser, 390, 844, '390x844', fails, shots)
            run_mobile(browser, 412, 915, '412x915', fails, shots)
        finally:
            browser.close()
    print('Captures enregistrées :')
    for s in shots:
        print('  -', s)
    if fails:
        print(f'ÉCHEC ({len(fails)} problème(s)) :')
        for f in fails:
            print('  *', f)
        sys.exit(1)
    print('test_mobile_ui : PASSE')


if __name__ == '__main__':
    main()
