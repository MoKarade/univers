// Contrôle de la lumière déviée par la gravité (deviation.h), contre des valeurs mesurées ou publiées, sans carte graphique.
//   1. Soleil : 1,75″ au bord (Dyson, Eddington et Davidson 1920 ; valeur de la relativité générale 1,7512″).
//   2. Champ faible contre rayon suivi pas à pas : même déviation à 0,3 % près loin du trou noir.
//   3. Ombre d'un trou noir sans rotation : paramètre d'impact critique 3√3 G M / c² (Synge 1966).
//   4. Ombres vues de la Terre : Sgr A* 51,8 ± 2,3 µas (EHT 2022), M87* 42 ± 3 µas (EHT 2019).
//   5. Métrique de Kerr (Bardeen 1973) : réduction exacte à Schwarzschild (a* = 0), ombre en « D » (a* = 0,9, i = 90°),
//      asymétrie prograde/rétrograde (frame dragging Iyer & Hansen 2009), effet Doppler EHT et paramètres documentés.
//   6. Cohérence du rayon de Schwarzschild r_s (IAU 2015 B3 : kGmSunOverC2M = 1476,6250 m).
//   7. Test de profondeur : source devant la lentille -> déviation strictement nulle ; derrière -> D_LS / D_S.
//   8. Repli ciel complet : direction monde reconstruite (y compris d.z <= 0) et projection équirectangulaire dans [0, 1]².
// Usage : essai_lentille     -> PASSE ou ÉCHEC pour chaque point.
#include <cmath>
#include <cstdio>
#include "deviation.h"

using namespace univers;

static int echecs = 0;
static void controle(const char* nom, bool ok, const char* detail) {
    std::printf("%s  %s : %s\n", ok ? "PASSE" : "ECHEC", nom, detail);
    if (!ok) ++echecs;
}

int main() {
    char buf[320];
    const double kRad2As = 180.0 / kPiD * 3600.0;

    // 1. Soleil vu de la Terre, rayon au bord
    const double au = 149597870700.0, rSun = 695700000.0;
    const double chi = std::asin(rSun / au);
    const double a = weakDeflection(kGmSunOverC2M, au, chi) * kRad2As;
    std::snprintf(buf, sizeof buf, "%.4f″ (relativité générale : 1,7512″ pour un rayon au ras du Soleil vu de loin)", a);
    controle("Soleil, au bord", std::fabs(a - 1.7512) < 0.01, buf);

    // 2. Champ faible contre rayon suivi, caméra à 10⁸ G M / c², paramètres d'impact 1 000 et 10 000 G M / c²
    for (double b : {1000.0, 10000.0}) {
        const double r0 = 1e8, c = std::asin(b / r0);
        const double exact = traceRay(r0, c), weak = weakDeflection(1.0, r0, c);
        std::snprintf(buf, sizeof buf, "b = %.0f : suivi %.6e rad, champ faible %.6e rad, écart %.3f %%", b, exact, weak, 100.0 * (exact / weak - 1.0));
        controle("Champ faible", std::fabs(exact / weak - 1.0) <= 0.003, buf);
    }

    // 3. Ombre : plus grand angle capturé, caméra très loin (10⁶ G M / c²)
    {
        const double r0 = 1e6;
        double lo = 0, hi = 20.0 / r0;      // capturé en lo, échappe en hi
        for (int i = 0; i < 60; ++i) {
            const double m = 0.5 * (lo + hi);
            (traceRay(r0, m) < 0 ? lo : hi) = m;
        }
        const double bc = r0 * std::sin(lo) / std::sqrt(1.0 - 2.0 / r0);
        std::snprintf(buf, sizeof buf, "paramètre d'impact critique %.4f G M / c² (3√3 = 5,1962)", bc);
        controle("Ombre", std::fabs(bc / 5.196152 - 1.0) < 0.002, buf);
    }

    // 4. Diamètre de l'ombre vu de la Terre : 2 × 3√3 G M / (c² D)
    const double pc = 3.0856775814913673e16;
    struct { const char* nom; double masse, distPc, mesure, err; } ombres[] = {
        {"Sgr A* (4,297 M M☉, 8,277 kpc)", 4.297e6, 8277.0, 51.8, 2.3},
        {"M87* (6,5 G M☉, 16,8 Mpc)", 6.5e9, 16.8e6, 42.0, 3.0},
    };
    for (const auto& o : ombres) {
        const double d = 2.0 * 5.196152 * o.masse * kGmSunOverC2M / (o.distPc * pc) * kRad2As * 1e6;
        std::snprintf(buf, sizeof buf, "%.1f µas calculés, %.1f ± %.1f µas mesurés par l'EHT", d, o.mesure, o.err);
        controle(o.nom, std::fabs(d - o.mesure) < 2.0 * o.err, buf);
    }

    controle("Garde horizon / axe",
             traceRay(2.0, 0.5) < 0 && traceRay(1.5, 0.5) < 0 && traceRay(10.0, 0.0) < 0 &&
                 traceRay(20.0, kPiD) == 0.0 && traceRay(20.0, kPiD - 1e-12) >= 0.0,
             "traceRay renvoie -1 à l'horizon (r0 <= 2) et vers l'avant (chi <= 0), 0 à l'opposé (chi -> pi)");

    // 5. Kerr a* = 0 == Schwarzschild exact à < 1e-5
    {
        double maxErrShadow = 0.0, maxErrDefl = 0.0;
        const double r0 = 1e4;
        for (double inc : {0.0, 0.3, 0.5 * kPiD}) {
            for (double psi : {0.0, 0.25 * kPiD, 0.5 * kPiD, kPiD}) {
                const double bc = kerrShadowRadius(0.0, inc, psi);
                maxErrShadow = std::max(maxErrShadow, std::fabs(bc - kShadowCritSchw));
                for (double b : {6.0, 15.0, 100.0}) {
                    const double c = std::asin(b * std::sqrt(1.0 - 2.0 / r0) / r0);
                    const double dSchw = traceRay(r0, c);
                    const double dKerr = traceRayKerr(r0, c, psi, 0.0, inc);
                    maxErrDefl = std::max(maxErrDefl, std::fabs(dKerr - dSchw));
                }
            }
        }
        const bool horIscoOk = std::fabs(kerrHorizon(0.0) - 2.0) < 1e-12 && std::fabs(kerrIsco(0.0, true) - 6.0) < 1e-12 &&
                               kerrTangentialDeflection(1000.0, 0.05, 1.0, 0.0, 1.0, kShadowCritSchw) == 0.0;
        std::snprintf(buf, sizeof buf, "écart ombre %.2e, écart déviation %.2e (< 1e-5), r_+ = %.4f, r_ISCO = %.4f",
                      maxErrShadow, maxErrDefl, kerrHorizon(0.0), kerrIsco(0.0, true));
        controle("Kerr a*=0 == Schwarzschild", maxErrShadow < 1e-5 && maxErrDefl < 1e-5 && horIscoOk, buf);
    }

    // 6. Kerr a* = 0.9, i = 90° : contour D-shape conforme Bardeen 1973
    {
        const double aStar = 0.9, inc = 0.5 * kPiD;
        double aMin = 0.0, aMax = 0.0, bMax = 0.0;
        kerrShadowBounds(aStar, inc, aMin, aMax, bMax);
        // Valeurs analytiques exactes Bardeen 1973 pour a* = 0.9, i = 90° :
        // r_ph^- = 2*(1 + cos(2/3 acos(-0.9))) = 1.5578456 -> alpha_min = -xi(r_ph^-) = -2.844445
        // r_ph^+ = 2*(1 + cos(2/3 acos(+0.9))) = 3.9102653 -> alpha_max = -xi(r_ph^+) = +6.832302
        // beta_max = 3√3 = 5.196152 (exact à i = 90°), centroïde = +1.993929
        const double centroid = 0.5 * (aMin + aMax);
        const double width = aMax - aMin;
        const double height = 2.0 * bMax;
        const bool bardeenOk = std::fabs(aMin - (-2.844445)) < 1e-4 &&
                               std::fabs(aMax - 6.832302) < 1e-4 &&
                               std::fabs(bMax - kShadowCritSchw) < 1e-4 &&
                               centroid > 1.9 && centroid < 2.1 &&
                               width < height;      // forme en D pincée horizontalement
        std::snprintf(buf, sizeof buf, "alpha in [%.4f, +%.4f], betaMax = %.4f, centroïde = +%.4f, D-shape (L=%.3f < H=%.3f)",
                      aMin, aMax, bMax, centroid, width, height);
        controle("Kerr D-shape (a*=0.9, i=90°)", bardeenOk, buf);

        // Vérifie la capture asymétrique et la déviation prograde/rétrograde (frame dragging)
        const double r0 = 1e6;
        const double met = std::sqrt(1.0 - 2.0 / r0) / r0;
        const bool capAsymOk =
            traceRayKerr(r0, std::asin((std::fabs(aMin) - 0.05) * met), kPiD, aStar, inc) < 0.0 &&
            traceRayKerr(r0, std::asin((std::fabs(aMin) + 0.05) * met), kPiD, aStar, inc) > 0.0 &&
            traceRayKerr(r0, std::asin((aMax - 0.05) * met), 0.0, aStar, inc) < 0.0 &&
            traceRayKerr(r0, std::asin((aMax + 0.05) * met), 0.0, aStar, inc) > 0.0;
        const double bWeak = 500.0;
        const double cWeak = std::asin(bWeak * met);
        const double deflRetro = traceRayKerr(r0, cWeak, 0.0, aStar, inc);
        const double deflSchw = traceRay(r0, cWeak);
        const double deflPro = traceRayKerr(r0, cWeak, kPiD, aStar, inc);
        const double diffMeasured = deflRetro - deflPro;
        const double diffIyerHansen = 8.0 * aStar / (bWeak * bWeak);      // +4a/b² - (-4a/b²) = 8a/b² (Iyer & Hansen 2009)
        const bool fdOk = capAsymOk && (deflRetro > deflSchw) && (deflSchw > deflPro) &&
                          std::fabs(diffMeasured / diffIyerHansen - 1.0) < 0.05;
        std::snprintf(buf, sizeof buf, "prograde %.6e < Schw %.6e < rétrograde %.6e (écart %.3e vs 8a/b² = %.3e)",
                      deflPro, deflSchw, deflRetro, diffMeasured, diffIyerHansen);
        controle("Kerr frame dragging", fdOk, buf);
    }

    // 7. Paramètres EHT documentés & effet Doppler relativiste
    {
        const KerrParams m87 = knownKerrParams("M87*");
        const KerrParams sgr = knownKerrParams("Sagittarius A*");
        const KerrParams unk = knownKerrParams("NGC 4258");
        const double gPro = kerrDopplerFactor(6.0, 6.0, -1.0, m87.aStar, std::sin(m87.incRad));
        const double gRet = kerrDopplerFactor(6.0, 6.0, +1.0, m87.aStar, std::sin(m87.incRad));
        const double gSym = kerrDopplerFactor(6.0, 6.0, -1.0, 0.0, 0.0);
        const double gSym2 = kerrDopplerFactor(6.0, 6.0, +1.0, 0.0, 0.0);
        const bool ehtOk = m87.constrained && m87.aStar > 0.4 && std::fabs(m87.incRad * 180.0 / kPiD - 17.0) < 0.5 &&
                           sgr.constrained && sgr.aStar > 0.0 && (sgr.incRad * 180.0 / kPiD < 50.0) &&
                           !unk.constrained && unk.aStar == 0.0 &&
                           gPro > gRet && std::fabs(gSym - gSym2) < 1e-12;
        std::snprintf(buf, sizeof buf, "M87* (a*=%.2f, i=%.0f°, gPro=%.3f > gRet=%.3f), Sgr A* (a*=%.2f, i=%.0f°), inconnu a*=%.1f",
                      m87.aStar, m87.incRad * 180.0 / kPiD, gPro, gRet, sgr.aStar, sgr.incRad * 180.0 / kPiD, unk.aStar);
        controle("Paramètres EHT et Doppler", ehtOk, buf);
    }

    // 8. Cohérence r_s IAU 2015 B3 (écart 0,023 % corrigé)
    {
        const double rsSunM = schwarzschildRadiusLy(1.0) * kLyM;
        const double rsExpectedM = 2.0 * kGmSunOverC2M;      // 2953.2500 m (IAU 2015 B3)
        const double relErr = std::fabs(rsSunM / rsExpectedM - 1.0);
        // Vérifie aussi contre la valeur directe 2 * G M_sun_IAU / c² (GM_sun = 1.3271244e20 m³/s²)
        const double rsIauRef = 2.0 * 1.3271244e20 / (299792458.0 * 299792458.0);
        const double relErrIau = std::fabs(rsSunM / rsIauRef - 1.0);
        std::snprintf(buf, sizeof buf, "r_s(1 M☉) = %.4f m (IAU 2015 B3 : %.4f m, écart %.2e)", rsSunM, rsIauRef, relErrIau);
        controle("Cohérence r_s IAU 2015", relErr < 1e-12 && relErrIau < 1e-6, buf);
    }

    // 9. Test de profondeur : source devant la lentille = déviation strictement nulle
    {
        const double dLens = 26996.0;      // ~Sgr A* en années-lumière
        const double fFront = lensDepthFactor(1000.0, dLens);
        const double fAt = lensDepthFactor(dLens, dLens);
        const double fMid = lensDepthFactor(2.0 * dLens, dLens);
        const double fFar = lensDepthFactor(1e9 * dLens, dLens);
        const double fInf = lensDepthFactor(0.0, dLens);
        const bool depthOk = fFront == 0.0 && fAt == 0.0 && std::fabs(fMid - 0.5) < 1e-12 &&
                             std::fabs(fFar - 1.0) < 1e-8 && fInf == 1.0;
        std::snprintf(buf, sizeof buf, "devant=%.1f, sur=%.1f, 2*D=%.3f, loin=%.8f, infini=%.1f", fFront, fAt, fMid, fFar, fInf);
        controle("Test de profondeur", depthOk, buf);
    }

    // 10. Repli ciel complet : reconstruction direction monde (y compris d.z <= 0) et UV équirectangulaire
    {
        // Base caméra orthonormée tournée (yaw = 90° autour de Z : fwd = +Y, right = +X, up = +Z)
        const double right[3] = {1.0, 0.0, 0.0};
        const double up[3] = {0.0, 0.0, 1.0};
        const double fwd[3] = {0.0, 1.0, 0.0};
        double wFwd[3], wBack[3], wSide[3];
        cameraDirToWorld(0.0, 0.0, 1.0, right, up, fwd, wFwd);
        cameraDirToWorld(0.0, 0.0, -1.0, right, up, fwd, wBack);      // rayon venant de derrière la caméra (d.z < 0)
        cameraDirToWorld(1.0, 0.0, 0.0, right, up, fwd, wSide);
        double uFwd = 0.0, vFwd = 0.0, uBack = 0.0, vBack = 0.0, uSide = 0.0, vSide = 0.0;
        worldDirToEquirectUv(wFwd, uFwd, vFwd);
        worldDirToEquirectUv(wBack, uBack, vBack);
        worldDirToEquirectUv(wSide, uSide, vSide);
        const double dotBack = wBack[0] * fwd[0] + wBack[1] * fwd[1] + wBack[2] * fwd[2];
        const bool skyOk = std::fabs(dotBack - (-1.0)) < 1e-12 &&
                           std::fabs(uSide - 0.5) < 1e-12 && std::fabs(vSide - 0.5) < 1e-12 &&
                           std::fabs(uFwd - 0.75) < 1e-12 && std::fabs(vFwd - 0.5) < 1e-12 &&
                           std::fabs(uBack - 0.25) < 1e-12 && std::fabs(vBack - 0.5) < 1e-12 &&
                           std::isfinite(uBack) && std::isfinite(vBack) &&
                           uBack >= 0.0 && uBack <= 1.0 && vBack >= 0.0 && vBack <= 1.0;
        std::snprintf(buf, sizeof buf, "arrière dot(fwd)=%.1f, UV(avant)=(%.2f,%.2f), UV(arrière)=(%.2f,%.2f), UV(côté)=(%.2f,%.2f)",
                      dotBack, uFwd, vFwd, uBack, vBack, uSide, vSide);
        controle("Repli ciel complet (dirWorld)", skyOk, buf);
    }

    std::printf(echecs ? "ECHEC\n" : "PASSE\n");
    return echecs ? 1 : 0;
}
