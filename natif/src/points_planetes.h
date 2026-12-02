// Appli PC « Univers » : les planètes et la Lune vues comme des points lumineux (avant les surfaces).
// Elles passent par le même dessin que les étoiles : on donne à chacune, à chaque image, la magnitude « absolue »
// qui, vue de la caméra, redonne exactement son éclat calculé (lumière du Soleil renvoyée, phase comprise).
#pragma once
#include "simulation.h"

namespace univers {

struct PlanetPoints {
    static constexpr uint32_t kMax = 512;
    static constexpr int kRing = 3;
    // Photométrie de secours pour les lunes sans magnitude mesurée dans planetes.tsv :
    // albédo géométrique supposé p_V = 0,15 (H = 5 log10(664,5 / (R_km * sqrt(p_V)))), dit explicitement dans l'interface.
    static constexpr double kAssumedAlbedo = 0.15;
    Buffer vb[kRing][StarRenderer::kCols];
    float* cols[kRing][StarRenderer::kCols] = {};
    int ring_ = 0;
    uint32_t count = 0, backCount = 0;      // les backCount premiers : derrière la sphère la plus proche (dessinés avant elle)

    void create(const Gpu& g) {
        for (int r = 0; r < kRing; ++r)
            for (int i = 0; i < StarRenderer::kCols; ++i) {
                vb[r][i] = createBuffer(g, kMax * 4, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                void* p = nullptr;
                check(vkMapMemory(g.dev, vb[r][i].mem, 0, kMax * 4, 0, &p), "tampon des planètes");
                cols[r][i] = static_cast<float*>(p);
                std::memset(p, 0, kMax * 4);
            }
    }

    // Magnitude apparente de secours pour une lune sans photométrie mesurée :
    // - si radiusKm > 0 : loi de Bowell/UAI avec albédo géométrique supposé (0,15) et phase de Lambert ;
    // - si radiusKm <= 0 : repère faible (albédo et rayon non mesurés), visible dans le voisinage de sa planète (< ~1 UA).
    static double fallbackMoonMag(const Body& b, Vec3 pos, Vec3 camPos) {
        const Vec3 d = pos - camPos;
        const double distLy = std::max(std::sqrt(dot(d, d)), 1e-15);
        const double distAu = distLy / kAuInLy;
        if (b.radiusKm > 0) {
            const double rAu = std::max(std::sqrt(dot(pos, pos)) / kAuInLy, 1e-12);
            const double cosA = std::clamp(dot(pos, d) / (std::max(std::sqrt(dot(pos, pos)), 1e-15) * distLy), -1.0, 1.0);
            const double alpha = std::acos(cosA);
            const double phase = std::max((std::sin(alpha) + (kPi - alpha) * std::cos(alpha)) / kPi, 1e-6);
            const double h = 5.0 * std::log10(664.5 / (b.radiusKm * std::sqrt(kAssumedAlbedo)));
            return h + 5.0 * std::log10(rAu * distAu) - 2.5 * std::log10(phase);
        }
        return 6.2 + 2.5 * std::log10(1.0 + (distAu / 0.25) * (distAu / 0.25));
    }

    // asSphere : astres déjà dessinés en sphère cette image (spheres.h) ; ils ne sont pas redessinés en point.
    // frontDist : distance de la sphère la plus proche ; les points plus proches qu'elle sont rangés à la fin et dessinés
    // après les sphères (audit E2 : une lune passant devant sa planète était cachée par le disque).
    void update(const Sim& sim, const Camera& cam, const std::vector<bool>& asSphere, double frontDist = 1e300) {
        ring_ = (ring_ + 1) % kRing;
        count = 0;
        std::vector<std::pair<bool, int>> order;
        for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i) {
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            if (b.kind != Kind::Planet || asSphere[static_cast<size_t>(i)] || !sim.visible(i)) continue;      // visible : place connue (éphémérides) ou calculée
            const Vec3 d = sim.position(i) - cam.pos;
            order.push_back({std::sqrt(dot(d, d)) < frontDist, i});
        }
        std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& c) { return a.first < c.first; });
        backCount = 0;
        for (const auto& [front, i] : order) {
            if (count >= kMax) break;
            if (!front) ++backCount;
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            const Vec3 p = sim.position(i), d = p - cam.pos;
            const double dist = std::max(std::sqrt(dot(d, d)), 1e-15);
            const double appMag = b.hasPhotometry ? sim.apparentMag(i, cam.pos) : fallbackMoonMag(b, p, cam.pos);
            cols[ring_][0][count] = static_cast<float>(p.x);
            cols[ring_][1][count] = static_cast<float>(p.y);
            cols[ring_][2][count] = static_cast<float>(p.z);
            cols[ring_][3][count] = static_cast<float>(appMag - 5.0 * std::log10(dist / 3.2615638) + 5.0);
            // Teinte moyenne de la carte de surface ; sans carte : teinte neutre (aucune couleur de surface avancée).
            uint8_t c[4] = {255, 255, 255, 255};
            if (b.tint[0] >= 0) {
                c[0] = static_cast<uint8_t>(b.tint[0]);
                c[1] = static_cast<uint8_t>(b.tint[1]);
                c[2] = static_cast<uint8_t>(b.tint[2]);
            } else if (!b.hasPhotometry) {
                c[0] = b.radiusKm > 0 ? 215 : 185;
                c[1] = b.radiusKm > 0 ? 220 : 200;
                c[2] = b.radiusKm > 0 ? 228 : 225;
            }
            std::memcpy(&cols[ring_][4][count], c, 4);
            cols[ring_][5][count] = cols[ring_][6][count] = cols[ring_][7][count] = 0;
            ++count;
        }
        // Le Soleil au-delà de l'ère des étoiles mesurées (cycle_appli.h, sunAlways) : le catalogue ne le dessine plus ; son
        // point, à l'éclat et à la couleur de la date montrée, quand il n'est pas déjà une sphère.
        const Body& sun = sim.bodies[0];
        if (count < kMax && sim.sunAlways && sim.starShare() <= 0 && sun.lifeOn && sun.lifeAbsMag < 90 && !asSphere[0]) {
            cols[ring_][0][count] = cols[ring_][1][count] = cols[ring_][2][count] = 0;
            cols[ring_][3][count] = static_cast<float>(sun.lifeAbsMag);
            const auto c = colorOfBv(sun.lifeBv);
            std::memcpy(&cols[ring_][4][count], c.data(), 4);
            cols[ring_][5][count] = cols[ring_][6][count] = cols[ring_][7][count] = 0;
            ++count;
        }
    }

    // À appeler juste après StarRenderer::draw (même pipeline, mêmes constantes). front : les points devant les sphères.
    void draw(VkCommandBuffer cmd, bool front = false) const {
        const uint32_t first = front ? backCount : 0, n = front ? count - backCount : backCount;
        if (!n) return;
        VkBuffer bufs[StarRenderer::kCols];
        VkDeviceSize offs[StarRenderer::kCols];
        for (int i = 0; i < StarRenderer::kCols; ++i) {
            bufs[i] = vb[ring_][i].buf;
            offs[i] = 0;
        }
        vkCmdBindVertexBuffers(cmd, 0, StarRenderer::kCols, bufs, offs);
        vkCmdDraw(cmd, n, 1, first, 0);
    }

    void release(const Gpu& g) {
        for (int r = 0; r < kRing; ++r)
            for (auto& b : vb[r]) {
                vkUnmapMemory(g.dev, b.mem);
                destroy(g, b);
            }
    }
};

}  // namespace univers