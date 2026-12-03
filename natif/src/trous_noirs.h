// Appli PC « Univers » : le trou noir au centre des galaxies (Marc, 20/11/2026 : « je veux voir le trou noir si je zoome
// sur la Voie lactée ou toute autre galaxie » ; audit 03/12/2026 : SMBH mesurés + estimés par relations d'échelle).
//
// Hiérarchie rigoureuse (règle de vérité) :
//   - Niveau 1 (BhOrigin::Measured)   : masses dynamiques MESURÉES (trous_noirs.tsv : GRAVITY 2022, EHT 2019,
//                                       van den Bosch 2016, Mehrgan et al. 2019 Holmberg 15A, Nightingale et al. 2023 Abell 1201 BCG).
//   - Bornes supérieures (UpperLimit) : aucun SMBH détecté (M33, M110, NGC 4244, NGC 4435, NGC 1428, Henize 2-10) :
//                                       JAMAIS d'anneau de photons ni de lentille gravitationnelle.
//   - Niveaux 2–3 (BhOrigin::Estimated) : applyModelToGalaxies() utilise HyperLEDA (galaxies_1_leda.tsv : σ, 2MASS K, T, AGN)
//                                         via Kormendy & Ho 2013 et Greene, Strader & Ho 2020 (avec fraction d'occupation réelle).
//   - Niveau 4 (dynamique)            : updateForDynamic() dessine l'anneau de Bardeen Schwarzschild (a* = 0) pour toute
//                                       galaxie résolue de galaxies_formes.bin approchée par la caméra.
//
// Les points sont calculés relativement à la caméra en double précision : r_s(Sgr A*) ≈ 0,08 UA est bien plus petit que
// l'arrondi en simple précision à 26 000 années-lumière (~100 UA).
#pragma once
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "deviation.h"
#include "simulation.h"
#include "trous_noirs_modele.h"

namespace univers {

// Clés de catalogue robustes (Messier, NGC, IC, UGC, PGC, Mrk, ESO + suffixes lettre NGC4486A/B + alias célèbres).
inline std::set<std::string> catalogueKeys(const std::string& name) {
    return smbhCatalogueKeys(name);
}

struct BlackHoles {
    // Marqueur spécial sur Body::blackHole pour un SMBH estimé par modèle (niveaux 2–3) sans dupliquer 50 000 entrées dans holes[].
    static constexpr int kEstimatedHoleTag = 0x40000000;

    struct Hole {
        int body = -1;
        double logMass = 0, errUp = 0, errDown = 0;
        bool upperLimit = false;
        std::string name, method, source;
        // Paramètres de Kerr (modèle relativiste documenté EHT si kerrConstrained == true ; sinon a* = 0 Schwarzschild exact)
        double spin = 0.0;
        double incRad = 0.5 * kPi;
        double paRad = 0.0;
        bool kerrConstrained = false;
        std::string kerrSource;
        // Constante nominale IAU 2015 B3 (identique à deviation.h : kGmSunOverC2M = 1476,6250 m).
        double rsLy() const { return schwarzschildRadiusLy(std::pow(10.0, logMass)); }
    };
    std::vector<Hole> holes;
    std::unordered_map<int, SmbhEstimate> estimatedByBody;
    std::unordered_set<int> upperLimitBodies;
    std::unordered_set<int> measuredBodies;
    size_t addedMeasuredBodies = 0;
    static constexpr uint32_t kRingPoints = 720;
    static constexpr int kRing = 3;
    Buffer vb[kRing][StarRenderer::kCols];
    float* cols[kRing][StarRenderer::kCols] = {};
    int ring_ = 0;
    uint32_t count = 0;
    bool gpu = false;
    // Cache du profil de contour Bardeen + Doppler pour le trou noir suivi (évite de recalculer 720 points à chaque image).
    int cachedHole_ = -2;
    double cachedBc_[kRingPoints] = {};
    double cachedDopplerMag_[kRingPoints] = {};
    std::array<uint8_t, 4> cachedCol_[kRingPoints] = {};

    BhOrigin originOf(int bodyIdx) const {
        if (measuredBodies.count(bodyIdx)) return BhOrigin::Measured;
        if (upperLimitBodies.count(bodyIdx)) return BhOrigin::UpperLimit;
        if (estimatedByBody.count(bodyIdx)) return BhOrigin::Estimated;
        return BhOrigin::None;
    }

    const SmbhEstimate* estimateOf(int bodyIdx) const {
        const auto it = estimatedByBody.find(bodyIdx);
        return it == estimatedByBody.end() ? nullptr : &it->second;
    }

    // Renseigne le SMBH actif (mesuré ou estimé, jamais borne supérieure) pour un astre de sim.bodies (utilisé par LensPass).
    bool activeHoleForBody(const Sim& sim, int bodyIdx, double& outMassSun, double& outRsLy,
                           std::string& outName, bool& outEstimated) const {
        if (bodyIdx < 0 || static_cast<size_t>(bodyIdx) >= sim.bodies.size()) return false;
        if (upperLimitBodies.count(bodyIdx)) return false;
        const Body& b = sim.bodies[static_cast<size_t>(bodyIdx)];
        if (b.blackHole >= 0 && b.blackHole < static_cast<int>(holes.size())) {
            const Hole& h = holes[static_cast<size_t>(b.blackHole)];
            if (h.upperLimit) return false;
            outMassSun = std::pow(10.0, h.logMass);
            outRsLy = h.rsLy();
            outName = (h.name == "Sagittarius A*") ? std::string("Sgr A*") : h.name;
            outEstimated = false;
            return true;
        }
        const auto it = estimatedByBody.find(bodyIdx);
        if (it != estimatedByBody.end() && it->second.hasActiveHole()) {
            outMassSun = it->second.massSun();
            outRsLy = it->second.rsLy();
            outName = b.name + " (SMBH modèle)";
            outEstimated = true;
            return true;
        }
        return false;
    }

    bool load(const std::string& path, Sim& sim) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        std::getline(f, line);      // en-tête

        int milkyWay = -1;
        // Index rapide par clés de catalogue et vecteurs unitaires pour repli angulaire < 30"
        std::unordered_map<std::string, std::vector<int>> keyIndex;
        struct GalDir { int idx; Vec3 u; double dLy; };
        std::vector<GalDir> galDirs;
        galDirs.reserve(sim.bodies.size() / 2 + 16);

        for (size_t i = 0; i < sim.bodies.size(); ++i) {
            const Body& b = sim.bodies[i];
            if (b.name == "Centre de la Voie lactée") milkyWay = static_cast<int>(i);
            if (b.kind != Kind::Galaxy || b.structure || b.cluster || b.merged || b.nebula) continue;
            for (const std::string& k : catalogueKeys(b.name)) keyIndex[k].push_back(static_cast<int>(i));
            const double d = std::sqrt(dot(b.fixedPos, b.fixedPos));
            if (d > 0.0) galDirs.push_back({static_cast<int>(i), {b.fixedPos.x / d, b.fixedPos.y / d, b.fixedPos.z / d}, d});
        }

        constexpr double kCos30Arcsec = 0.9999999894235;      // cos(30")
        constexpr double kMpcToLy = 3.2615637769e6;
        addedMeasuredBodies = 0;

        auto attachToBody = [&](Body& b, int bodyIdx, const Hole& h, int holeIdx) {
            if (h.upperLimit) {
                upperLimitBodies.insert(bodyIdx);
                // Ne jamais activer b.blackHole >= 0 ni blackHoleRsLy sur une borne supérieure (évite bouton de vol et anneau)
                SmbhEstimate ul;
                ul.origin = BhOrigin::UpperLimit;
                ul.logMass = h.logMass;
                ul.method = h.method;
                ul.source = h.source;
                b.blackHoleText = formatSmbhText(ul, 0.0);
                return;
            }
            if (b.blackHole >= 0) return;      // déjà relié
            b.blackHole = holeIdx;
            b.blackHoleRsLy = h.rsLy();
            b.blackHoleName = h.name;
            measuredBodies.insert(bodyIdx);
            if (h.name == "Sagittarius A*") b.searchAliases = "Sgr A* ; Sagittarius A*";
            else if (b.searchAliases.empty()) b.searchAliases = h.name;
            else if (b.searchAliases.find(h.name) == std::string::npos) b.searchAliases += " ; " + h.name;
            if (b.name.rfind("PGC ", 0) == 0 && !h.name.empty()) {
                b.priority = std::min(b.priority, h.logMass >= 9.5 ? 4 : 7);
            }
            const double m = std::pow(10.0, h.logMass);
            const std::string mText = m >= 1e9 ? frNum(m / 1e9, 3) + " milliards de" : m >= 1e6 ? frNum(m / 1e6, 3) + " millions de" : frNum(m, 3);
            b.blackHoleText = mText + " masses solaires (" + h.method + " ; " + h.source +
                              ") ; anneau de photons à ~2,6 rayons de Schwarzschild (" + frDistance(0.5 * kShadowCritSchw * h.rsLy()) + ")";
            if (h.kerrConstrained) {
                b.blackHoleText += " ; " + h.kerrSource;
            } else {
                b.blackHoleText += ", Schwarzschild (spin non contraint), éclat : réglage d'affichage";
            }
        };

        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::vector<std::string> c;
            std::stringstream ss(line);
            for (std::string x; std::getline(ss, x, '\t');) c.push_back(x);
            if (c.size() < 18 || c[14] != "1") continue;      // une seule valeur retenue par trou noir (colonne « prefere »)
            Hole h;
            h.name = c[0];
            h.logMass = std::atof(c[6].c_str());
            h.errUp = std::atof(c[7].c_str());
            h.errDown = std::atof(c[8].c_str());
            h.upperLimit = c[9] == "1";
            h.method = c[10];
            h.source = c[17];
            if (!(h.logMass > 2.0) || c[13] != "smbh") continue;
            const KerrParams kp = knownKerrParams(h.name.c_str());
            h.spin = kp.aStar;
            h.incRad = kp.incRad;
            h.paRad = kp.paRad;
            h.kerrConstrained = kp.constrained;
            h.kerrSource = kp.source;

            std::vector<int> matchedBodies;
            if (h.name == "Sagittarius A*") {
                if (milkyWay >= 0) matchedBodies.push_back(milkyWay);
            } else {
                const auto keys = catalogueKeys(c[1] + " " + c[0]);
                std::unordered_set<int> seen;
                for (const std::string& k : keys) {
                    const auto it = keyIndex.find(k);
                    if (it == keyIndex.end()) continue;
                    for (int idx : it->second)
                        if (seen.insert(idx).second) matchedBodies.push_back(idx);
                }
                // Repli positionnel angulaire < 30" (récupère les SMBH dont le nom diffère entre catalogues)
                const double raDeg = std::atof(c[2].c_str());
                const double decDeg = std::atof(c[3].c_str());
                const double distMpc = std::atof(c[4].c_str());
                if (matchedBodies.empty() && (!c[2].empty() && !c[3].empty())) {
                    const Vec3 uTarget = icrsToEcl(raDeg, decDeg, 1.0);
                    double bestCos = kCos30Arcsec;
                    int bestIdx = -1;
                    for (const GalDir& gd : galDirs) {
                        const double cs = dot(uTarget, gd.u);
                        if (cs > bestCos) {
                            bestCos = cs;
                            bestIdx = gd.idx;
                        }
                    }
                    if (bestIdx >= 0) matchedBodies.push_back(bestIdx);
                }
                // Si toujours absent de sim.bodies et qu'il s'agit d'un vrai SMBH mesuré (hors borne supérieure) avec position
                // valide, créer un Body galaxie dédié (ex. NGC 4889, NGC 1277, NGC 1275, Cygnus A, Circinus, NGC 4945,
                // Holmberg 15A, Abell 1201 BCG).
                if (matchedBodies.empty() && !h.upperLimit && !c[2].empty() && !c[3].empty() && distMpc > 0.05) {
                    Body nb;
                    nb.name = !c[1].empty() ? c[1] : h.name;
                    nb.kind = Kind::Galaxy;
                    nb.fixedPos = icrsToEcl(raDeg, decDeg, distMpc * kMpcToLy);
                    nb.natureText = "galaxie ; distance publiée (" + frNum(distMpc, 1) + " Mpc ; " + h.source + ")";
                    nb.priority = h.logMass >= 9.5 ? 4 : 8;
                    const int newIdx = static_cast<int>(sim.bodies.size());
                    sim.bodies.push_back(std::move(nb));
                    const Vec3 uNew = icrsToEcl(raDeg, decDeg, 1.0);
                    galDirs.push_back({newIdx, uNew, distMpc * kMpcToLy});
                    for (const std::string& k : catalogueKeys(sim.bodies[static_cast<size_t>(newIdx)].name))
                        keyIndex[k].push_back(newIdx);
                    matchedBodies.push_back(newIdx);
                    ++addedMeasuredBodies;
                }
            }
            if (matchedBodies.empty()) continue;

            // Dédoublonnage : ignorer si le premier astre correspondant a déjà un SMBH mesuré (sauf doublons de noms connus)
            int primary = matchedBodies[0];
            if (!h.upperLimit && sim.bodies[static_cast<size_t>(primary)].blackHole >= 0) continue;

            h.body = primary;
            const int holeIdx = static_cast<int>(holes.size());
            holes.push_back(h);
            for (int idx : matchedBodies) {
                attachToBody(sim.bodies[static_cast<size_t>(idx)], idx, holes.back(), holeIdx);
            }
        }
        if (addedMeasuredBodies > 0) sim.refreshGalaxies();
        return !holes.empty();
    }

    // Enrichit les galaxies nommées de sim.bodies sans SMBH mesuré ni borne supérieure via HyperLEDA (niveaux 2–3 :
    // M-sigma puis 2MASS K, avec fraction d'occupation réelle). Retourne le nombre de galaxies dotées d'un SMBH estimé.
    size_t applyModelToGalaxies(Sim& sim, const std::string& ledaTsvPath) {
        LedaSmbhIndex leda;
        if (!leda.load(ledaTsvPath)) return 0;
        constexpr double kMpcToLy = 3.2615637769e6;
        size_t applied = 0;
        for (size_t i = 0; i < sim.bodies.size(); ++i) {
            Body& b = sim.bodies[i];
            const int idx = static_cast<int>(i);
            if (b.kind != Kind::Galaxy || b.structure || b.cluster || b.merged || b.nebula || b.unplaced) continue;
            if (b.blackHole >= 0 || measuredBodies.count(idx) || upperLimitBodies.count(idx)) continue;
            if (b.name == "Centre de la Voie lactée" || b.dwarfModel >= 0) continue;
            const double dLy = std::sqrt(dot(b.fixedPos, b.fixedPos));
            if (!(dLy > 1.0e4)) continue;
            const SmbhEstimate est = leda.estimateFor(b.name, dLy / kMpcToLy);
            if (est.origin != BhOrigin::Estimated || !est.hasActiveHole()) continue;
            estimatedByBody[idx] = est;
            b.blackHole = kEstimatedHoleTag;
            b.blackHoleRsLy = est.rsLy();
            b.blackHoleText = formatSmbhText(est, b.blackHoleRsLy);
            ++applied;
        }
        return applied;
    }

    void create(const Gpu& g) {
        for (int r = 0; r < kRing; ++r)
            for (int i = 0; i < StarRenderer::kCols; ++i) {
                vb[r][i] = createBuffer(g, kRingPoints * 4ull, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                void* p = nullptr;
                check(vkMapMemory(g.dev, vb[r][i].mem, 0, kRingPoints * 4ull, 0, &p), "tampon des trous noirs");
                cols[r][i] = static_cast<float*>(p);
            }
        gpu = true;
    }

    // Dessine l'anneau de photons de Bardeen (Schwarzschild exact a* = 0) pour un trou noir dynamique à la position `pos`
    // (ex. galaxie résolue de galaxies_formes.bin approchée par la caméra, ou SMBH estimé).
    void updateForDynamic(const Camera& cam, const Vec3& pos, double rsLy) {
        count = 0;
        if (!gpu || !(rsLy > 0.0)) return;
        const Vec3 rel{pos.x - cam.pos.x, pos.y - cam.pos.y, pos.z - cam.pos.z};
        const double d = std::sqrt(dot(rel, rel));
        if (d > 1.0e6 * rsLy || d <= 0.0) return;
        fillRingVertices(rel, d, rsLy, 0.0, 0.5 * kPi, 0.0, false, -1);
    }

    // Anneau du trou noir de l'astre suivi, sur le contour critique de Bardeen (1973), si la caméra est à moins de 10⁶ r_s.
    // Ne dessine JAMAIS d'anneau sur une borne supérieure (M33, M110…).
    // Sous 100 r_s, le shader lentille.frag prend le relais avec l'anneau/disque relativiste continu (Doppler EHT) :
    // le repère en points s'efface progressivement entre 140 r_s et 80 r_s pour éviter toute double superposition.
    void update(const Sim& sim, const Camera& cam) {
        count = 0;
        if (!gpu || sim.focus < 0) return;
        if (upperLimitBodies.count(sim.focus)) return;
        const Body& b = sim.bodies[static_cast<size_t>(sim.focus)];
        if (b.blackHole < 0 || !sim.visible(sim.focus)) return;
        const double rs = b.blackHoleRsLy;
        if (!(rs > 0.0)) return;
        const Vec3 c = sim.position(sim.focus), rel{c.x - cam.pos.x, c.y - cam.pos.y, c.z - cam.pos.z};
        const double d = std::sqrt(dot(rel, rel));
        if (d > 1.0e6 * rs || d <= 0.0) return;
        if (b.blackHole == kEstimatedHoleTag) {
            fillRingVertices(rel, d, rs, 0.0, 0.5 * kPi, 0.0, false, -1);
            return;
        }
        if (b.blackHole >= static_cast<int>(holes.size())) return;
        const Hole& h = holes[static_cast<size_t>(b.blackHole)];
        if (h.upperLimit) return;
        fillRingVertices(rel, d, rs, h.spin, h.incRad, h.paRad, h.kerrConstrained, b.blackHole);
    }

    // Constantes du dessin : positions relatives à la caméra (caméra à l'origine).
    void draw(VkCommandBuffer cmd, const StarRenderer& sr, PushConstants pc, uint32_t w, uint32_t h) const {
        if (!count) return;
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

private:
    void fillRingVertices(const Vec3& rel, double d, double rs, double spin, double incRad, double paRad,
                          bool kerrConstrained, int cacheKey) {
        const double dRs = d / std::max(rs, 1e-30);
        const double markerFade = std::clamp((dRs - 60.0) / 80.0, 0.15, 1.0);
        const double magOffset = -2.5 * std::log10(markerFade);
        ring_ = (ring_ + 1) % kRing;
        const Vec3 v{rel.x / d, rel.y / d, rel.z / d};
        const Vec3 refUp = std::fabs(v.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        const Vec3 baseX = unit(cross(v, refUp));
        const Vec3 baseY = cross(baseX, v);
        const double cpa = std::cos(paRad), spa = std::sin(paRad);
        const Vec3 eBeta{cpa * baseY.x + spa * baseX.x, cpa * baseY.y + spa * baseX.y, cpa * baseY.z + spa * baseX.z};
        const Vec3 eAlpha = cross(v, eBeta);
        const double rg = 0.5 * rs;
        if (cachedHole_ != cacheKey) {
            const double sinInc = kerrConstrained ? std::fabs(std::sin(incRad)) : 0.0;
            const double rIsco = kerrIsco(spin, true);
            const auto baseCol = colorOfTemperature(4500.0);
            for (uint32_t i = 0; i < kRingPoints; ++i) {
                const double psi = 2.0 * kPi * i / kRingPoints;
                const double bc = spin > 1e-6 ? kerrShadowRadius(spin, incRad, psi) : kShadowCritSchw;
                cachedBc_[i] = bc;
                cachedDopplerMag_[i] = 0.0;
                cachedCol_[i] = baseCol;
                if (kerrConstrained && sinInc > 1e-4) {
                    const double g = kerrDopplerFactor(std::max(rIsco, 3.0), bc, std::cos(psi), spin, sinInc);
                    const double boost = std::clamp(g * g * g, 0.15, 6.0);
                    cachedDopplerMag_[i] = -2.5 * std::log10(boost);
                    cachedCol_[i] = colorOfTemperature(std::clamp(4200.0 * g, 1800.0, 12000.0));
                }
            }
            cachedHole_ = cacheKey;
        }
        for (uint32_t i = 0; i < kRingPoints; ++i) {
            const double psi = 2.0 * kPi * i / kRingPoints;
            const double cosP = std::cos(psi), sinP = std::sin(psi);
            const double rad = cachedBc_[i] * rg;
            const Vec3 p{rel.x + rad * (cosP * eAlpha.x + sinP * eBeta.x),
                         rel.y + rad * (cosP * eAlpha.y + sinP * eBeta.y),
                         rel.z + rad * (cosP * eAlpha.z + sinP * eBeta.z)};
            const double dp = std::max(std::sqrt(dot(p, p)), 1e-15);
            cols[ring_][0][i] = static_cast<float>(p.x);
            cols[ring_][1][i] = static_cast<float>(p.y);
            cols[ring_][2][i] = static_cast<float>(p.z);
            cols[ring_][3][i] = static_cast<float>(1.0 + magOffset + cachedDopplerMag_[i] - 5.0 * std::log10(dp / 3.2615638) + 5.0);
            std::memcpy(&cols[ring_][4][i], cachedCol_[i].data(), 4);
            cols[ring_][5][i] = cols[ring_][6][i] = cols[ring_][7][i] = 0;
        }
        count = kRingPoints;
    }
};

}  // namespace univers
