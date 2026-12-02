// Appli PC « Univers » : la lumière déviée par la gravité (relativité générale, Schwarzschild et Kerr), appliquée à toute
// l'image des étoiles, galaxies et astéroïdes, avant le dessin des planètes et du Soleil (qui sont les masses elles-mêmes).
//
// Masses prises en compte (choix validé par Marc le 13/11/2026 : seulement ce qui se voit) :
//   - le Soleil, Jupiter et Saturne : champ faible, angle exact pour une source à l'infini (Klioner 2003 / Gaia).
//   - des trous noirs à masse et distance mesurées :
//       * métrique de Schwarzschild exacte (a* = 0) dès que le spin n'est pas contraint ;
//       * métrique de Kerr (contour critique asymétrique de Bardeen 1973, frame dragging, anneau de photons et disque
//         relativiste Doppler-beamé EHT sous 100 r_s) pour les trous noirs documentés (M87*, Sgr A*, Cygnus X-1) ;
//       * test de profondeur optionnel (les astres devant la lentille ne sont pas déviés) ;
//       * repli ciel complet sans couture (direction monde écliptique J2000) : aucun bord noir sur l'anneau d'Einstein.
#pragma once
#include "commun.h"
#include "rendu_fenetre.h"
#include "deviation.h"
#include "parallele.h"
#include <cstring>
#include <string>
#include <vector>

namespace univers {

constexpr int kMaxLenses = 6;
constexpr int kTable = 2048;                             // déviations radiales par table de trou noir
constexpr int kKerrTable = 256;                          // contour critique exact b_c(psi) de Bardeen 1973 sur [0, pi]
constexpr int kHoleStride = kTable + kKerrTable;         // pas par trou noir dans le tampon SSBO Tables
constexpr int kMaxHoles = 2;                             // tables de trous noirs actives à la fois
constexpr int kTotalTableFloats = kMaxHoles * kHoleStride;

struct LensMass {
    Vec3 pos;            // al
    double massSun;
    double radiusLy;     // rayon du corps (0 : trou noir)
    bool hole;
    int body;
    std::string name;
    bool active = true;
    // Paramètres de Kerr optionnels (rétrocompatibles avec l'initialisation par agrégat de fenetre.cpp) :
    // spin < 0 : résolu automatiquement depuis knownKerrParams(name) (EHT 2019/2022/2024 ; sinon a* = 0 Schwarzschild).
    double spin = -1.0;
    double incRad = 0.5 * kPi;
    double paRad = 0.0;
};

// Pipeline d'un triangle plein écran (ecran.vert) vers une image du format donné, sans mélange.
inline VkPipeline fullScreenPipeline(const Gpu& g, VkPipelineLayout layout, VkShaderModule vs, VkShaderModule fs, VkFormat format) {
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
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
    att.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &att;
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = 1;
    rci.pColorAttachmentFormats = &format;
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
    pci.layout = layout;
    VkPipeline p{};
    check(vkCreateGraphicsPipelines(g.dev, VK_NULL_HANDLE, 1, &pci, nullptr, &p), "pipeline plein écran");
    return p;
}

class LensPass {
public:
    bool ready = false;
    int activeCount = 0;          // masses appliquées à la dernière image
    std::string activeNames;      // pour l'écran
    std::vector<LensMass> masses;

    void create(const Gpu& g, VkExtent2D extent) {
        target.create(g, HdrTarget::kFormat, extent, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);

        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;      // une étoile reste un point : pas de mélange de pixels
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(g.dev, &sci, nullptr, &sampler_), "lentille : échantillonneur");

        // Profondeur / premier plan : filtrage NEAREST obligatoire pour compatibilité R32_SFLOAT sans interpolation.
        check(vkCreateSampler(g.dev, &sci, nullptr, &depthSampler_), "lentille : échantillonneur profondeur");

        // Repli ciel complet équirectangulaire : bouclage sans couture en longitude (U = REPEAT), bord en latitude (V = CLAMP).
        VkSamplerCreateInfo skySci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        skySci.magFilter = skySci.minFilter = VK_FILTER_LINEAR;
        skySci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        skySci.addressModeV = skySci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(g.dev, &skySci, nullptr, &skySampler_), "lentille : échantillonneur ciel complet");

        // Textures neutres 1x1 garantissant que les descripteurs 3 et 4 sont toujours valides sous --validation / --validation-gpu.
        const float zeroDepth = 0.0f;
        dummyDepth_ = createTex2D(g, VK_FORMAT_R32_SFLOAT, 1, 1, &zeroDepth, sizeof(zeroDepth));
        const uint16_t zeroSky[4] = {0, 0, 0, 0};
        defaultSky_ = createTex2D(g, VK_FORMAT_R16G16B16A16_SFLOAT, 1, 1, zeroSky, sizeof(zeroSky));
        depthView_ = dummyDepth_.view;
        skyView_ = defaultSky_.view;

        for (int i = 0; i < kRing; ++i) {
            tables_[i] = createBuffer(g, sizeof(float) * kTotalTableFloats, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, tables_[i].mem, 0, VK_WHOLE_SIZE, 0, &mapped_[i]), "lentille : tables");
            std::memset(mapped_[i], 0, sizeof(float) * kTotalTableFloats);

            ubos_[i] = createBuffer(g, sizeof(LensUbo), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, ubos_[i].mem, 0, VK_WHOLE_SIZE, 0, &mappedUbo_[i]), "lentille : constantes Kerr");
            std::memset(mappedUbo_[i], 0, sizeof(LensUbo));
        }

        const VkDescriptorSetLayoutBinding binds[5] = {
            {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        };
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 5;
        dl.pBindings = binds;
        check(vkCreateDescriptorSetLayout(g.dev, &dl, nullptr, &setLayout_), "lentille : agencement");

        const VkDescriptorPoolSize ps[3] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * kRing},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kRing},
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kRing},
        };
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = kRing;
        dp.poolSizeCount = 3;
        dp.pPoolSizes = ps;
        check(vkCreateDescriptorPool(g.dev, &dp, nullptr, &pool_), "lentille : réserve");

        for (int i = 0; i < kRing; ++i) {
            VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            da.descriptorPool = pool_;
            da.descriptorSetCount = 1;
            da.pSetLayouts = &setLayout_;
            check(vkAllocateDescriptorSets(g.dev, &da, &sets_[i]), "lentille : jeu");
        }

        const VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1;
        li.pSetLayouts = &setLayout_;
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "lentille : agencement du dessin");

        vs_ = shader(g, "ecran.vert.spv");
        fs_ = shader(g, "lentille.frag.spv");
        pipeline_ = fullScreenPipeline(g, layout_, vs_, fs_, HdrTarget::kFormat);
        ready = true;
    }

    // L'image source (étoiles, galaxies) : signature rétrocompatible avec fenetre.cpp.
    void bindSource(const Gpu& g, VkImageView hdr) {
        sceneView_ = hdr;
        updateDescriptors(g);
    }

    // Surcharge étendue : image source + profondeur ou premier plan + repli ciel complet optionnel.
    // depthMode : 0 aucun, 1 carte de distance linéaire en al (depthTex.r), 2 passe premier plan HDR (depthTex.rgba).
    void bindSource(const Gpu& g, VkImageView hdr, VkImageView depthOrFg, int depthMode, VkImageView skyEquirect = VK_NULL_HANDLE) {
        sceneView_ = hdr;
        if (depthOrFg != VK_NULL_HANDLE && (depthMode == 1 || depthMode == 2)) {
            depthView_ = depthOrFg;
            depthMode_ = depthMode;
        } else {
            depthView_ = dummyDepth_.view;
            depthMode_ = 0;
        }
        if (skyEquirect != VK_NULL_HANDLE) {
            skyView_ = skyEquirect;
            skyMode_ = 1;
        }
        updateDescriptors(g);
    }

    // Lie une carte de distance linéaire en années-lumière (canal R : distance à la caméra, 0 = infini).
    // Les pixels avec 0 < d <= D_lentille ne sont ni déviés ni masqués par l'ombre.
    void bindDepth(const Gpu& g, VkImageView depthView) {
        if (depthView != VK_NULL_HANDLE) {
            depthView_ = depthView;
            depthMode_ = 1;
        } else {
            depthView_ = dummyDepth_.view;
            depthMode_ = 0;
        }
        if (sceneView_ != VK_NULL_HANDLE) updateDescriptors(g);
    }

    // Lie une passe premier plan HDR (astres situés devant la lentille, dessinés sans déviation).
    void bindForeground(const Gpu& g, VkImageView fgHdrView) {
        if (fgHdrView != VK_NULL_HANDLE) {
            depthView_ = fgHdrView;
            depthMode_ = 2;
        } else {
            depthView_ = dummyDepth_.view;
            depthMode_ = 0;
        }
        if (sceneView_ != VK_NULL_HANDLE) updateDescriptors(g);
    }

    // Lie une carte panoramique équirectangulaire (écliptique J2000) pour le repli ciel complet.
    void bindSkyFallback(const Gpu& g, VkImageView skyEquirectView) {
        if (skyEquirectView != VK_NULL_HANDLE) {
            skyView_ = skyEquirectView;
            skyMode_ = 1;
        } else {
            skyView_ = defaultSky_.view;
            skyMode_ = 0;
        }
        if (sceneView_ != VK_NULL_HANDLE) updateDescriptors(g);
    }

    // Construit une carte tout-ciel équirectangulaire (1024x512 RGBA16F) depuis les vraies étoiles mesurées (etoiles.bin)
    // pour que les rayons fortement déviés (y compris derrière la caméra) montrent un vrai fond stellaire sans bord noir.
    void buildSkyFallback(const Gpu& g, const Stars& stars) {
        if (!ready || !stars.base || stars.n == 0) return;
        constexpr uint32_t W = 1024, H = 512;
        std::vector<float> acc(static_cast<size_t>(W) * H * 3, 0.0f);
        const float* xs = stars.x();
        const float* ys = stars.y();
        const float* zs = stars.z();
        const float* mags = stars.mag();
        const float* bvs = stars.bv();
        constexpr double kLyPerPc = 3.2615638;
        // Projette les étoiles mesurées les plus visibles (catalogue principal et champ brillant) sur la sphère écliptique J2000.
        for (uint64_t i = 0; i < stars.n; ++i) {
            const double x = xs[i], y = ys[i], z = zs[i];
            const double d2 = x * x + y * y + z * z;
            if (!(d2 > 1e-12)) continue;
            const double d = std::sqrt(d2);
            const double mApp = mags[i] + 5.0 * std::log10(d / kLyPerPc) - 5.0;
            if (mApp > 11.5) continue;
            const double flux = std::min(std::pow(10.0, -0.4 * mApp), 500.0);
            const double dir[3] = {x / d, y / d, z / d};
            double u = 0.0, v = 0.0;
            worldDirToEquirectUv(dir, u, v);
            const int cx = ((static_cast<int>(std::floor(u * W)) % static_cast<int>(W)) + static_cast<int>(W)) % static_cast<int>(W);
            const int cy = std::clamp(static_cast<int>(std::floor(v * H)), 0, static_cast<int>(H) - 1);
            const auto col = colorOfBv(bvs[i]);
            const float r = static_cast<float>(flux * col[0] / 255.0);
            const float gr = static_cast<float>(flux * col[1] / 255.0);
            const float bl = static_cast<float>(flux * col[2] / 255.0);
            // Noyau doux 3x3 pour éviter le crénelage sous distorsion gravitationnelle forte
            static constexpr float kW[3] = {0.22f, 0.56f, 0.22f};
            for (int dy = -1; dy <= 1; ++dy) {
                const int py = std::clamp(cy + dy, 0, static_cast<int>(H) - 1);
                for (int dx = -1; dx <= 1; ++dx) {
                    const int px = (cx + dx + static_cast<int>(W)) % static_cast<int>(W);
                    const float w = kW[dx + 1] * kW[dy + 1];
                    const size_t idx = (static_cast<size_t>(py) * W + static_cast<size_t>(px)) * 3;
                    acc[idx + 0] += r * w;
                    acc[idx + 1] += gr * w;
                    acc[idx + 2] += bl * w;
                }
            }
        }
        std::vector<uint16_t> halfs(static_cast<size_t>(W) * H * 4, 0);
        for (size_t i = 0; i < static_cast<size_t>(W) * H; ++i) {
            halfs[i * 4 + 0] = floatToHalf(acc[i * 3 + 0]);
            halfs[i * 4 + 1] = floatToHalf(acc[i * 3 + 1]);
            halfs[i * 4 + 2] = floatToHalf(acc[i * 3 + 2]);
            halfs[i * 4 + 3] = floatToHalf(1.0f);
        }
        if (skyPan_.image) skyPan_.release(g);
        skyPan_ = createTex2D(g, VK_FORMAT_R16G16B16A16_SFLOAT, W, H, halfs.data(), halfs.size() * sizeof(uint16_t));
        skyView_ = skyPan_.view;
        skyMode_ = 1;
        if (sceneView_ != VK_NULL_HANDLE) updateDescriptors(g);
    }

    // Exposition appliquée au repli ciel complet (par défaut 1,0 ; peut recevoir pc.par[0]).
    void setSkyExposure(float exposure) { skyExposure_ = exposure > 0.0f ? exposure : 1.0f; }

    // Distance en années-lumière de la lentille active la plus proche (0 si aucune lentille active).
    double nearestLensDistLy() const { return nearestLensDist_; }

    void resize(const Gpu& g, VkExtent2D extent) {
        target.release(g);
        target.create(g, HdrTarget::kFormat, extent, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }

    // Choisit les masses dont l'effet dépasse un dixième de pixel dans le champ, et prépare leurs constantes.
    // Rend true si la passe doit être faite à cette image.
    bool prepare(const Camera& cam, uint32_t height) {
        const double pix = 2.0 * cam.tanHalf / height;      // un pixel, en radians
        const double halfDiag = std::atan(cam.tanHalf * std::sqrt(1.0 + cam.aspect * cam.aspect));
        push_ = Push{};
        push_.cam[0] = static_cast<float>(cam.tanHalf);
        push_.cam[1] = static_cast<float>(cam.aspect);
        push_.cam[3] = static_cast<float>(kTable);

        LensUbo ubo{};
        ubo.camRight[0] = static_cast<float>(cam.right.x);
        ubo.camRight[1] = static_cast<float>(cam.right.y);
        ubo.camRight[2] = static_cast<float>(cam.right.z);
        ubo.camRight[3] = static_cast<float>(depthMode_);
        ubo.camUp[0] = static_cast<float>(cam.up.x);
        ubo.camUp[1] = static_cast<float>(cam.up.y);
        ubo.camUp[2] = static_cast<float>(cam.up.z);
        ubo.camUp[3] = static_cast<float>(skyMode_);
        ubo.camFwd[0] = static_cast<float>(cam.fwd.x);
        ubo.camFwd[1] = static_cast<float>(cam.fwd.y);
        ubo.camFwd[2] = static_cast<float>(cam.fwd.z);
        ubo.camFwd[3] = skyExposure_;
        ubo.meta[0] = static_cast<float>(kTable);
        ubo.meta[1] = static_cast<float>(kKerrTable);
        ubo.meta[2] = static_cast<float>(kTotalTableFloats);
        ubo.meta[3] = 0.0f;

        int n = 0, holes = 0;
        nearestLensDist_ = 0.0;
        activeNames.clear();
        float* tab = static_cast<float*>(mapped_[ring_]);
        for (const LensMass& m : masses) {
            if (n >= kMaxLenses) break;
            if (!m.active) continue;
            const Vec3 rel = m.pos - cam.pos;
            const double D = std::sqrt(dot(rel, rel));
            if (D <= m.radiusLy * 1.0001 || D <= 0) continue;
            const double gm = m.massSun * kGmSunOverC2M / kLyM;      // G M / c² en années-lumière
            if (m.hole && D <= 2.001 * gm) continue;
            const Vec3 l{rel.x / D, rel.y / D, rel.z / D};
            const double cosv = dot(l, cam.fwd);
            const double toLens = std::acos(std::clamp(cosv, -1.0, 1.0));
            const double twoGmD = 2.0 * gm / D;
            // plus forte déviation visible dans le champ : au bord du disque, ou à un pixel de la masse, ou au bord du champ
            const double bodyAngle = m.radiusLy > 0 ? std::asin(std::min(1.0, m.radiusLy / D)) : 0.0;
            const double chiNear = toLens <= halfDiag ? std::max(bodyAngle, pix) : toLens - halfDiag;
            const double alphaMax = twoGmD * 2.0 / std::max(std::sin(std::min(chiNear, kPi / 2)), 1e-30);
            if (!(alphaMax > 0.1 * pix)) continue;
            Lens& L = push_.lens[n];
            L.dir[0] = static_cast<float>(dot(l, cam.right));
            L.dir[1] = static_cast<float>(dot(l, cam.up));
            L.dir[2] = static_cast<float>(cosv);
            L.par[0] = static_cast<float>(twoGmD);
            L.par[1] = static_cast<float>(bodyAngle);
            ubo.lensDist[n >> 2][n & 3] = static_cast<float>(D);
            if (nearestLensDist_ == 0.0 || D < nearestLensDist_) nearestLensDist_ = D;

            if (m.hole && holes < kMaxHoles) {
                // table : de 0 à chiMax (200 G M / c² de paramètre d'impact, ou tout le ciel de près)
                const double r0 = D / gm;
                const double chiMax = r0 < 400.0 ? kPi : std::min(kPi, 200.0 / r0);
                double aStar = 0.0, incRad = 0.5 * kPi, paRad = 0.0;
                bool kerrConstrained = false;
                if (m.spin < 0.0) {
                    const KerrParams kp = knownKerrParams(m.name.c_str());
                    aStar = kp.aStar;
                    incRad = kp.incRad;
                    paRad = kp.paRad;
                    kerrConstrained = kp.constrained;
                } else {
                    aStar = std::clamp(m.spin, 0.0, 0.998);
                    incRad = m.incRad;
                    paRad = m.paRad;
                    kerrConstrained = aStar > 1e-6;
                }

                const int baseOff = holes * kHoleStride;
                const int kerrOff = baseOff + kTable;
                fillTable(holes, m.body, r0, chiMax, aStar, incRad, tab + baseOff, tab + kerrOff);

                // Repère (eAlpha, eBeta) du plan du ciel orienté selon l'axe de spin projeté, converti en repère caméra.
                const Vec3 refUp = std::fabs(l.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
                const Vec3 baseX = unit(cross(l, refUp));
                const Vec3 baseY = cross(baseX, l);
                const double cpa = std::cos(paRad), spa = std::sin(paRad);
                const Vec3 eBetaW{cpa * baseY.x + spa * baseX.x, cpa * baseY.y + spa * baseX.y, cpa * baseY.z + spa * baseX.z};
                const Vec3 eAlphaW = cross(l, eBetaW);
                const Vec3 eAlphaCam = unit({dot(eAlphaW, cam.right), dot(eAlphaW, cam.up), dot(eAlphaW, cam.fwd)});
                const Vec3 eBetaCam = unit({dot(eBetaW, cam.right), dot(eBetaW, cam.up), dot(eBetaW, cam.fwd)});

                HoleUbo& hu = ubo.hole[holes];
                hu.eAlpha[0] = static_cast<float>(eAlphaCam.x);
                hu.eAlpha[1] = static_cast<float>(eAlphaCam.y);
                hu.eAlpha[2] = static_cast<float>(eAlphaCam.z);
                hu.eAlpha[3] = static_cast<float>(aStar);
                hu.eBeta[0] = static_cast<float>(eBetaCam.x);
                hu.eBeta[1] = static_cast<float>(eBetaCam.y);
                hu.eBeta[2] = static_cast<float>(eBetaCam.z);
                hu.eBeta[3] = static_cast<float>(std::fabs(std::sin(incRad)));
                hu.kerr[0] = static_cast<float>(r0);
                hu.kerr[1] = static_cast<float>(std::cos(incRad));
                hu.kerr[2] = static_cast<float>(kerrIsco(aStar, true));
                hu.kerr[3] = static_cast<float>(kerrOff);

                // Rendu relativiste proche (anneau de photons + disque Doppler EHT) sous 100 r_s (= 200 G M / c²).
                const double nearT = std::clamp((200.0 - r0) / 90.0, 0.0, 1.0);
                const double nearSmooth = nearT * nearT * (3.0 - 2.0 * nearT);
                hu.disk[0] = static_cast<float>(nearSmooth);
                hu.disk[1] = kerrConstrained ? 1.0f : 0.0f;
                hu.disk[2] = 18.0f;
                hu.disk[3] = static_cast<float>(paRad);

                L.dir[3] = static_cast<float>(1 + holes);      // 1 = emplacement 0, 2 = emplacement 1
                L.par[2] = static_cast<float>(baseOff);
                L.par[3] = static_cast<float>(chiMax);
                ++holes;
            }
            if (!activeNames.empty()) activeNames += ", ";
            activeNames += m.name;
            ++n;
        }
        push_.cam[2] = static_cast<float>(n);
        std::memcpy(mappedUbo_[ring_], &ubo, sizeof(LensUbo));
        activeCount = n;
        return n > 0;
    }

    // Dans une passe de dessin sur `target`, l'image source déjà en lecture.
    void draw(VkCommandBuffer cmd, VkExtent2D extent) {
        const VkViewport vp{0, 0, static_cast<float>(extent.width), static_cast<float>(extent.height), 0, 1};
        const VkRect2D sc{{0, 0}, extent};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &sets_[ring_], 0, nullptr);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push), &push_);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        ring_ = (ring_ + 1) % kRing;
    }

    void release(const Gpu& g) {
        if (!ready) return;
        target.release(g);
        if (skyPan_.image) skyPan_.release(g);
        if (defaultSky_.image) defaultSky_.release(g);
        if (dummyDepth_.image) dummyDepth_.release(g);
        for (int i = 0; i < kRing; ++i) {
            vkUnmapMemory(g.dev, tables_[i].mem);
            destroy(g, tables_[i]);
            vkUnmapMemory(g.dev, ubos_[i].mem);
            destroy(g, ubos_[i]);
        }
        vkDestroyPipeline(g.dev, pipeline_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyDescriptorPool(g.dev, pool_, nullptr);
        vkDestroyDescriptorSetLayout(g.dev, setLayout_, nullptr);
        vkDestroySampler(g.dev, sampler_, nullptr);
        vkDestroySampler(g.dev, depthSampler_, nullptr);
        vkDestroySampler(g.dev, skySampler_, nullptr);
        vkDestroyShaderModule(g.dev, vs_, nullptr);
        vkDestroyShaderModule(g.dev, fs_, nullptr);
        sceneView_ = depthView_ = skyView_ = VK_NULL_HANDLE;
        ready = false;
    }
    Target target;

private:
    static constexpr int kRing = 4;
    struct Lens { float dir[4]; float par[4]; };
    struct Push { float cam[4]; Lens lens[kMaxLenses]; };
    static_assert(sizeof(Push) <= 256, "constantes de la lentille : 256 octets au plus");

    struct HoleUbo {
        float eAlpha[4];
        float eBeta[4];
        float kerr[4];
        float disk[4];
    };
    struct LensUbo {
        float camRight[4];
        float camUp[4];
        float camFwd[4];
        float meta[4];
        float lensDist[2][4];
        HoleUbo hole[kMaxHoles];
    };
    static_assert(sizeof(LensUbo) == 224, "alignement std140 de LensUbo");

    Push push_{};
    VkSampler sampler_{}, depthSampler_{}, skySampler_{};
    VkDescriptorSetLayout setLayout_{};
    VkDescriptorPool pool_{};
    VkDescriptorSet sets_[kRing]{};
    VkPipelineLayout layout_{};
    VkPipeline pipeline_{};
    VkShaderModule vs_{}, fs_{};
    Buffer tables_[kRing];
    void* mapped_[kRing]{};
    Buffer ubos_[kRing];
    void* mappedUbo_[kRing]{};
    Target dummyDepth_{}, defaultSky_{}, skyPan_{};
    VkImageView sceneView_{}, depthView_{}, skyView_{};
    int depthMode_ = 0;      // 0 : aucun, 1 : distance linéaire al (depthTex.r), 2 : premier plan HDR (depthTex.rgba)
    int skyMode_ = 0;        // 0 : continuum galactique analytique, 1 : texture équirectangulaire skyFallback
    float skyExposure_ = 1.0f;
    double nearestLensDist_ = 0.0;
    int ring_ = 0;

    // Dernière table calculée par emplacement, pour ne pas la refaire si la caméra a peu bougé (moins de 0,5 %).
    int lastHoleBody_[kMaxHoles]{-1, -1};
    double lastR0_[kMaxHoles]{}, lastChiMax_[kMaxHoles]{};
    double lastSpin_[kMaxHoles]{-1.0, -1.0}, lastInc_[kMaxHoles]{-1.0, -1.0};
    std::vector<float> cache_[kMaxHoles];
    std::vector<float> kerrCache_[kMaxHoles];

    static uint16_t floatToHalf(float value) {
        if (!(value > 0.0f)) return 0u;
        if (value > 65000.0f) value = 65000.0f;
        uint32_t bits = 0;
        std::memcpy(&bits, &value, 4);
        const int exp = static_cast<int>((bits >> 23) & 0xFFu) - 127 + 15;
        const uint32_t mant = bits & 0x7FFFFFu;
        if (exp <= 0) return 0u;
        if (exp >= 31) return 0x7BFFu;
        return static_cast<uint16_t>((static_cast<uint32_t>(exp) << 10) | (mant >> 13));
    }

    static Target createTex2D(const Gpu& g, VkFormat format, uint32_t w, uint32_t h, const void* data, VkDeviceSize bytes) {
        Target t;
        t.create(g, format, {w, h}, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        Buffer stg = createBuffer(g, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* p = nullptr;
        check(vkMapMemory(g.dev, stg.mem, 0, bytes, 0, &p), "lentille : transfert texture");
        std::memcpy(p, data, static_cast<size_t>(bytes));
        vkUnmapMemory(g.dev, stg.mem);

        VkCommandBuffer cmd = beginOnce(g);
        transition(cmd, t.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy reg{};
        reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        reg.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd, stg.buf, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &reg);
        transition(cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                   VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        endOnce(g, cmd);
        destroy(g, stg);
        return t;
    }

    void updateDescriptors(const Gpu& g) {
        if (!ready || sceneView_ == VK_NULL_HANDLE) return;
        for (int i = 0; i < kRing; ++i) {
            const VkDescriptorImageInfo imgScene{sampler_, sceneView_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkDescriptorBufferInfo bufTab{tables_[i].buf, 0, VK_WHOLE_SIZE};
            const VkDescriptorBufferInfo bufUbo{ubos_[i].buf, 0, sizeof(LensUbo)};
            const VkDescriptorImageInfo imgDepth{depthSampler_, depthView_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            const VkDescriptorImageInfo imgSky{skySampler_, skyView_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w[5] = {
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
            };
            for (int b = 0; b < 5; ++b) {
                w[b].dstSet = sets_[i];
                w[b].dstBinding = static_cast<uint32_t>(b);
                w[b].descriptorCount = 1;
            }
            w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[0].pImageInfo = &imgScene;
            w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;         w[1].pBufferInfo = &bufTab;
            w[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;         w[2].pBufferInfo = &bufUbo;
            w[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[3].pImageInfo = &imgDepth;
            w[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[4].pImageInfo = &imgSky;
            vkUpdateDescriptorSets(g.dev, 5, w, 0, nullptr);
        }
    }

    void fillTable(int slot, int holeBody, double r0, double chiMax, double aStar, double incRad,
                   float* outRad, float* outKerr) {
        if (cache_[slot].size() != kTable || holeBody != lastHoleBody_[slot] || lastR0_[slot] <= 0.0 ||
            std::fabs(r0 / lastR0_[slot] - 1.0) > 0.005 ||
            lastChiMax_[slot] <= 0.0 || std::fabs(chiMax / lastChiMax_[slot] - 1.0) > 0.005) {
            cache_[slot].resize(kTable);
            parallele::pour(kTable, [&](uint64_t a, uint64_t b, unsigned) {
                for (uint64_t i = a; i < b; ++i) {
                    const double chi = chiMax * static_cast<double>(i) / (kTable - 1.0);
                    float val = static_cast<float>(i == 0 ? -1.0 : traceRay(r0, chi));
                    if (i == kTable - 1 && chiMax >= kPi - 1e-6) val = 0.0f;
                    cache_[slot][i] = val;
                }
            }, 64);
            lastHoleBody_[slot] = holeBody;
            lastR0_[slot] = r0;
            lastChiMax_[slot] = chiMax;
        }
        if (kerrCache_[slot].size() != kKerrTable || std::fabs(aStar - lastSpin_[slot]) > 1e-6 ||
            std::fabs(incRad - lastInc_[slot]) > 1e-5) {
            kerrCache_[slot].resize(kKerrTable);
            for (int i = 0; i < kKerrTable; ++i) {
                const double psi = kPi * static_cast<double>(i) / (kKerrTable - 1.0);
                kerrCache_[slot][static_cast<size_t>(i)] = static_cast<float>(kerrShadowRadius(aStar, incRad, psi));
            }
            lastSpin_[slot] = aStar;
            lastInc_[slot] = incRad;
        }
        std::memcpy(outRad, cache_[slot].data(), sizeof(float) * kTable);
        std::memcpy(outKerr, kerrCache_[slot].data(), sizeof(float) * kKerrTable);
    }
};

}  // namespace univers
