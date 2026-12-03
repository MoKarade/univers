// Appli PC « Univers » : les planètes des autres étoiles (Marc, 20/11/2026 : « on ne voit jamais de planètes »).
//
// Données MESURÉES : NASA Exoplanet Archive, table pscomppars (DOI 10.26133/NEA13), via pipeline/natif/exoplanetes.py puis
// exoplanetes_app.py (2 998 planètes autour de 2 206 hôtes).
//
// Améliorations scientifiques :
//  - 3e loi de Kepler : si a_UA manque mais periode_jours est mesurée (338 planètes), a = (M_* P_an²)^(1/3) [calculé] ;
//  - Zone habitable conservatrice de Kopparapu et al. (2013, ApJ 765, 131) tracée en anneaux doux (serre galopante / max CO2) ;
//  - Compensation d'autoPose dans draw() : orbites et planètes restent visibles même tout près de l'étoile brillante ;
//  - Horloge TDB cohérente (Sim::jdTdbOf), atan2 sans singularité au transit, anomalie moyenne normalisée [0, 2π) ;
//  - Export des positions 3D, rayons (mesurés ou estimés Chen & Kipping 2017) et Teq vers SphereRenderer & étiquettes.
#pragma once
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "rayon_etoile.h"
#include "simulation.h"

namespace univers {

struct Exoplanet {
    std::string name, massKind, method;
    double aAu = NAN, e = NAN, inclDeg = NAN, periodDays = NAN, radiusEarth = NAN, massEarth = NAN, omegaDeg = NAN, transitJd = NAN;
    int year = 0;
    bool aEstimated = false;
};

struct DrawnExoplanet {
    std::string name;
    Vec3 posRel{0, 0, 0};        // relatif à la caméra (al)
    Vec3 posWorld{0, 0, 0};      // héliocentrique (al)
    Vec3 starWorld{0, 0, 0};     // étoile hôte (al)
    double radiusKm = 0.0;
    double teqK = 300.0;
    uint32_t seed = 0;
    bool radiusEstimated = false;
    bool aEstimated = false;
};

inline double exoNumber(const std::string& s) { return s.empty() ? NAN : std::atof(s.c_str()); }

struct Exoplanets {
    std::map<int64_t, std::vector<Exoplanet>> byStar;
    std::vector<DrawnExoplanet> drawnPlanets;
    double hzInnerAu = 0.0, hzOuterAu = 0.0;      // zone habitable Kopparapu 2013 de l'hôte suivi (0 : inconnue)
    static constexpr uint32_t kOrbitPoints = 160, kHzPoints = 120, kMax = 8192;
    static constexpr int kRing = 3;
    Buffer vb[kRing][StarRenderer::kCols];
    float* cols[kRing][StarRenderer::kCols] = {};
    int ring_ = 0;
    uint32_t count = 0;
    bool gpu = false;
    double lastAutoPose_ = 1.0;

    bool load(const std::string& path) {
        std::ifstream f(path);
        if (!f) return false;
        for (std::string line; std::getline(f, line);) {
            if (line.empty() || line[0] == '#') continue;
            std::vector<std::string> c;
            std::stringstream ss(line);
            for (std::string x; std::getline(ss, x, '\t');) c.push_back(x);
            c.resize(13);
            Exoplanet p;
            p.name = c[1];
            p.aAu = exoNumber(c[2]);
            p.e = exoNumber(c[3]);
            p.inclDeg = exoNumber(c[4]);
            p.periodDays = exoNumber(c[5]);
            p.radiusEarth = exoNumber(c[6]);
            p.massEarth = exoNumber(c[7]);
            p.massKind = c[8];
            p.omegaDeg = exoNumber(c[9]);
            p.transitJd = exoNumber(c[10]);
            p.method = c[11];
            p.year = std::atoi(c[12].c_str());
            if ((!std::isfinite(p.aAu) || p.aAu <= 0.0) && std::isfinite(p.periodDays) && p.periodDays > 0.0) {
                // 3e loi de Kepler (repli M_* = 1 M☉ au chargement, affiné avec la masse de l'hôte dans update()).
                const double pYr = p.periodDays / 365.2568983;
                p.aAu = std::cbrt(pYr * pYr);
                p.aEstimated = true;
            }
            byStar[std::strtoll(c[0].c_str(), nullptr, 10)].push_back(p);
        }
        return !byStar.empty();
    }

    // Doubles (rang Gaia -> rang du catalogue principal, doublons.h) : leurs planètes passent à l'étoile du catalogue principal.
    void mergeDoubles(const std::unordered_map<int64_t, int64_t>& doubles) {
        for (const auto& [g, m] : doubles) {
            const auto it = byStar.find(g);
            if (it == byStar.end()) continue;
            auto& dst = byStar[m];
            dst.insert(dst.end(), it->second.begin(), it->second.end());
            byStar.erase(g);
        }
    }

    const std::vector<Exoplanet>* of(const Sim& sim, int body) const {
        if (body < 0) return nullptr;
        const Body& b = sim.bodies[static_cast<size_t>(body)];
        if (b.kind != Kind::Star) return nullptr;
        const auto it = byStar.find(b.star);
        return it == byStar.end() ? nullptr : &it->second;
    }

    // Demi-grand axe effectif (UA) : mesuré si disponible, sinon 3e loi de Kepler avec masse stellaire M_*.
    static double effectiveSemiMajorAu(const Exoplanet& p, double starMassSun, bool& estimated) {
        if (!p.aEstimated && std::isfinite(p.aAu) && p.aAu > 0.0) {
            estimated = false;
            return p.aAu;
        }
        if (std::isfinite(p.periodDays) && p.periodDays > 0.0) {
            const double pYr = p.periodDays / 365.2568983;
            estimated = true;
            return std::cbrt(std::clamp(starMassSun, 0.08, 25.0) * pYr * pYr);
        }
        estimated = p.aEstimated;
        return p.aAu;
    }

    static double largestOrbitLy(const std::vector<Exoplanet>& ps, double starMassSun = 1.0) {
        double a = 0;
        for (const Exoplanet& p : ps) {
            bool est = false;
            const double au = effectiveSemiMajorAu(p, starMassSun, est);
            if (std::isfinite(au) && au > 0.0) a = std::max(a, au);
        }
        return a * kAuInLy;
    }

    // Estimation physique de la luminosité bolométrique, de Teff et de la masse de l'étoile hôte.
    static void hostProperties(const Sim& sim, int body, double& lSun, double& teffK, double& mSun) {
        lSun = 1.0; teffK = rayon_etoile::kTsoleil; mSun = 1.0;
        if (body < 0 || static_cast<size_t>(body) >= sim.bodies.size()) return;
        const Body& b = sim.bodies[static_cast<size_t>(body)];
        const double bv = std::isfinite(b.bv) ? std::clamp(b.bv, -0.35, 2.5) : 0.653;
        teffK = (b.lifeOn && b.lifeTeff > 0.0) ? b.lifeTeff : rayon_etoile::temperatureBv(bv);
        const double absMagV = b.lifeOn && b.lifeAbsMag < 90.0 ? b.lifeAbsMag
                             : (sim.stars && b.star >= 0 && static_cast<uint64_t>(b.star) < sim.stars->n) ? static_cast<double>(sim.stars->mag()[b.star])
                             : static_cast<double>(kSunAbsMag);
        const double mbol = absMagV + rayon_etoile::correctionBolometrique(std::clamp(teffK, 2800.0, 40000.0));
        lSun = std::clamp(std::pow(10.0, -0.4 * (mbol - rayon_etoile::kMbolSoleil)), 1e-4, 1e6);
        mSun = std::clamp(std::pow(lSun, 1.0 / 3.8), 0.1, 20.0);
    }

    // Zone habitable conservatrice (Kopparapu et al. 2013, ApJ 765, 131, Table 3 : Runaway Greenhouse -> Maximum Greenhouse).
    static bool habitableZoneAu(double lSun, double teffK, double& rInnerAu, double& rOuterAu) {
        if (!(lSun > 0.0) || !(teffK >= 2200.0 && teffK <= 10000.0)) return false;
        const double t = std::clamp(teffK, 2600.0, 7200.0) - 5780.0;
        const double t2 = t * t, t3 = t2 * t, t4 = t2 * t2;
        const double sIn = 1.0140 + 8.1774e-5 * t + 1.7063e-9 * t2 - 4.3241e-12 * t3 - 6.6462e-16 * t4;
        const double sOut = 0.3438 + 5.8942e-5 * t + 1.6558e-9 * t2 - 3.0045e-12 * t3 - 5.2983e-16 * t4;
        if (sIn <= 0.0 || sOut <= 0.0) return false;
        rInnerAu = std::sqrt(lSun / sIn);
        rOuterAu = std::sqrt(lSun / sOut);
        return std::isfinite(rInnerAu) && std::isfinite(rOuterAu) && rOuterAu > rInnerAu;
    }

    // Rayon estimé (km) par la relation masse-rayon probabiliste de Chen & Kipping (2017, ApJ 834, 17) si rayon non mesuré.
    static double estimateRadiusKm(const Exoplanet& p, bool& estimated) {
        if (std::isfinite(p.radiusEarth) && p.radiusEarth > 0.0) {
            estimated = false;
            return p.radiusEarth * 6371.0;
        }
        estimated = true;
        if (std::isfinite(p.massEarth) && p.massEarth > 0.0) {
            const double m = p.massEarth;
            double rE = 1.0;
            if (m < 2.04) rE = 1.008 * std::pow(m, 0.279);
            else if (m < 131.6) rE = 0.808 * std::pow(m, 0.589);
            else rE = 11.2 * std::pow(m / 317.8, -0.04);
            return std::clamp(rE, 0.3, 22.0) * 6371.0;
        }
        return 1.5 * 6371.0;
    }

    void create(const Gpu& g) {
        for (int r = 0; r < kRing; ++r)
            for (int i = 0; i < StarRenderer::kCols; ++i) {
                vb[r][i] = createBuffer(g, kMax * 4ull, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                void* p = nullptr;
                check(vkMapMemory(g.dev, vb[r][i].mem, 0, kMax * 4ull, 0, &p), "tampon des planètes des autres étoiles");
                cols[r][i] = static_cast<float*>(p);
            }
        gpu = true;
    }

    static Vec3 placeAt(const Exoplanet& p, double aAu, const Vec3& los, const Vec3& east, const Vec3& north, double trueAnomaly) {
        const double e = std::isfinite(p.e) ? std::clamp(p.e, 0.0, 0.99) : 0.0;
        const double w = (std::isfinite(p.omegaDeg) ? p.omegaDeg : 90.0) * kPi / 180.0;
        const double inc = (std::isfinite(p.inclDeg) ? p.inclDeg : 60.0) * kPi / 180.0;
        const double r = aAu * (1.0 - e * e) / std::max(1.0 + e * std::cos(trueAnomaly), 1e-6) * kAuInLy;
        const double u = w + trueAnomaly;      // argument de latitude, nœud ascendant sur l'axe nord (Ω = 0, supposé)
        const double X = r * std::cos(u), Y = r * std::sin(u) * std::cos(inc), Z = r * std::sin(u) * std::sin(inc);
        return {X * north.x + Y * east.x - Z * los.x, X * north.y + Y * east.y - Z * los.y, X * north.z + Y * east.z - Z * los.z};
    }

    static Vec3 placeAt(const Exoplanet& p, const Vec3& los, const Vec3& east, const Vec3& north, double trueAnomaly) {
        return placeAt(p, p.aAu, los, east, north, trueAnomaly);
    }

    static double trueAnomalyAt(const Exoplanet& p, double jd) {
        const double e = std::isfinite(p.e) ? std::clamp(p.e, 0.0, 0.99) : 0.0;
        const double w = (std::isfinite(p.omegaDeg) ? p.omegaDeg : 90.0) * kPi / 180.0;
        double M0 = 0.0, t0 = 2451545.0;
        if (std::isfinite(p.transitJd)) {
            // Forme atan2 sans singularité à f = ±π (au transit : f = π/2 - ω).
            const double f = 0.5 * kPi - w;
            const double E = 2.0 * std::atan2(std::sqrt(1.0 - e) * std::sin(0.5 * f), std::sqrt(1.0 + e) * std::cos(0.5 * f));
            M0 = E - e * std::sin(E);
            t0 = p.transitJd;
        }
        double M = std::fmod(M0 + 2.0 * kPi * (jd - t0) / p.periodDays, 2.0 * kPi);
        if (M < 0.0) M += 2.0 * kPi;
        double E = e > 0.8 ? kPi : M;
        for (int k = 0; k < 30; ++k) {
            const double dE = (E - e * std::sin(E) - M) / std::max(1.0 - e * std::cos(E), 1e-6);
            E -= dE;
            if (std::fabs(dE) < 1e-13) break;
        }
        return 2.0 * std::atan2(std::sqrt(1.0 + e) * std::sin(0.5 * E), std::sqrt(1.0 - e) * std::cos(0.5 * E));
    }

    void update(const Sim& sim, const Camera& cam) {
        count = 0;
        drawnPlanets.clear();
        hzInnerAu = hzOuterAu = 0.0;
        lastAutoPose_ = std::max(sim.autoPose, 1e-4);
        const auto* ps = gpu ? of(sim, sim.focus) : nullptr;
        if (!ps || !sim.visible(sim.focus)) return;
        double lSun = 1.0, teffK = rayon_etoile::kTsoleil, mSun = 1.0;
        hostProperties(sim, sim.focus, lSun, teffK, mSun);
        const Vec3 c = sim.position(sim.focus), rel{c.x - cam.pos.x, c.y - cam.pos.y, c.z - cam.pos.z};
        const double d = std::sqrt(dot(rel, rel)), amax = largestOrbitLy(*ps, mSun);
        // Visibilité étendue : dès 2 000 fois la plus grande orbite (ou au moins 0,05 al ≈ 3 160 UA).
        if (amax <= 0.0 || d > std::max(2000.0 * amax, 0.05)) return;
        ring_ = (ring_ + 1) % kRing;
        const double eps = 23.4392911 * kPi / 180.0;
        const Vec3 pole{0.0, -std::sin(eps), std::cos(eps)};
        const double dc = std::max(std::sqrt(dot(c, c)), 1e-12);
        const Vec3 los{c.x / dc, c.y / dc, c.z / dc};
        const Vec3 east = unit(cross(pole, los)), north = cross(los, east);
        const double jd = Sim::jdTdbOf(sim.years);
        const auto put = [&](const Vec3& q, double appMag, const std::array<uint8_t, 4>& col) {
            if (count >= kMax) return;
            const Vec3 p{rel.x + q.x, rel.y + q.y, rel.z + q.z};
            const double dp = std::max(std::sqrt(dot(p, p)), 1e-15);
            cols[ring_][0][count] = static_cast<float>(p.x);
            cols[ring_][1][count] = static_cast<float>(p.y);
            cols[ring_][2][count] = static_cast<float>(p.z);
            cols[ring_][3][count] = static_cast<float>(appMag - 5.0 * std::log10(dp / 3.2615638) + 5.0);
            std::memcpy(&cols[ring_][4][count], col.data(), 4);
            cols[ring_][5][count] = cols[ring_][6][count] = cols[ring_][7][count] = 0;
            ++count;
        };
        // Anneaux de zone habitable (Kopparapu et al. 2013) dans le plan moyen du système (inclinaison de la 1re planète).
        double refIncDeg = 60.0;
        for (const Exoplanet& p : *ps) {
            if (std::isfinite(p.inclDeg)) { refIncDeg = p.inclDeg; break; }
        }
        if (habitableZoneAu(lSun, teffK, hzInnerAu, hzOuterAu) && hzInnerAu * kAuInLy < 0.5 * d) {
            const std::array<uint8_t, 4> hzCol = {48, 200, 145, 255};
            Exoplanet hzRing{};
            hzRing.e = 0.0; hzRing.omegaDeg = 0.0; hzRing.inclDeg = refIncDeg;
            for (double rHz : {hzInnerAu, hzOuterAu}) {
                for (uint32_t k = 0; k < kHzPoints; ++k) {
                    put(placeAt(hzRing, rHz, los, east, north, 2.0 * kPi * k / kHzPoints), 4.2, hzCol);
                }
            }
        }
        const auto orbitCol = colorOfTemperature(9000.0);
        const std::array<uint8_t, 4> planetCol = {255, 224, 150, 255};
        uint32_t idx = 0;
        for (const Exoplanet& p : *ps) {
            ++idx;
            bool aEst = false;
            const double aAu = effectiveSemiMajorAu(p, mSun, aEst);
            if (!std::isfinite(aAu) || aAu <= 0.0) continue;
            for (uint32_t k = 0; k < kOrbitPoints; ++k) put(placeAt(p, aAu, los, east, north, 2.0 * kPi * k / kOrbitPoints), 3.0, orbitCol);
            const double fNow = (std::isfinite(p.periodDays) && p.periodDays > 0.0) ? trueAnomalyAt(p, jd) : 0.7 * idx;
            const Vec3 q = placeAt(p, aAu, los, east, north, fNow);
            put(q, -1.5, planetCol);
            bool rEst = false;
            const double rKm = estimateRadiusKm(p, rEst);
            const double teq = 278.5 * std::pow(lSun, 0.25) / std::sqrt(std::max(aAu, 1e-4));
            drawnPlanets.push_back({p.name, {rel.x + q.x, rel.y + q.y, rel.z + q.z}, {c.x + q.x, c.y + q.y, c.z + q.z}, c, rKm, teq, idx * 2654435761u, rEst, aEst});
        }
    }

    // autoPose : compense la pose automatique (qui tombe à 0,001 près d'une étoile brillante) pour garder les repères visibles.
    void draw(VkCommandBuffer cmd, const StarRenderer& sr, PushConstants pc, uint32_t w, uint32_t h, double autoPose = 0.0) const {
        if (!count) return;
        const double effPose = autoPose > 0.0 ? autoPose : lastAutoPose_;
        pc.par[0] /= static_cast<float>(std::max(effPose, 1e-4));
        for (int a = 0; a < 3; ++a) pc.camHi[a] = pc.camLo[a] = 0.0f;
        pc.par[2] = 0.0f;
        sr.bind(cmd, pc, w, h);
        VkBuffer bufs[StarRenderer::kCols];
        VkDeviceSize offs[StarRenderer::kCols] = {};
        for (int i = 0; i < StarRenderer::kCols; ++i) bufs[i] = vb[ring_][i].buf;
        vkCmdBindVertexBuffers(cmd, 0, StarRenderer::kCols, bufs, offs);
        vkCmdDraw(cmd, count, 1, 0, 0);
    }

    void release(const Gpu& g) {
        if (!gpu) return;
        for (int r = 0; r < kRing; ++r)
            for (auto& b : vb[r]) {
                vkUnmapMemory(g.dev, b.mem);
                destroy(g, b);
            }
    }
};

}  // namespace univers
