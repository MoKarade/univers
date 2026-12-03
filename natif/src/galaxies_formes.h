// Appli PC « Univers » : galaxies de forme MESURÉE, faites de particules (Marc, 13/11/2026 : « plus de galaxies images »).
//
// Données : galaxies_formes.bin (pipeline/natif/galaxies_formes.py) : 532 427 galaxies du Siena Galaxy Atlas 2020 et
// d'HyperLEDA, avec diamètre D26, rapport d'axes, angle de position, type, magnitude r et couleur g - r mesurés quand ils
// existent, distance de Cosmicflows-4 ou décalage vers le rouge. Leurs points du grand catalogue (galaxies.bin) sont
// marqués : galaxies.vert ne les dessine plus, ce module prend leur place.
// Dessin (shaders/galaxie_formes.vert) : de loin, un point au vrai éclat ; dès que la galaxie dépasse 2 pixels à l'écran,
// une galaxie de particules générées à la volée sur la carte graphique (graine fixe par galaxie, rien n'est stocké), en
// fondu jusqu'à 8 pixels, la lumière totale conservée. Nombre de particules selon la taille à l'écran, plafonné.
#pragma once
#include "gaia.h"
#include "galaxies.h"
#include <unordered_map>

namespace univers {

class GalaxyShapes {
public:
    bool ready = false;
    uint32_t count = 0, shown = 0;      // galaxies, galaxies montrées en particules à la dernière image
    uint64_t particles = 0;
    // Mesure pour la pose « photo » (fenetre.cpp, voir photoMetering) : poids le plus fort des galaxies résolues dans
    // l'image (0 à 1) et brillance de surface moyenne (flux par pixel, exposition 1) pondérée, en logarithme.
    double photoWeight = 0, photoSurface = 0;
    float ageing[4] = {1, 1, 1, 1};      // vieillissement : lumière disque (comp. 1), bulbe et elliptiques (comp. 2), puis températures
    // Suivi O(1) de la galaxie de forme la plus proche de la caméra (mis à jour dans prepare(), pour lentille SMBH dynamique).
    int nearestIdx = -1;
    double nearestDistLy = 1e300;
    Vec3 nearestPos{0, 0, 0};

    struct Rec { float ux, uy, uz, z, d, diam, ba, pa, T, r, gr; uint32_t f; };
    static_assert(sizeof(Rec) == 48, "fiche de galaxies_formes.bin : 48 octets");
    const Rec* nearestRec() const {
        return nearestIdx >= 0 && static_cast<size_t>(nearestIdx) < recs_.size() ? &recs_[static_cast<size_t>(nearestIdx)] : nullptr;
    }
    double nearestD0Ly() const {
        return nearestIdx >= 0 && static_cast<size_t>(nearestIdx) < world_.size() ? world_[static_cast<size_t>(nearestIdx)].d0 : 0.0;
    }

    // Lecture des fiches seulement (sans carte graphique) : sert aussi aux contrôles (essai_selection).
    bool loadRecords(const std::string& path) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return false;
        const size_t bytes = static_cast<size_t>(f.tellg());
        if (bytes < 64) return false;
        std::vector<char> b(bytes);
        f.seekg(0);
        f.read(b.data(), static_cast<std::streamsize>(bytes));
        if (std::memcmp(b.data(), "UNIVGFM1", 8) != 0) return false;
        std::memcpy(&count, b.data() + 8, 4);
        if (bytes < 64 + static_cast<size_t>(count) * sizeof(Rec)) return false;
        recs_.resize(count);
        std::memcpy(recs_.data(), b.data() + 64, static_cast<size_t>(count) * sizeof(Rec));
        return true;
    }

    bool create(const Gpu& g, const std::string& path, VkFormat hdrFormat) {
        if (!loadRecords(path)) return false;
        // Alloue count + 1 emplacements : le dernier (focusSlot = count) est un tampon dynamique de 48 octets
        // mis à jour par vkCmdUpdateBuffer avant la passe HDR pour garantir zéro galaxie vide au zoom.
        std::vector<Rec> initRecs = recs_;
        initRecs.push_back(Rec{});
        recBuf_ = uploadStorage(g, initRecs.data(), static_cast<VkDeviceSize>(initRecs.size()) * sizeof(Rec));
        const VkDeviceSize slots = static_cast<VkDeviceSize>(count) + 1;
        for (int r = 0; r < kRing; ++r) {
            pos_[r] = createBuffer(g, slots * 16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, pos_[r].mem, 0, VK_WHOLE_SIZE, 0, &posMap_[r]), "galaxies : positions");
            np_[r] = createBuffer(g, slots * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, np_[r].mem, 0, VK_WHOLE_SIZE, 0, &npMap_[r]), "galaxies : particules");
            ind_[r] = createBuffer(g, static_cast<VkDeviceSize>(kMaxShown) * 16, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, ind_[r].mem, 0, VK_WHOLE_SIZE, 0, &indMap_[r]), "galaxies : dessins");
        }
        world_.resize(count);
        zPlaces_.resize(count);
        for (uint32_t i = 0; i < count; ++i) zPlaces_[i] = GalaxyRenderer::zPlace(recs_[i].z);
        createPipeline(g, hdrFormat);
        ready = true;
        return true;
    }

    // Configure le slot de repli (focusSlot = count) pour une galaxie suivie absente de galaxies_formes.bin
    // (ex. Cosmicflows-4, galaxie nommée ou hôte SMBH) : ne sera activé dans prepare() que si aucune vraie galaxie
    // du fichier ne couvre déjà worldPos.
    void setFocusGalaxy(bool active, const Vec3& worldPos, double d0Ly, float diamArcmin, float ba, float pa,
                        float morphT, float rMag, float gr, uint32_t seed) {
        focusActive_ = active && d0Ly > 1.0;
        focusWorldPos_ = worldPos;
        focusD0Ly_ = d0Ly;
        if (!focusActive_) return;
        const double norm = std::sqrt(dot(worldPos, worldPos));
        const Vec3 u = norm > 1e-6 ? Vec3{worldPos.x / norm, worldPos.y / norm, worldPos.z / norm} : Vec3{1.0, 0.0, 0.0};
        Rec nr{};
        nr.ux = static_cast<float>(u.x);
        nr.uy = static_cast<float>(u.y);
        nr.uz = static_cast<float>(u.z);
        nr.z = static_cast<float>(std::clamp(d0Ly / 1.44e10, 0.0, 12.0));
        nr.d = static_cast<float>(d0Ly);
        nr.diam = std::clamp(diamArcmin, 0.05f, 180.0f);
        nr.ba = std::clamp(ba, 0.12f, 1.0f);
        nr.pa = pa;
        nr.T = morphT;
        nr.r = rMag;
        nr.gr = gr;
        nr.f = (seed << 8);      // bits hauts = graine déterministe ; bits 0..5 = 0 (synthétique)
        if (std::memcmp(&nr, &focusRec_, sizeof(Rec)) != 0) {
            focusRec_ = nr;
            focusDirty_ = true;
        }
    }

    // À appeler HORS passe de rendu (avant beginPass) : envoie les 48 octets du slot focus dans recBuf_ (DEVICE_LOCAL).
    void uploadFocus(VkCommandBuffer cmd) {
        if (!ready || !focusDirty_) return;
        const VkDeviceSize off = static_cast<VkDeviceSize>(count) * sizeof(Rec);
        VkBufferMemoryBarrier pre{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        pre.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        pre.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        pre.srcQueueFamilyIndex = pre.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        pre.buffer = recBuf_.buf;
        pre.offset = off;
        pre.size = sizeof(Rec);
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &pre, 0, nullptr);
        vkCmdUpdateBuffer(cmd, recBuf_.buf, off, sizeof(Rec), &focusRec_);
        VkBufferMemoryBarrier post{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        post.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        post.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        post.srcQueueFamilyIndex = post.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        post.buffer = recBuf_.buf;
        post.offset = off;
        post.size = sizeof(Rec);
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 0, nullptr, 1, &post, 0, nullptr);
        focusDirty_ = false;
    }

    // À chaque image, avant le dessin : place de chaque galaxie (distance mesurée, ou décalage vers le rouge par la table de
    // l'appli) et choix de celles assez grandes à l'écran pour être montrées en particules.
    bool deepTime = false;      // date montrée au-delà de ±3 Ma (posé par la fenêtre, Sim::deepTime)
    void prepare(const Camera& cam, const GalaxyRenderer& cat, uint32_t height) {
        if (!ready) return;
        ring_ = (ring_ + 1) % kRing;
        const bool updateWorld = cat.tableVersion != version_;
        const bool first = version_ == ~0ull;
        if (updateWorld) version_ = cat.tableVersion;
        const double k = cat.scale;
        const double pxPerRad = height / (2.0 * cam.tanHalf);
        pxPerRad_ = pxPerRad;
        auto* pos = static_cast<float*>(posMap_[ring_]);
        auto* np = static_cast<uint32_t*>(npMap_[ring_]);
        auto* ind = static_cast<VkDrawIndirectCommand*>(indMap_[ring_]);
        const double tx = cam.tanHalf * cam.aspect * 1.05, ty = cam.tanHalf * 1.05;
        shown = 0;
        particles = 0;
        nearestIdx = -1;
        nearestDistLy = 1e300;
        nearestPos = {0, 0, 0};
        pos[count * 4] = pos[count * 4 + 1] = pos[count * 4 + 2] = pos[count * 4 + 3] = 0.0f;
        np[count] = 0;
        double focusTol2 = 0.0;
        if (focusActive_) {
            const double fDa = focusD0Ly_ / (1.0 + std::max(0.0, static_cast<double>(focusRec_.z)));
            const double fR26 = 0.5 * static_cast<double>(focusRec_.diam) * 2.9088821e-4 * fDa;
            const double tol = std::max(2.0 * fR26, 1.0e5);
            focusTol2 = tol * tol;
        }
        double wMax = 0, wSum = 0, logSum = 0;
        const unsigned nt = parallele::morceaux(count);
        tranches_.resize(nt);
        parallele::pour(count, [&](uint64_t ia, uint64_t ib, unsigned ti) {
            ShapeTranche& T = tranches_[ti];
            T.cand.clear();
            T.wMax = 0;
            T.wSum = 0;
            T.logSum = 0;
            T.nearIdx = -1;
            T.nearDist = 1e300;
            T.nearPos = {0, 0, 0};
            T.hasNearFocus = false;
            for (uint32_t i = static_cast<uint32_t>(ia); i < ib; ++i) {
                if (updateWorld) {
                    const Rec& r = recs_[i];
                    // Distance comobile d0 à t = 0 (invariante) et distance à la date montrée d = d0 × a(t) hors Groupe local lié (4,5 Mal).
                    const double d0 = r.d > 0 ? static_cast<double>(r.d)
                                              : (first ? cat.distanceLy0(r.z) : cat.distanceAt0(zPlaces_[i]));
                    const double d = d0 > 4.5e6 ? d0 * k : d0;
                    world_[i] = {r.ux * d, r.uy * d, r.uz * d, d, d0};
                }
                const W& w = world_[i];
                const double rx = w.x - cam.pos.x, ry = w.y - cam.pos.y, rz = w.z - cam.pos.z;
                pos[i * 4] = static_cast<float>(rx);
                pos[i * 4 + 1] = static_cast<float>(ry);
                pos[i * 4 + 2] = static_cast<float>(rz);
                pos[i * 4 + 3] = static_cast<float>(w.d0);      // d0 (t = 0) : R26 = 0,5 diam dA et L_r restent invariants avec a(t)
                np[i] = 0;
                // Groupe local lié : coupure à 4,5 Mal (Karachentsev et al. 2009 : surface de vitesse nulle ~3,2–3,5 Mal).
                // Les groupes externes (M81, Cen A, Sculpteur) suivent l'expansion en temps profond sans disparaître.
                if ((!hidden_.empty() && hidden_[i]) || (deepTime && recs_[i].d > 0 && recs_[i].d <= 4.5e6)) {
                    pos[i * 4 + 3] = 0.0f;
                    continue;
                }
                if (focusActive_ && !T.hasNearFocus) {
                    const double dfx = w.x - focusWorldPos_.x, dfy = w.y - focusWorldPos_.y, dfz = w.z - focusWorldPos_.z;
                    if (dfx * dfx + dfy * dfy + dfz * dfz < focusTol2) T.hasNearFocus = true;
                }
                const double dc = std::sqrt(rx * rx + ry * ry + rz * rz);
                if (dc < T.nearDist) {
                    T.nearDist = dc;
                    T.nearIdx = static_cast<int>(i);
                    T.nearPos = {w.x, w.y, w.z};
                }
                // Diamètre physique exact par distance angulaire d_A = d0 / (1 + z), invariant avec a(t).
                const double dA = w.d0 / (1.0 + std::max(0.0, static_cast<double>(recs_[i].z)));
                const double size = recs_[i].diam * 2.9088821e-4 * dA;      // diamètre physique (al)
                const double px = size / std::max(dc, 1.0) * pxPerRad;
                if (px < 2.0) continue;
                // dans le champ (avec la marge de la taille de la galaxie)
                const double f = rx * cam.fwd.x + ry * cam.fwd.y + rz * cam.fwd.z;
                if (f < -size) continue;
                const double x = rx * cam.right.x + ry * cam.right.y + rz * cam.right.z, y = rx * cam.up.x + ry * cam.up.y + rz * cam.up.z;
                const double fz = std::max(f, 1.0);
                if (std::fabs(x) > fz * tx + size || std::fabs(y) > fz * ty + size) continue;
                if (px > 40.0 && f > 0) {
                    const double fl = std::pow(10.0, -0.4 * recs_[i].r) * (w.d0 / std::max(dc, 1.0)) * (w.d0 / std::max(dc, 1.0));
                    const double surf = fl / (0.785398 * px * px * std::max(static_cast<double>(recs_[i].ba), 0.2));
                    const double r = 0.5 * size / fz;      // rayon du disque, en tangente
                    const double inX = std::clamp((cam.tanHalf * cam.aspect - std::fabs(x / fz) + r) / (2.0 * r), 0.0, 1.0);
                    const double inY = std::clamp((cam.tanHalf - std::fabs(y / fz) + r) / (2.0 * r), 0.0, 1.0);
                    const double wt = std::clamp(std::log(px / 40.0) / std::log(4.0), 0.0, 1.0) * inX * inY;
                    if (wt > 0 && surf > 0) {
                        T.wMax = std::max(T.wMax, wt);
                        T.wSum += wt;
                        T.logSum += wt * std::log(surf);
                    }
                }
                // Budget dynamique haute fidélité : jusqu'à 1 000 000 particules pour la galaxie zoomée (px > 350), lisse en dessous.
                const double rawN = px > 350.0 ? std::clamp(px * px * 1.15, 75000.0, 1000000.0)
                                               : std::clamp(px * px * 0.55, 64.0, 75000.0);
                T.cand.push_back({i, static_cast<uint32_t>(rawN), static_cast<float>(px)});
            }
        });
        std::vector<Cand> allCand;
        size_t totalCand = 0;
        bool hasRealNearFocus = false;
        for (const ShapeTranche& T : tranches_) {
            wMax = std::max(wMax, T.wMax);
            wSum += T.wSum;
            logSum += T.logSum;
            totalCand += T.cand.size();
            hasRealNearFocus = hasRealNearFocus || T.hasNearFocus;
            if (T.nearDist < nearestDistLy) {
                nearestDistLy = T.nearDist;
                nearestIdx = T.nearIdx;
                nearestPos = T.nearPos;
            }
        }
        allCand.reserve(totalCand + 1);
        for (const ShapeTranche& T : tranches_) allCand.insert(allCand.end(), T.cand.begin(), T.cand.end());
        // Si aucune galaxie réelle de galaxies_formes.bin ne couvre la galaxie suivie, activer focusSlot (count)
        // en priorité absolue pour garantir zéro galaxie vide au zoom.
        if (focusActive_ && !hasRealNearFocus) {
            const double rx = focusWorldPos_.x - cam.pos.x, ry = focusWorldPos_.y - cam.pos.y, rz = focusWorldPos_.z - cam.pos.z;
            pos[count * 4] = static_cast<float>(rx);
            pos[count * 4 + 1] = static_cast<float>(ry);
            pos[count * 4 + 2] = static_cast<float>(rz);
            pos[count * 4 + 3] = static_cast<float>(focusD0Ly_);
            const double dc = std::sqrt(rx * rx + ry * ry + rz * rz);
            const double dA = focusD0Ly_ / (1.0 + std::max(0.0, static_cast<double>(focusRec_.z)));
            const double size = static_cast<double>(focusRec_.diam) * 2.9088821e-4 * dA;
            const double px = size / std::max(dc, 1.0) * pxPerRad;
            const double f = rx * cam.fwd.x + ry * cam.fwd.y + rz * cam.fwd.z;
            if (px >= 2.0 && f >= -size) {
                if (px > 40.0 && f > 0.0) {
                    const double fl = std::pow(10.0, -0.4 * focusRec_.r) * (focusD0Ly_ / std::max(dc, 1.0)) * (focusD0Ly_ / std::max(dc, 1.0));
                    const double surf = fl / (0.785398 * px * px * std::max(static_cast<double>(focusRec_.ba), 0.2));
                    const double wt = std::clamp(std::log(px / 40.0) / std::log(4.0), 0.0, 1.0);
                    if (wt > 0.0 && surf > 0.0) {
                        wMax = std::max(wMax, wt);
                        wSum += wt;
                        logSum += wt * std::log(surf);
                    }
                }
                const double rawN = px > 350.0 ? std::clamp(px * px * 1.15, 120000.0, 1000000.0)
                                               : std::clamp(px * px * 0.70, 512.0, 120000.0);
                allCand.push_back({count, static_cast<uint32_t>(rawN), static_cast<float>(px) + 1.0e6f});
            }
        }
        // Prioriser les plus grandes galaxies à l'écran pour garantir jusqu'à 1 000 000 particules sur la galaxie zoomée.
        std::sort(allCand.begin(), allCand.end(), [](const Cand& a, const Cand& b) { return a.px > b.px; });
        for (const Cand& c : allCand) {
            if (shown >= kMaxShown) break;
            if (particles + c.n > kMaxParticles) continue;
            np[c.i] = c.n;
            particles += c.n;
            ind[shown++] = {c.n, 1, 0, c.i};      // une instance : la galaxie c.i (gl_InstanceIndex)
        }
        photoWeight = wMax;
        photoSurface = wSum > 0 ? std::exp(logSum / wSum) : 0.0;
    }

    // Galaxies proches placées d'après leur décalage vers le rouge : sous cz ≈ 1 500 km/s, la vitesse propre de la galaxie
    // domine et la distance tirée de z est fausse (NGC 2976 posée à 68 000 al, en satellite de la Voie lactée, alors que
    // Cosmicflows-4 la mesure à 3,6 Mpc). Quand une galaxie de Cosmicflows-4 (distance mesurée : Tully-Fisher, céphéides,
    // pointe des géantes rouges…) est dans la même direction (moins de 0,1°), sa distance mesurée remplace celle de z.
    // À appeler avant snapNames. Rend le nombre de distances remplacées.
    static constexpr double kZInconnue = 0.001;

    // Formes rangées par cases de 0,5° du ciel, pour retrouver vite celles d'une direction.
    using Grid = std::unordered_map<uint64_t, std::vector<uint32_t>>;
    static uint64_t cellKey(double ux, double uy, double uz, int dl, int db) {
        constexpr double kBin = 0.5 * 3.14159265358979 / 180.0;      // cases de 0,5° en latitude et longitude
        const long b = static_cast<long>(std::floor(std::asin(std::clamp(uz, -1.0, 1.0)) / kBin)) + db;
        const long l = static_cast<long>(std::floor((std::atan2(uy, ux) + 3.14159265358979) / kBin)) + dl;
        return static_cast<uint64_t>((b + 1000) * 4000 + ((l % 720) + 720) % 720);
    }
    Grid makeGrid() const {
        Grid grid;
        for (uint32_t i = 0; i < count; ++i) grid[cellKey(recs_[i].ux, recs_[i].uy, recs_[i].uz, 0, 0)].push_back(i);
        return grid;
    }
    // Décalage vers le rouge écrit dans la fiche (« z = 0.0038 ») ; 0 s'il n'y en a pas.
    static double zOfText(const std::string& t) {
        const size_t k = t.rfind("z = ");
        return k == std::string::npos ? 0.0 : std::atof(t.c_str() + k + 4);
    }
    // La forme d'une galaxie nommée, dans la direction (ux, uy, uz) : parmi les formes à moins de 0,1°, celle dont le centre
    // est le plus près EN UNITÉS DE SON PROPRE RAYON ; une forme dont le z (à 0,002 près) ou la distance mesurée (à 2 %)
    // contredit la fiche passe après. Avant : la plus proche en angle, si bien qu'une petite galaxie de fond posée sur une
    // grande prenait son nom (IC 3546 nommée sur une galaxie à z = 0,17, à 2,4 milliards d'al ; essai_selection, 20/11/2026).
    int bestRec(const Grid& grid, double ux, double uy, double uz, double zName, double dName) const {
        constexpr double kCos = 0.99999847691, kArcmin = 2.9088821e-4;      // cos(0,1°) ; une minute d'arc en radians
        double best = 1e300;
        int bi = -1;
        for (int db = -1; db <= 1; ++db)
            for (int dl = -1; dl <= 1; ++dl) {
                const auto it = grid.find(cellKey(ux, uy, uz, dl, db));
                if (it == grid.end()) continue;
                for (uint32_t i : it->second) {
                    const Rec& r = recs_[i];
                    const double nu = std::sqrt(double(r.ux) * r.ux + double(r.uy) * r.uy + double(r.uz) * r.uz);      // simple précision : renormalisée
                    const double c = (ux * r.ux + uy * r.uy + uz * r.uz) / nu;
                    if (c < kCos) continue;
                    const double ang = std::sqrt(std::max(2.0 * (1.0 - c), 0.0));
                    double score = ang / std::max(0.5 * static_cast<double>(r.diam) * kArcmin, 1e-6);
                    if (zName > 0 && r.z > 0 && std::fabs(r.z - zName) > 0.002) score += 100.0;
                    if (dName > 0 && r.d > 0 && std::fabs(r.d / dName - 1.0) > 0.02) score += 100.0;
                    if (score < best) { best = score; bi = static_cast<int>(i); }
                }
            }
        return bi;
    }

    int fixNearbyDistances(const std::vector<Body>& bodies) {
        if (recs_.empty()) return 0;
        constexpr double kZMax = 0.005, kCos = 0.99999847691;      // cos(0,1°)
        // sous z = 0,001 (cz < 300 km/s), z ne dit rien de la distance (vitesses propres et chute vers le Groupe local)
        std::vector<std::pair<Vec3, double>> cf4;
        for (const Body& b : bodies)
            if (b.kind == Kind::Galaxy && b.natureText.find("Cosmicflows-4") != std::string::npos) {
                const double n = std::sqrt(dot(b.fixedPos, b.fixedPos));
                if (n > 0) cf4.push_back({{b.fixedPos.x / n, b.fixedPos.y / n, b.fixedPos.z / n}, n});
            }
        int fixed = 0;
        for (uint32_t i = 0; i < count; ++i) {
            Rec& r = recs_[i];
            if (r.d > 0 || !(r.z < kZMax)) continue;
            double best = kCos, d = 0;
            for (const auto& [u, n] : cf4) {
                const double c = u.x * r.ux + u.y * r.uy + u.z * r.uz;
                if (c > best) { best = c; d = n; }
            }
            if (d > 0) {
                r.d = static_cast<float>(d);
                ++fixed;
            } else if (r.z < kZInconnue) {      // ni distance mesurée ni z exploitable : distance inconnue, non dessinée
                if (hidden_.empty()) hidden_.assign(count, 0);
                hidden_[i] = 1;
            }
        }
        // Plus loin (z ≥ 0,005) : seulement LA forme de la galaxie nommée qui a reçu la distance mesurée de la même galaxie, sous
        // le même nom (simulation.h, loadBodies : M77, NGC 1646…), choisie comme pour son nom (bestRec) : une petite galaxie
        // de fond dans la même direction garde sa propre distance.
        const Grid grid = makeGrid();
        for (const Body& b : bodies) {
            if (b.kind != Kind::Galaxy || b.merged || b.natureText.find("SGA-2020") == std::string::npos || b.natureText.find("Cosmicflows-4") == std::string::npos) continue;
            const double n = std::sqrt(dot(b.fixedPos, b.fixedPos));
            if (n <= 0) continue;
            const int k = bestRec(grid, b.fixedPos.x / n, b.fixedPos.y / n, b.fixedPos.z / n, zOfText(b.natureText), 0.0);
            if (k < 0 || recs_[static_cast<size_t>(k)].d > 0) continue;
            recs_[static_cast<size_t>(k)].d = static_cast<float>(n);
            ++fixed;
        }
        if (fixed) version_ = ~0ull;
        return fixed;
    }

    // Le nom d'une galaxie de forme (galaxies_formes_noms.tsv) est posé exactement au centre de sa forme : sa place
    // d'aujourd'hui devient celle de la forme (même direction, même distance que le dessin). Avant, le nom et la caméra
    // visaient un point décalé d'environ un tiers du rayon (M77 : ~20 000 al à 55 Mal ; Marc, 20/11/2026). Rend le nombre
    // de noms posés.
    int snapNames(std::vector<Body>& bodies, const GalaxyRenderer& cat) const {
        if (!ready) return 0;
        return snapNamesWith(bodies, [&](float z) { return cat.distanceLy(z); });
    }
    // distanceOfZ : distance (al) d'un décalage vers le rouge, comme la table de l'appli.
    template <class DistanceOfZ>
    int snapNamesWith(std::vector<Body>& bodies, DistanceOfZ&& distanceOfZ) const {
        if (recs_.empty()) return 0;
        const Grid grid = makeGrid();
        int snapped = 0;
        constexpr double kCos15Arcsec = 0.99999999735587;      // cos(15") pour raccrochage CF4 / galaxies_noms.tsv
        for (Body& b : bodies) {
            if (b.kind != Kind::Galaxy || b.merged || b.structure || b.cluster || b.nebula || b.dwarfModel >= 0) continue;
            if (b.name == "Centre de la Voie lactée") continue;
            const double n = std::sqrt(dot(b.fixedPos, b.fixedPos));
            if (n <= 0) continue;
            const bool isSga = b.natureText.find("SGA-2020") != std::string::npos;
            const bool measured = b.natureText.find("Cosmicflows-4") != std::string::npos;
            const double ux = b.fixedPos.x / n, uy = b.fixedPos.y / n, uz = b.fixedPos.z / n;
            const int bi = bestRec(grid, ux, uy, uz, zOfText(b.natureText), measured ? n : 0.0);
            if (bi < 0) continue;
            const Rec& r = recs_[static_cast<size_t>(bi)];
            const double d = r.d > 0 ? r.d : distanceOfZ(r.z);
            if (!(d > 0)) continue;
            if (!isSga) {
                // Galaxies CF4 / galaxies_noms.tsv : exiger < 15" d'écart angulaire et distance cohérente (±35 %)
                const double nu = std::sqrt(double(r.ux) * r.ux + double(r.uy) * r.uy + double(r.uz) * r.uz);
                if (nu <= 0.0 || (ux * r.ux + uy * r.uy + uz * r.uz) / nu < kCos15Arcsec) continue;
                if (std::fabs(d - n) / std::max(n, 1.0) > 0.35) continue;
            }
            b.fixedPos = {r.ux * d, r.uy * d, r.uz * d};
            // rayon de la forme dessinée (diamètre mesuré en minutes d'arc × distance, comme prepare) : la galaxie se clique sur
            // toute sa forme, pas seulement en son centre (inventaire du 20/11/2026)
            b.drawnRadiusLy = 0.5 * r.diam * 2.9088821e-4 * d;
            ++snapped;
        }
        return snapped;
    }

    void draw(VkCommandBuffer cmd, const Camera& cam, uint32_t width, uint32_t height, float exposure, double years = 0.0) {
        if (!ready) return;
        Push p{};
        const auto m = cam.viewProj();
        std::memcpy(p.viewProj, m.data(), sizeof(p.viewProj));
        p.par[0] = exposure;
        p.par[1] = static_cast<float>(height);
        p.par[2] = static_cast<float>(pxPerRad_);
        for (int k = 0; k < 4; ++k) p.par2[k] = ageing[k];
        p.par3[0] = static_cast<float>(years * 1.0e-9);      // timeGa : rotation différentielle et supernovas extragalactiques
        const VkViewport vp{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        const VkRect2D sc{{0, 0}, {width, height}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_[ring_], 0, nullptr);
        p.par[3] = 0.0f;      // points (count + 1 inclut le slot focus dynamique, masqué si P.w == 0)
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(p), &p);
        vkCmdDraw(cmd, count + 1, 1, 0, 0);
        if (shown) {      // particules
            p.par[3] = 1.0f;
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(p), &p);
            vkCmdDrawIndirect(cmd, ind_[ring_].buf, 0, shown, sizeof(VkDrawIndirectCommand));
        }
    }

    void release(const Gpu& g) {
        if (!ready) return;
        for (int r = 0; r < kRing; ++r) {
            vkUnmapMemory(g.dev, pos_[r].mem); destroy(g, pos_[r]);
            vkUnmapMemory(g.dev, np_[r].mem); destroy(g, np_[r]);
            vkUnmapMemory(g.dev, ind_[r].mem); destroy(g, ind_[r]);
        }
        destroy(g, recBuf_);
        vkDestroyPipeline(g.dev, pipeline_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyDescriptorPool(g.dev, pool_, nullptr);
        vkDestroyDescriptorSetLayout(g.dev, setLayout_, nullptr);
        vkDestroyShaderModule(g.dev, vs_, nullptr);
        vkDestroyShaderModule(g.dev, fs_, nullptr);
        ready = false;
    }

private:
    static constexpr int kRing = 3;
    static constexpr uint32_t kMaxShown = 20000;
    static constexpr uint64_t kMaxParticles = 12000000;      // particules par image, toutes galaxies (jusqu'à 1M sur la galaxie zoomée)
    struct W { double x, y, z, d, d0; };
    struct Cand { uint32_t i, n; float px; };
    struct Push { float viewProj[16]; float par[4]; float par2[4]; float par3[4]; };

    void createPipeline(const Gpu& g, VkFormat fmt) {
        VkDescriptorSetLayoutBinding binds[3];
        for (uint32_t i = 0; i < 3; ++i) binds[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 3;
        dl.pBindings = binds;
        check(vkCreateDescriptorSetLayout(g.dev, &dl, nullptr, &setLayout_), "agencement des galaxies de forme");
        const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * kRing};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = kRing;
        dp.poolSizeCount = 1;
        dp.pPoolSizes = &ps;
        check(vkCreateDescriptorPool(g.dev, &dp, nullptr, &pool_), "réserve des galaxies de forme");
        for (int r = 0; r < kRing; ++r) {
            VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            da.descriptorPool = pool_;
            da.descriptorSetCount = 1;
            da.pSetLayouts = &setLayout_;
            check(vkAllocateDescriptorSets(g.dev, &da, &set_[r]), "jeu des galaxies de forme");
            const VkDescriptorBufferInfo infos[3] = {{recBuf_.buf, 0, VK_WHOLE_SIZE}, {pos_[r].buf, 0, VK_WHOLE_SIZE}, {np_[r].buf, 0, VK_WHOLE_SIZE}};
            VkWriteDescriptorSet w[3];
            for (uint32_t i = 0; i < 3; ++i) {
                w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w[i].dstSet = set_[r];
                w[i].dstBinding = i;
                w[i].descriptorCount = 1;
                w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                w[i].pBufferInfo = &infos[i];
            }
            vkUpdateDescriptorSets(g.dev, 3, w, 0, nullptr);
        }
        const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1;
        li.pSetLayouts = &setLayout_;
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "agencement des galaxies de forme");
        vs_ = shader(g, "galaxie_formes.vert.spv");
        fs_ = shader(g, "etoiles.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs_;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs_;
        stages[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2;
        ds.pDynamicStates = dyn;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState att{};
        att.blendEnable = VK_TRUE;
        att.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        att.colorBlendOp = VK_BLEND_OP_ADD;
        att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        att.alphaBlendOp = VK_BLEND_OP_ADD;
        att.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = 1;
        cb.pAttachments = &att;
        VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rci.colorAttachmentCount = 1;
        rci.pColorAttachmentFormats = &fmt;
        VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rci};
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vin;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vps;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &ds;
        pci.layout = layout_;
        check(vkCreateGraphicsPipelines(g.dev, VK_NULL_HANDLE, 1, &pci, nullptr, &pipeline_), "dessin des galaxies de forme");
    }

    std::vector<Rec> recs_;
    std::vector<W> world_;
    struct ShapeTranche {
        std::vector<Cand> cand;
        double wMax = 0, wSum = 0, logSum = 0;
        int nearIdx = -1;
        double nearDist = 1e300;
        Vec3 nearPos{0, 0, 0};
        bool hasNearFocus = false;
    };
    bool focusActive_ = false;
    bool focusDirty_ = false;
    Vec3 focusWorldPos_{0, 0, 0};
    double focusD0Ly_ = 0.0;
    Rec focusRec_{};
    std::vector<ShapeTranche> tranches_;
    std::vector<GalaxyRenderer::ZPlace> zPlaces_;      // place dans la table des distances (calculée une fois)
    uint64_t version_ = ~0ull;
    double pxPerRad_ = 1;
    int ring_ = 0;
    Buffer recBuf_, pos_[kRing], np_[kRing], ind_[kRing];
    std::vector<char> hidden_;      // galaxies de distance inconnue (fixNearbyDistances), non dessinées
    void* posMap_[kRing] = {};
    void* npMap_[kRing] = {};
    void* indMap_[kRing] = {};
    VkDescriptorSetLayout setLayout_{};
    VkDescriptorPool pool_{};
    VkDescriptorSet set_[kRing]{};
    VkPipelineLayout layout_{};
    VkPipeline pipeline_{};
    VkShaderModule vs_{}, fs_{};
};

}  // namespace univers