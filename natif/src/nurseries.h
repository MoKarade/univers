// Appli PC « Univers » : nurseries stellaires actives (naissance d'étoiles dans les 94 nuages moléculaires
// mesurés de Zucker et al. 2020 + complexes géants des bras spiraux).
//
// Cycle physique d'un jeune amas stellaire (~8 Ma, modèle calibré sur SFR ≈ 1,8 M☉/an, Licquia & Newman 2015) :
//   - 0 -> 0,5 Ma : protoétoiles enfouies dans les cœurs denses (Classes 0/I, Evans et al. 2009), teinte rouge-ambre chaude.
//   - 0,5 -> 3,0 Ma : allumage de jeunes étoiles O/B très brillantes (15 000–35 000 K, CIE linéaire) entourées d'une
//                     bulle/cavité HII rose Halpha en expansion (sphère de Strömgren, Spitzer 1978 : R ∝ t^(4/7)).
//   - 3,0 -> 8,0 Ma : dispersion du gaz résiduel et écartement progressif des jeunes étoiles (2–5 km/s) formant un amas ouvert.
//
// Partage les shaders supernovas.vert / supernovas.frag (kind = 2 : étoile jeune, kind = 3 : bulle HII).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "supernovas_galaxie.h"

#ifndef UNIVERS_SANS_VULKAN
#include "nebuleuses.h"
#include "orbite_galactique.h"
#endif

namespace univers {

#ifdef UNIVERS_SANS_VULKAN
struct CloudSite {
    Vec3 pos;
    float radiusLy = 0.0f;
};
#endif

enum class NurseryPhase : uint8_t {
    Protostar = 0,   // 0 -> 0,5 Ma : protoétoiles enfouies
    OBIgnited = 1,   // 0,5 -> 3,0 Ma : jeunes étoiles O/B + bulle HII Strömgren
    Dispersing = 2,  // 3,0 -> 8,0 Ma : dispersion du gaz et amas ouvert en expansion
};

struct NurserySite {
    Vec3 posLy{0.0, 0.0, 0.0};
    double galRKpc = 0.0;          // coordonnées galactocentriques à t = 0 (pour les 24 complexes des bras)
    double galTheta0 = 0.0;
    double galZKpc = 0.0;
    float radiusLy = 10.0f;
    uint32_t seed = 0;
    double phaseOffsetMyr = 0.0;   // décalage initial dans [0, 8 Ma) : aucune synchronisation globale
    uint8_t starsPerCluster = 14;
    bool measuredCloud = false;
};

struct NurseryParticle {
    Vec3 posLy{0.0, 0.0, 0.0};
    float radiusLy = 0.0f;       // > 0 pour bulle HII (kind 3)
    float absMagOrAlpha = 0.0f;  // M_V pour kind 2, intensité 0..1 pour kind 3
    float teffOrPhase = 0.0f;    // Teff (K) pour kind 2, fraction de phase HII 0..1 pour kind 3
    uint8_t kind = 2;            // 2 = protoétoile / jeune étoile O-B, 3 = bulle HII Strömgren
    NurseryPhase phase = NurseryPhase::Protostar;
    uint32_t seed = 0;
};

class NurseryModel {
public:
    static constexpr double kCycleMyr = 8.0;            // durée de vie d'un cycle de formation d'amas (8 Ma)
    static constexpr double kProtoEndMyr = 0.5;         // fin phase enfouie (Evans et al. 2009)
    static constexpr double kOBEndMyr = 3.0;            // fin phase HII compacte -> dispersion
    static constexpr double kKmsToLyPerMyr = 1.0e6 / 299792.458;  // 1 km/s = 3,3356 al/Ma

    std::vector<NurserySite> sites;

    static NurseryPhase phaseAt(double ageMyr) {
        if (ageMyr < kProtoEndMyr) return NurseryPhase::Protostar;
        if (ageMyr < kOBEndMyr) return NurseryPhase::OBIgnited;
        return NurseryPhase::Dispersing;
    }

    // Initialise les nurseries depuis les nuages moléculaires mesurés (Zucker et al. 2020) + 24 complexes géants des bras spiraux.
    void init(const std::vector<CloudSite>& measuredClouds) {
        sites.clear();
        uint64_t rng = sn_detail::splitmix64(0x4E55525345525931ull);

        // 1) Les nuages moléculaires mesurés (Orion, Carène, Aigle, Taureau, Persée, etc.)
        for (size_t i = 0; i < measuredClouds.size(); ++i) {
            const CloudSite& c = measuredClouds[i];
            const float rad = std::clamp(c.radiusLy, 2.5f, 180.0f);
            NurserySite s;
            s.posLy = c.pos;
            s.radiusLy = rad;
            s.seed = static_cast<uint32_t>(sn_detail::splitmix64(rng ^ static_cast<uint64_t>(i) * 0x517cc1b727220a95ull));
            s.phaseOffsetMyr = sn_detail::rand01(rng) * kCycleMyr;
            s.starsPerCluster = static_cast<uint8_t>(std::clamp(10.0 + rad * 0.25, 10.0, 26.0));
            s.measuredCloud = true;
            sites.push_back(s);
        }

        // 2) 24 complexes moléculaires géants dans les bras spiraux de Reid et al. 2019 (échelle galactique)
        for (int i = 0; i < 24; ++i) {
            const sn_detail::SpiralArmRef& arm = sn_detail::kArms[i % 5];
            const double betaDeg = -60.0 + sn_detail::rand01(rng) * 260.0;
            const double dBetaRad = (betaDeg - arm.betaKinkDeg) * sn_detail::kPi / 180.0;
            const double tanP = std::tan(arm.pitchDeg * sn_detail::kPi / 180.0);
            const double rKpc = std::clamp(arm.rKinkKpc * std::exp(-dBetaRad * tanP) + sn_detail::randNormal(rng) * arm.widthKpc, 2.5, 12.5);
            const double theta = (180.0 - betaDeg) * sn_detail::kPi / 180.0;
            const double gzKpc = sn_detail::randNormal(rng) * 0.05;
            NurserySite s;
            s.galRKpc = rKpc;
            s.galTheta0 = theta;
            s.galZKpc = gzKpc;
            s.posLy = sn_detail::galToEclHelioLy(rKpc * std::cos(theta), rKpc * std::sin(theta), gzKpc);
            s.radiusLy = static_cast<float>(35.0 + sn_detail::rand01(rng) * 75.0);
            s.seed = static_cast<uint32_t>(sn_detail::splitmix64(rng));
            s.phaseOffsetMyr = sn_detail::rand01(rng) * kCycleMyr;
            s.starsPerCluster = 18;
            s.measuredCloud = false;
            sites.push_back(s);
        }
    }

    // Position héliocentrique (al, écliptique J2000) d'un site à `years` : les 24 complexes des bras tournent
    // autour du centre galactique (et suivent le décalage du Soleil en repère simulateur).
    static Vec3 sitePositionAt(const NurserySite& s, double years, const Vec3& decSun) {
        if (s.measuredCloud || !(s.galRKpc > 0.0)) return s.posLy;
        if (std::fabs(years) < 1e-3) return s.posLy;
        const double tGa = years * 1.0e-9;
        const double omega = (sn_detail::kV0Kms / std::max(s.galRKpc, 1.5)) * sn_detail::kKmsKpcToRadGa;
        const double phi = s.galTheta0 - omega * tGa;
        const Vec3 base = sn_detail::galToEclHelioLy(s.galRKpc * std::cos(phi), s.galRKpc * std::sin(phi), s.galZKpc);
        return {base.x + decSun.x, base.y + decSun.y, base.z + decSun.z};
    }

    // Décalage héliocentrique du centre galactique à `years` (identique à orbite::decalageSoleil).
    static Vec3 sunShiftAt(double years) {
        if (std::fabs(years) < 1e-3) return {0.0, 0.0, 0.0};
#ifndef UNIVERS_SANS_VULKAN
        return orbite::decalageSoleil(years);
#else
        const double tGa = years * 1.0e-9;
        const double omegaSun = (sn_detail::kV0Kms / sn_detail::kR0Kpc) * sn_detail::kKmsKpcToRadGa;
        const double phiSun = sn_detail::kPi - omegaSun * tGa;
        // Soleil(t) - Soleil(0) = (R0 cos(phiSun) + R0, R0 sin(phiSun), 0) -> opposé pour le centre galactique
        const double dx = -(sn_detail::kR0Kpc * std::cos(phiSun) + sn_detail::kR0Kpc);
        const double dy = -(sn_detail::kR0Kpc * std::sin(phiSun));
        return {
            (sn_detail::kGal2Ecl[0][0] * dx + sn_detail::kGal2Ecl[0][1] * dy) * sn_detail::kKpcToLy,
            (sn_detail::kGal2Ecl[1][0] * dx + sn_detail::kGal2Ecl[1][1] * dy) * sn_detail::kKpcToLy,
            (sn_detail::kGal2Ecl[2][0] * dx + sn_detail::kGal2Ecl[2][1] * dy) * sn_detail::kKpcToLy,
        };
#endif
    }

    // Évalue l'état de toutes les nurseries (protoétoiles, étoiles O/B, bulles HII) à la date `years`.
    // starburstFactor (>= 1) augmente la brillance/activité durant la rencontre VL–M31.
    void sampleAt(double years, std::vector<NurseryParticle>& out, double starburstFactor = 1.0, size_t maxParticles = 4096) const {
        out.clear();
        const double tMyr = years * 1.0e-6;
        const double boostMag = starburstFactor > 1.0 ? -2.5 * std::log10(std::clamp(starburstFactor, 1.0, 6.0)) : 0.0;
        const Vec3 decSun = sunShiftAt(years);

        for (size_t idx = 0; idx < sites.size(); ++idx) {
            const NurserySite& s = sites[idx];
            const Vec3 sitePos = sitePositionAt(s, years, decSun);
            // Numéro de génération et âge dans le cycle [0, 8 Ma)
            const double shifted = tMyr + s.phaseOffsetMyr;
            const int64_t gen = static_cast<int64_t>(std::floor(shifted / kCycleMyr));
            const double ageMyr = shifted - static_cast<double>(gen) * kCycleMyr;
            const NurseryPhase ph = phaseAt(ageMyr);

            uint64_t rng = sn_detail::splitmix64(
                static_cast<uint64_t>(s.seed) ^ (static_cast<uint64_t>(gen) * 0x9e3779b97f4a7c15ull));

            // 1) Bulle / cavité HII (sphère de Strömgren) active de 0,45 Ma à 7,2 Ma (rayon borné <= 18 al : aucune grosse tache vue de loin)
            if (ageMyr >= 0.45 && ageMyr <= 7.2 && out.size() < maxParticles) {
                const double tHii = ageMyr - 0.45;
                // Loi de Spitzer (1978) : R(t) ∝ (1 + t / t_0)^(4/7), plafonnée à 18 al
                const double rBase = std::clamp(static_cast<double>(s.radiusLy) * 0.15, 1.0, 12.0);
                const double rHii = std::min(rBase * std::pow(1.0 + tHii / 0.35, 4.0 / 7.0), 18.0);
                double alpha = 0.0;
                if (ageMyr < kOBEndMyr) {
                    // Montée rapide à l'allumage des O/B puis plateau lumineux
                    alpha = std::clamp((ageMyr - 0.45) / 0.35, 0.0, 1.0);
                } else {
                    // Dispersion progressive du gaz ionisé entre 3 et 7,2 Ma
                    alpha = std::clamp(1.0 - (ageMyr - kOBEndMyr) / 4.2, 0.0, 1.0);
                }
                if (alpha > 0.02) {
                    NurseryParticle hii;
                    hii.posLy = sitePos;
                    hii.radiusLy = static_cast<float>(rHii);
                    hii.absMagOrAlpha = static_cast<float>(alpha * std::min(starburstFactor, 2.0));
                    hii.teffOrPhase = static_cast<float>(std::clamp((ageMyr - 0.45) / 6.75, 0.0, 1.0));
                    hii.kind = 3;
                    hii.phase = ph;
                    hii.seed = s.seed ^ static_cast<uint32_t>(gen);
                    out.push_back(hii);
                }
            }

            // 2) Étoiles naissantes de l'amas (protoétoiles -> étoiles O/B -> dispersion en amas ouvert)
            const double coreR = std::max(static_cast<double>(s.radiusLy) * 0.32, 0.8);
            for (uint8_t k = 0; k < s.starsPerCluster; ++k) {
                if (out.size() >= maxParticles) return;
                const double ux = sn_detail::randNormal(rng);
                const double uy = sn_detail::randNormal(rng);
                const double uz = sn_detail::randNormal(rng);
                const double vx = sn_detail::randNormal(rng);
                const double vy = sn_detail::randNormal(rng);
                const double vz = sn_detail::randNormal(rng);
                const double uMass = sn_detail::rand01(rng);
                const uint32_t starSeed = static_cast<uint32_t>(sn_detail::splitmix64(rng));

                // Vitesse de dispersion typique d'un amas ouvert (2 à 5 km/s)
                const double vNorm = std::max(std::sqrt(vx * vx + vy * vy + vz * vz), 1e-6);
                const double vDispKms = 2.0 + 3.0 * uMass;
                const double dispMyr = std::max(0.0, ageMyr - kOBEndMyr);
                const double driftLy = vDispKms * kKmsToLyPerMyr * dispMyr;

                const Vec3 pos{
                    sitePos.x + ux * coreR * 0.45 + (vx / vNorm) * driftLy,
                    sitePos.y + uy * coreR * 0.45 + (vy / vNorm) * driftLy,
                    sitePos.z + uz * coreR * 0.45 + (vz / vNorm) * driftLy,
                };

                double teff = 3000.0;
                double mv = 3.5;
                if (ph == NurseryPhase::Protostar) {
                    // 0 -> 0,5 Ma : protoétoiles enfouies rouge-ambre (2 200 -> 3 600 K)
                    const double f = std::clamp(ageMyr / kProtoEndMyr, 0.0, 1.0);
                    teff = 2200.0 + 1400.0 * f + 300.0 * uMass;
                    mv = 3.2 - 2.4 * f - 1.5 * uMass + boostMag;
                } else if (ph == NurseryPhase::OBIgnited) {
                    // 0,5 -> 3,0 Ma : allumage d'étoiles O/B bleues-blanches (15 000–35 000 K)
                    const double f = std::clamp((ageMyr - kProtoEndMyr) / 0.4, 0.0, 1.0);
                    const double tOb = 15000.0 + 20000.0 * std::pow(uMass, 1.4);
                    teff = 3500.0 + (tOb - 3500.0) * f;
                    mv = -1.2 - 3.8 * std::pow(uMass, 1.6) + (1.0 - f) * 2.5 + boostMag;
                } else {
                    // 3,0 -> 8,0 Ma : les plus massives s'éteignent, les étoiles B/A se dispersent
                    const double f = std::clamp((ageMyr - kOBEndMyr) / (kCycleMyr - kOBEndMyr), 0.0, 1.0);
                    const double tOb = 12000.0 + 18000.0 * std::pow(uMass, 1.4) * (1.0 - 0.55 * f);
                    teff = std::max(6500.0, tOb);
                    mv = -0.8 - 2.6 * std::pow(uMass, 1.5) + 2.2 * f + boostMag;
                }

                NurseryParticle pt;
                pt.posLy = pos;
                pt.radiusLy = 0.0f;
                pt.absMagOrAlpha = static_cast<float>(mv);
                pt.teffOrPhase = static_cast<float>(teff);
                pt.kind = 2;
                pt.phase = ph;
                pt.seed = starSeed;
                out.push_back(pt);
            }
        }
    }
};

#ifndef UNIVERS_SANS_VULKAN

class NurseryRenderer {
public:
    static constexpr uint32_t kMaxVerts = 4096;
    bool ready = false;
    uint32_t activeCount = 0;
    NurseryModel model;

    bool create(const Gpu& g, const std::vector<CloudSite>& measuredClouds, VkFormat hdrFormat) {
        model.init(measuredClouds);
        for (int r = 0; r < kRing; ++r) {
            vb_[r] = createBuffer(g, static_cast<VkDeviceSize>(kMaxVerts) * sizeof(SupernovaGpuVertex),
                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, vb_[r].mem, 0, VK_WHOLE_SIZE, 0, &mapped_[r]), "nurseries : tampon");
        }
        const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "nurseries : agencement");

        vs_ = shader(g, "supernovas.vert.spv");
        fs_ = shader(g, "supernovas.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2] = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
        };
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;   stages[0].module = vs_; stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; stages[1].module = fs_; stages[1].pName = "main";

        const VkVertexInputBindingDescription bind{0, sizeof(SupernovaGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attrs[2] = {
            {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
            {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        };
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vin.vertexBindingDescriptionCount = 1; vin.pVertexBindingDescriptions = &bind;
        vin.vertexAttributeDescriptionCount = 2; vin.pVertexAttributeDescriptions = attrs;

        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        VkPipelineViewportStateCreateInfo vps{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vps.viewportCount = 1; vps.scissorCount = 1;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        ds.dynamicStateCount = 2; ds.pDynamicStates = dyn;

        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.0f;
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
        cb.attachmentCount = 1; cb.pAttachments = &att;

        VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rci.colorAttachmentCount = 1; rci.pColorAttachmentFormats = &hdrFormat;
        VkGraphicsPipelineCreateInfo pci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &rci};
        pci.stageCount = 2; pci.pStages = stages;
        pci.pVertexInputState = &vin; pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vps; pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms; pci.pColorBlendState = &cb;
        pci.pDynamicState = &ds; pci.layout = layout_;
        check(vkCreateGraphicsPipelines(g.dev, VK_NULL_HANDLE, 1, &pci, nullptr, &pipeline_), "nurseries : pipeline");
        ready = true;
        return true;
    }

    void update(double years, double starburstFactor = 1.0) {
        if (!ready) return;
        if (hasLast_ && std::fabs(years - lastYears_) < 50.0 && std::fabs(starburstFactor - lastBoost_) < 0.05) return;
        ring_ = (ring_ + 1) % kRing;
        model.sampleAt(years, particles_, starburstFactor, kMaxVerts);
        auto* dst = static_cast<SupernovaGpuVertex*>(mapped_[ring_]);
        uint32_t n = 0;
        for (const NurseryParticle& pt : particles_) {
            if (n >= kMaxVerts) break;
            dst[n++] = {
                static_cast<float>(pt.posLy.x),
                static_cast<float>(pt.posLy.y),
                static_cast<float>(pt.posLy.z),
                pt.radiusLy,
                pt.absMagOrAlpha,
                pt.teffOrPhase,
                static_cast<float>(pt.kind),
                static_cast<float>(pt.seed & 0xFFFFu),
            };
        }
        activeCount = n;
        lastYears_ = years;
        lastBoost_ = starburstFactor;
        hasLast_ = true;
    }

    void draw(VkCommandBuffer cmd, const Camera& cam, uint32_t width, uint32_t height, float exposure, float fade = 1.0f) const {
        if (!ready || activeCount == 0 || exposure <= 0.0f || fade <= 0.002f) return;
        const VkViewport vp{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        const VkRect2D sc{{0, 0}, {width, height}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        Push pc{};
        const auto m = cam.viewProj();
        std::memcpy(pc.viewProj, m.data(), sizeof(pc.viewProj));
        pc.cam[0] = static_cast<float>(cam.pos.x);
        pc.cam[1] = static_cast<float>(cam.pos.y);
        pc.cam[2] = static_cast<float>(cam.pos.z);
        pc.cam[3] = fade;
        // Fondu de distance des bulles HII (kind == 3) : 1 près (< 3 000 al) -> 0 au-delà de 8 000 al
        // afin d'éviter toute tache rose à l'échelle de la Voie lactée (25 000–250 000 al).
        double minDistHii2 = 1.0e30;
        for (const NurseryParticle& pt : particles_) {
            if (pt.kind != 3) continue;
            const double dx = pt.posLy.x - cam.pos.x;
            const double dy = pt.posLy.y - cam.pos.y;
            const double dz = pt.posLy.z - cam.pos.z;
            minDistHii2 = std::min(minDistHii2, dx * dx + dy * dy + dz * dz);
        }
        const double minDistHii = std::sqrt(minDistHii2);
        const double uHii = std::clamp((minDistHii - 3000.0) / (8000.0 - 3000.0), 0.0, 1.0);
        const float hiiFade = static_cast<float>(1.0 - uHii * uHii * (3.0 - 2.0 * uHii));

        pc.par[0] = exposure;
        pc.par[1] = static_cast<float>(height);
        pc.par[2] = static_cast<float>(height / (2.0 * cam.tanHalf));
        pc.par[3] = hiiFade;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
        const VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb_[ring_].buf, &off);
        vkCmdDraw(cmd, activeCount, 1, 0, 0);
    }

    void release(const Gpu& g) {
        if (!ready) return;
        for (int r = 0; r < kRing; ++r) {
            vkUnmapMemory(g.dev, vb_[r].mem);
            destroy(g, vb_[r]);
        }
        vkDestroyPipeline(g.dev, pipeline_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyShaderModule(g.dev, vs_, nullptr);
        vkDestroyShaderModule(g.dev, fs_, nullptr);
        ready = false;
    }

private:
    static constexpr int kRing = 3;
    struct Push { float viewProj[16]; float cam[4]; float par[4]; };
    Buffer vb_[kRing];
    void* mapped_[kRing] = {};
    int ring_ = 0;
    double lastYears_ = 0.0, lastBoost_ = 1.0;
    bool hasLast_ = false;
    std::vector<NurseryParticle> particles_;
    VkPipelineLayout layout_{};
    VkPipeline pipeline_{};
    VkShaderModule vs_{}, fs_{};
};

#endif  // UNIVERS_SANS_VULKAN

}  // namespace univers
