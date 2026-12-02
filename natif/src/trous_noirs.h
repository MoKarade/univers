// Appli PC « Univers » : le trou noir au centre des galaxies (Marc, 20/11/2026 : « je veux voir le trou noir si je zoome
// sur la Voie lactée ou toute autre galaxie »).
//
// Masses MESURÉES (trous_noirs.tsv, pipeline/natif/trous_noirs.py) : Sagittarius A* (GRAVITY Collaboration 2022, orbites
// d'étoiles), M87* (Event Horizon Telescope 2019, ombre du trou noir) et la compilation de van den Bosch 2016 (ApJ 831, 134 :
// orbites stellaires, gaz, masers, réverbération). Chaque trou noir est relié à la galaxie de l'appli qui porte le même
// numéro Messier, NGC ou IC ; il est posé à la place de cette galaxie.
//
// Ce qui est dessiné (repère, pas sa lumière) : l'anneau de photons sur le contour critique de Bardeen (1973) :
//   - Schwarzschild exact (a* = 0, √27/2 ≈ 2,6 rayons de Schwarzschild) quand le spin n'est pas contraint ;
//   - modèle relativiste de Kerr (contour asymétrique + effet Doppler) uniquement pour les trous noirs à spin/inclinaison
//     contraints (EHT 2019/2021 pour M87*, EHT 2022/2024 pour Sgr A*).
// Le centre reste noir : rien n'y est dessiné. L'éclat de l'anneau est un réglage d'affichage [modèle relativiste / supposé].
// Les points sont donnés relativement à la caméra, calculés en double précision : le rayon de Schwarzschild de Sgr A* (0,08 UA)
// est bien plus petit que l'arrondi d'une position en simple précision à 26 000 années-lumière (~100 UA).
#pragma once
#include <cctype>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "deviation.h"
#include "simulation.h"

namespace univers {

// Numéros Messier, NGC, IC, UGC d'un nom (« Andromède (M31) » -> {« M31 »} ; « M87 (NGC 4486) » -> {« M87 », « NGC4486 »}).
inline std::set<std::string> catalogueKeys(const std::string& name) {
    std::set<std::string> out;
    const std::string pre[] = {"NGC", "IC", "UGC", "M"};
    for (size_t i = 0; i < name.size(); ++i) {
        if (i > 0 && std::isalpha(static_cast<unsigned char>(name[i - 1]))) continue;
        for (const std::string& p : pre) {
            if (name.compare(i, p.size(), p) != 0) continue;
            size_t j = i + p.size();
            while (j < name.size() && name[j] == ' ') ++j;
            size_t k = j;
            while (k < name.size() && std::isdigit(static_cast<unsigned char>(name[k]))) ++k;
            if (k > j && (k == name.size() || !std::isalnum(static_cast<unsigned char>(name[k])))) out.insert(p + name.substr(j, k - j));
            break;
        }
    }
    return out;
}

struct BlackHoles {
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
    static constexpr uint32_t kRingPoints = 720;
    static constexpr int kRing = 3;
    Buffer vb[kRing][StarRenderer::kCols];
    float* cols[kRing][StarRenderer::kCols] = {};
    int ring_ = 0;
    uint32_t count = 0;
    bool gpu = false;
    // Cache du profil de contour Bardeen + Doppler pour le trou noir suivi (évite de recalculer 720 points à chaque image).
    int cachedHole_ = -1;
    double cachedBc_[kRingPoints] = {};
    double cachedDopplerMag_[kRingPoints] = {};
    std::array<uint8_t, 4> cachedCol_[kRingPoints] = {};

    bool load(const std::string& path, Sim& sim) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        std::getline(f, line);      // en-tête
        int milkyWay = -1;
        for (size_t i = 0; i < sim.bodies.size(); ++i)
            if (sim.bodies[i].name == "Centre de la Voie lactée") milkyWay = static_cast<int>(i);
        while (std::getline(f, line)) {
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
            if (h.name == "Sagittarius A*") h.body = milkyWay;
            else {
                const auto keys = catalogueKeys(c[1] + " " + c[0]);
                for (size_t i = 0; i < sim.bodies.size() && h.body < 0 && !keys.empty(); ++i) {
                    const Body& b = sim.bodies[i];
                    if (b.kind != Kind::Galaxy || b.structure || b.merged || b.nebula) continue;      // ni un double fondu (caché), ni une nébuleuse
                    for (const std::string& k : catalogueKeys(b.name))
                        if (keys.count(k)) { h.body = static_cast<int>(i); break; }
                }
            }
            if (h.body < 0) continue;
            Body& b = sim.bodies[static_cast<size_t>(h.body)];
            if (b.blackHole >= 0) continue;      // déjà relié
            b.blackHole = static_cast<int>(holes.size());
            b.blackHoleRsLy = h.rsLy();
            b.blackHoleName = h.name;
            if (h.name == "Sagittarius A*") b.searchAliases = "Sgr A* ; Sagittarius A*";
            else if (b.searchAliases.empty()) b.searchAliases = h.name;
            const double m = std::pow(10.0, h.logMass);
            const std::string mText = m >= 1e9 ? frNum(m / 1e9, 3) + " milliards de" : m >= 1e6 ? frNum(m / 1e6, 3) + " millions de" : frNum(m, 3);
            b.blackHoleText = (h.upperLimit ? "moins de " : "") + mText + " masses solaires (" + h.method + " ; " + h.source +
                              ") ; anneau de photons à ~2,6 rayons de Schwarzschild (" + frDistance(0.5 * kShadowCritSchw * h.rsLy()) + ")";
            if (h.kerrConstrained) {
                b.blackHoleText += " ; " + h.kerrSource;
            } else {
                b.blackHoleText += ", Schwarzschild (spin non contraint), éclat : réglage d'affichage";
            }
            holes.push_back(h);
        }
        return !holes.empty();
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

    // Anneau du trou noir de l'astre suivi, sur le contour critique de Bardeen (1973), si la caméra est à moins de 10⁶ r_s.
    // Sous 100 r_s, le shader lentille.frag prend le relais avec l'anneau/disque relativiste continu (Doppler EHT) :
    // le repère en points s'efface progressivement entre 140 r_s et 80 r_s pour éviter toute double superposition.
    void update(const Sim& sim, const Camera& cam) {
        count = 0;
        if (!gpu || sim.focus < 0) return;
        const Body& b = sim.bodies[static_cast<size_t>(sim.focus)];
        if (b.blackHole < 0 || !sim.visible(sim.focus)) return;
        const double rs = b.blackHoleRsLy;
        const Vec3 c = sim.position(sim.focus), rel{c.x - cam.pos.x, c.y - cam.pos.y, c.z - cam.pos.z};
        const double d = std::sqrt(dot(rel, rel));
        if (d > 1.0e6 * rs || d <= 0) return;
        const Hole& h = holes[static_cast<size_t>(b.blackHole)];
        // Atténuation progressive du repère en points quand le rendu relativiste continu de lentille.frag (D < 100 r_s) domine.
        const double dRs = d / std::max(rs, 1e-30);
        const double markerFade = std::clamp((dRs - 60.0) / 80.0, 0.15, 1.0);
        const double magOffset = -2.5 * std::log10(markerFade);
        ring_ = (ring_ + 1) % kRing;
        const Vec3 v{rel.x / d, rel.y / d, rel.z / d};
        // Repère du plan du ciel orienté selon l'angle de position de l'axe de spin (eBeta : axe projeté, eAlpha = v x eBeta).
        const Vec3 refUp = std::fabs(v.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
        const Vec3 baseX = unit(cross(v, refUp));
        const Vec3 baseY = cross(baseX, v);
        const double cpa = std::cos(h.paRad), spa = std::sin(h.paRad);
        const Vec3 eBeta{cpa * baseY.x + spa * baseX.x, cpa * baseY.y + spa * baseX.y, cpa * baseY.z + spa * baseX.z};
        const Vec3 eAlpha = cross(v, eBeta);
        const double rg = 0.5 * rs;      // G M / c² en années-lumière
        if (cachedHole_ != b.blackHole) {
            const double sinInc = h.kerrConstrained ? std::fabs(std::sin(h.incRad)) : 0.0;
            const double rIsco = kerrIsco(h.spin, true);
            const auto baseCol = colorOfTemperature(4500.0);
            for (uint32_t i = 0; i < kRingPoints; ++i) {
                const double psi = 2.0 * kPi * i / kRingPoints;
                const double bc = h.spin > 1e-6 ? kerrShadowRadius(h.spin, h.incRad, psi) : kShadowCritSchw;
                cachedBc_[i] = bc;
                cachedDopplerMag_[i] = 0.0;
                cachedCol_[i] = baseCol;
                if (h.kerrConstrained && sinInc > 1e-4) {
                    const double g = kerrDopplerFactor(std::max(rIsco, 3.0), bc, std::cos(psi), h.spin, sinInc);
                    const double boost = std::clamp(g * g * g, 0.15, 6.0);
                    cachedDopplerMag_[i] = -2.5 * std::log10(boost);
                    cachedCol_[i] = colorOfTemperature(std::clamp(4200.0 * g, 1800.0, 12000.0));
                }
            }
            cachedHole_ = b.blackHole;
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
            cols[ring_][3][i] = static_cast<float>(1.0 + magOffset + cachedDopplerMag_[i] - 5.0 * std::log10(dp / 3.2615638) + 5.0);      // réglage d'affichage [modèle relativiste]
            std::memcpy(&cols[ring_][4][i], cachedCol_[i].data(), 4);
            cols[ring_][5][i] = cols[ring_][6][i] = cols[ring_][7][i] = 0;
        }
        count = kRingPoints;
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
};

}  // namespace univers
