// Appli PC « Univers » : le cycle de vie des étoiles branché sur l'appli (Soleil et étoiles nommées). À chaque image :
// rayon, teinte et éclat de chaque étoile à la date montrée (cycle_etoile.h), et la matière autour d'elle (cycle_matiere.h)
// pour celles assez proches de la caméra. Dessin : spheres.h (l'étoile), cycle_nebuleuse.h (la matière), points du
// catalogue (StarRenderer, éclat et couleur réécrits pour ces seules étoiles).
//
// Aujourd'hui, rien ne change : l'étoile garde son rayon et son éclat mesurés (le modèle ne donne que le changement).
#pragma once
#include "cycle_matiere.h"
#include "parallele.h"
#include "simulation.h"

namespace univers {

class CycleAppli {
public:
    static constexpr double kProfilMaxAl = 3000.0;      // au-delà, la matière autour d'une étoile ne fait pas un pixel
    static constexpr float kCache = 60.0f;              // magnitude absolue d'une étoile absente (pas née, éteinte)

    struct Astre {
        int body = -1;
        cycle::Vie vie;
        std::vector<cycle::Paquet> paquets;
        cycle::Vu vu;
        cycle::Bilan bilan;
        cycle::Profil profil;
        bool profilOk = false;
        std::string sourceTeff;      // température publiée utilisée pour le placement (vide : tirée de B-V)
        float pointMag = 0, pointMag0 = 0;      // éclat du point dessiné (magnitude absolue V) ; celui du catalogue
        uint32_t pointRgba = 0, pointRgba0 = 0;
        float writtenMag = 0;      // ce qui est dans la colonne de la carte graphique
        uint32_t writtenRgba = 0;
    };
    cycle::Grille grille;
    std::vector<Astre> astres;
    std::vector<int> deBody;      // rang dans astres de chaque astre de la simulation, -1 sinon

    bool ready() const { return grille.ready && !astres.empty(); }

    void build(const std::string& path, Sim& sim, const std::string& publiees = "") {
        if (!grille.load(path)) return;
        // Températures publiées (etoiles_cycle.tsv) : numéro du catalogue -> Teff, source.
        std::vector<std::pair<int64_t, std::pair<double, std::string>>> teffs;
        if (!publiees.empty()) {
            std::ifstream f(publiees);
            for (std::string l; std::getline(f, l);) {
                if (l.empty() || l[0] == '#') continue;
                std::vector<std::string> c;
                size_t from = 0;
                for (size_t tab; (tab = l.find('	', from)) != std::string::npos; from = tab + 1) c.push_back(l.substr(from, tab - from));
                c.push_back(l.substr(from));
                if (c.size() >= 4 && std::atof(c[2].c_str()) > 0) teffs.push_back({std::strtoll(c[0].c_str(), nullptr, 10), {std::atof(c[2].c_str()), c[3]}});
            }
        }
        astres.clear();
        deBody.assign(sim.bodies.size(), -1);
        for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i) {
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            if (b.kind != Kind::Sun && b.kind != Kind::Star) continue;
            if (b.kind == Kind::Star && (!sim.stars || b.star < 0)) continue;
            // Limite le cycle de vie aux étoiles nommées principales (Soleil, etoiles_noms.tsv, etoiles_cycle.tsv) :
            // évite d'animer en bloc les 2 208 hôtes d'exoplanètes (priority == 9) non dé-rougis qui explosaient en salves.
            double teff = 0;
            std::string srcTeff;
            for (const auto& [idx, ts] : teffs)
                if (b.kind == Kind::Star && idx == b.star) { teff = ts.first; srcTeff = ts.second; }
            if (b.kind == Kind::Star && b.priority >= 9 && teff <= 0) continue;
            const double mag = b.kind == Kind::Sun ? kSunAbsMag : sim.stars->mag()[b.star];
            Astre a;
            a.body = i;
            a.sourceTeff = srcTeff;
            a.vie = cycle::vieEtoile(grille, b.kind == Kind::Sun, mag, b.bv, teff);
            if (!a.vie.ok()) continue;
            a.paquets = cycle::paquets(a.vie);
            a.pointMag0 = static_cast<float>(mag);
            a.pointRgba0 = rgba(b.kind == Kind::Sun ? kSunBv : b.bv);
            a.pointMag = a.writtenMag = a.pointMag0;
            a.pointRgba = a.writtenRgba = a.pointRgba0;
            deBody[static_cast<size_t>(i)] = static_cast<int>(astres.size());
            astres.push_back(std::move(a));
        }
        sim.sunAlways = true;      // le Soleil reste montré à toute date, pour qu'on voie sa vie (sa place dans la Galaxie : voir le panneau)
        hasLastYears_ = false;
        profilComputed_.assign(astres.size(), 0);
    }

    const Astre* of(int body) const {
        if (body < 0 || static_cast<size_t>(body) >= deBody.size() || deBody[static_cast<size_t>(body)] < 0) return nullptr;
        return &astres[static_cast<size_t>(deBody[static_cast<size_t>(body)])];
    }

    static uint32_t rgba(double bv) {
        const auto c = colorOfBv(bv);
        return static_cast<uint32_t>(c[0]) | (static_cast<uint32_t>(c[1]) << 8) | (static_cast<uint32_t>(c[2]) << 16) | (static_cast<uint32_t>(c[3]) << 24);
    }

    // À chaque image, avant le dessin des sphères.
    void update(Sim& sim, const Camera& cam) {
        if (!ready()) return;
        const double dt = sim.years - kStartYears;
        // Cadence (20/11/2026 : 10 à 14 ms par image sur un seul cœur) : place de chaque étoile lue d'abord (Sim::position garde
        // un état commun), puis chaque étoile calculée à part sur tous les cœurs. Mêmes calculs, mêmes résultats.
        near_.assign(astres.size(), 0);
        bool needProfilOnly = false;
        const bool sameYears = hasLastYears_ && sim.years == lastYears_;
        for (size_t k = 0; k < astres.size(); ++k) {
            const int body = astres[k].body;
            if (!sim.visible(body)) {
                if (sameYears) astres[k].profilOk = false;
                continue;
            }
            const Vec3 p = sim.position(body) - cam.pos;
            near_[k] = std::sqrt(dot(p, p)) > kProfilMaxAl ? 0 : 1;
            if (sameYears) {
                if (!near_[k]) astres[k].profilOk = false;
                else if (profilComputed_[k]) astres[k].profilOk = (astres[k].profil.n > 0);
                else needProfilOnly = true;
            }
        }
        if (sameYears && !needProfilOnly) return;
        if (sameYears) {
            for (size_t k = 0; k < astres.size(); ++k) {
                if (!near_[k] || profilComputed_[k]) continue;
                Astre& a = astres[k];
                const cycle::Etat& s = a.vu.modele;
                const auto cs = cycle::couches(a.vie, a.paquets, a.vie.ageAujourdhui + dt, &a.bilan);
                if (!cs.empty()) {
                    const auto c = colorOfTemperature(s.teff > 0 ? s.teff : 5772.0);
                    // colorOfTemperature retourne déjà du sRGB linéaire : ne pas réappliquer pow(..., 2.2) !
                    const float col[3] = {c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f};
                    a.profil = cycle::profil(cs, s, col);
                    a.profilOk = a.profil.n > 0;
                }
                profilComputed_[k] = 1;
            }
            return;
        }
        parallele::pour(astres.size(), [&](uint64_t ka, uint64_t kb, unsigned) {
        for (uint64_t k = ka; k < kb; ++k) {
            Astre& a = astres[k];
            Body& b = sim.bodies[static_cast<size_t>(a.body)];
            a.vu = cycle::vuA(a.vie, dt);
            const cycle::Etat& s = a.vu.modele;
            b.lifeOn = true;
            b.lifeRadiusKm = a.vu.rayonKm;
            b.lifeTeff = a.vu.teff;
            b.lifeBv = a.vu.bv;
            b.lifeAbsMag = a.vu.magV;
            b.lifeBlack = s.trouNoir;
            b.lifeMapped = a.vu.etoile;      // surface de l'étoile elle-même (le Soleil garde sa carte) ; reste : teinte unie
            // Point du catalogue : transition douce sur [0, 100 ans] autour d'aujourd'hui (pas de saut brutal à 1e-6 an).
            const double blend = std::clamp(std::fabs(dt) / 100.0, 0.0, 1.0);
            const float targetMag = a.vu.magV < 90 ? static_cast<float>(a.vu.magV) : kCache;
            a.pointMag = blend <= 0.0 ? a.pointMag0 : static_cast<float>(a.pointMag0 * (1.0 - blend) + targetMag * blend);
            a.pointRgba = blend < 0.05 ? a.pointRgba0 : rgba(a.vu.bv);
            a.profilOk = false;
            profilComputed_[k] = 0;
            if (!near_[k]) continue;      // non montrée, ou trop loin pour que sa matière fasse un pixel
            profilComputed_[k] = 1;
            const auto cs = cycle::couches(a.vie, a.paquets, a.vie.ageAujourdhui + dt, &a.bilan);
            if (cs.empty()) continue;
            const auto c = colorOfTemperature(s.teff > 0 ? s.teff : 5772.0);
            // colorOfTemperature retourne déjà du sRGB linéaire (zéro double-gamma).
            const float col[3] = {c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f};
            a.profil = cycle::profil(cs, s, col);
            a.profilOk = a.profil.n > 0;
        }
        }, 512);
        lastYears_ = sim.years;
        hasLastYears_ = true;
    }
    std::vector<char> near_;      // étoile montrée et assez proche pour sa matière (update)
    std::vector<char> profilComputed_;
    double lastYears_ = 0;
    bool hasLastYears_ = false;

    // Pose « photo » (fenetre.cpp, photoMetering) : brillance moyenne, par unité d'exposition, des nébuleuses à l'écran
    // (dans le rayon qui contient la moitié de leur lumière), à la même échelle que les points des étoiles
    // (cycle_nebuleuse.h). Poids (0 à 1) : monte en continu quand la nébuleuse passe de 3 à 30 pixels de rayon, et baisse
    // quand l'étoile devient une sphère (1,5 à 15 pixels de rayon : le gaz passe alors à l'échelle des surfaces). weight,
    // surface : poids le plus fort et brillance pondérée (en logarithme) ; 0 : aucune.
    void photoMetering(const Sim& sim, const Camera& cam, double pixel, double& weight, double& surface) const {
        double wMax = 0, wSum = 0, logSum = 0;
        for (const Astre& a : astres) {
            // Seul l'astre suivi (ou très proche < 50 al) peut régler la pose photo : une nébuleuse lointaine hors-focus
            // ne doit jamais faire basculer tout le ciel sur asinh ni provoquer de flash global.
            const Vec3 c = sim.position(a.body) - cam.pos;
            const double dist = std::sqrt(dot(c, c));
            if (a.body != sim.focus && dist > 50.0) continue;
            const cycle::Etape e = a.vu.modele.etape;
            const bool gaz = e == cycle::Etape::Nuage || e == cycle::Etape::Enfouie || e == cycle::Etape::PostAGB || e == cycle::Etape::Nebuleuse ||
                             e == cycle::Etape::NaineBlanche || e == cycle::Etape::Supernova || e == cycle::Etape::EtoileNeutrons || e == cycle::Etape::TrouNoir;
            if (!gaz || !a.profilOk || a.profil.lumiere < 0.01) continue;
            const cycle::Profil& p = a.profil;
            double cum = 0, rDemi = p.r[p.n];
            for (int k = 0; k < p.n; ++k) {
                const double vk = 4.0 / 3.0 * cycle::kPi * (static_cast<double>(p.r[k + 1]) * p.r[k + 1] * p.r[k + 1] - static_cast<double>(p.r[k]) * p.r[k] * p.r[k]);
                cum += (0.2126 * p.rgb[k][0] + 0.7152 * p.rgb[k][1] + 0.0722 * p.rgb[k][2]) * vk;
                if (cum >= 0.5 * p.lumiere) { rDemi = p.r[k + 1]; break; }
            }
            if (dist <= 0 || rDemi <= 0) continue;
            const double z = dot(c, cam.fwd);
            if (z <= 0 && dist > rDemi) continue;      // derrière la caméra
            const double rPx = rDemi / dist / pixel, starPx = sim.bodies[static_cast<size_t>(a.body)].lifeRadiusKm / kLyInKm / dist / pixel;
            const double wt = std::clamp(std::log10(rPx / 3.0), 0.0, 1.0) * std::clamp(std::log10(15.0 / std::max(starPx, 1e-9)), 0.0, 1.0);
            if (wt <= 0) continue;
            const double surf = std::pow(10.0, -0.4 * 4.83) * 32.6156 * 32.6156 * pixel * pixel * 0.5 * p.lumiere / (cycle::kPi * rDemi * rDemi);
            if (surf <= 0) continue;
            wMax = std::max(wMax, wt);
            wSum += wt;
            logSum += wt * std::log(surf);
        }
        weight = wMax;
        surface = wSum > 0 ? std::exp(logSum / wSum) : 0.0;
    }

    // Réécrit l'éclat et la couleur des points de ces étoiles dans les colonnes du catalogue (avant la passe de dessin).
    // Seuls les mots qui changent partent à la carte graphique.
    void recordPoints(VkCommandBuffer cmd, const Sim& sim, StarRenderer& sr) {
        if (!ready()) return;
        bool any = false;
        for (Astre& a : astres) {
            const Body& b = sim.bodies[static_cast<size_t>(a.body)];
            const uint32_t idx = b.kind == Kind::Sun ? sr.count - 1 : static_cast<uint32_t>(b.star);
            if (idx >= sr.count || (b.kind != Kind::Sun && idx >= sr.count - 1)) continue;      // la dernière case est celle du Soleil
            if (a.pointMag == a.writtenMag && a.pointRgba == a.writtenRgba) continue;
            if (!any) {
                VkMemoryBarrier pre{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
                pre.srcAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
                pre.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                     VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &pre, 0, nullptr, 0, nullptr);
                any = true;
            }
            vkCmdUpdateBuffer(cmd, sr.vb[3].buf, 4ull * idx, 4, &a.pointMag);
            vkCmdUpdateBuffer(cmd, sr.vb[4].buf, 4ull * idx, 4, &a.pointRgba);
            a.writtenMag = a.pointMag;
            a.writtenRgba = a.pointRgba;
        }
        if (!any) return;
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &mb, 0, nullptr, 0, nullptr);
    }
};

}  // namespace univers