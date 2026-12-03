// Appli PC « Univers » : les astres vus de près, comme de vraies sphères portant leur carte de surface.
//
// Cartes : Solar System Scope (https://www.solarsystemscope.com/textures/, licence CC BY 4.0), les mêmes que la page
// mais en haute définition (8192 x 4096 pour la Terre, la Lune, Mars, Jupiter, Saturne, Mercure et le Soleil).
// Elles sont décodées dans un fil à part pendant que la fenêtre s'affiche déjà ; tant qu'une carte n'est pas prête,
// l'astre reste un point. Orientation : orientation.h. Éclairage : le Soleil, surface mate ; la nuit est noire.
#pragma once
#include <stb_image.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "orientation.h"
#include "simulation.h"

namespace univers {

struct SphereMap {
    int naif;
    const char* file;
};
constexpr SphereMap kSphereMaps[] = {
    {eph::kSun, "8k_sun.jpg"},         {eph::kMercury, "8k_mercury.jpg"},     {eph::kVenus, "4k_venus_atmosphere.jpg"}, {eph::kEarth, "8k_earth_daymap.jpg"},
    {eph::kMoon, "8k_moon.jpg"},       {eph::kMarsBary, "8k_mars.jpg"},       {eph::kJupiterBary, "8k_jupiter.jpg"},    {eph::kSaturnBary, "8k_saturn.jpg"},
    {eph::kUranusBary, "2k_uranus.jpg"}, {eph::kNeptuneBary, "2k_neptune.jpg"},
    {-1, "8k_saturn_ring_alpha.png"},      // anneaux de Saturne (couleur et opacité selon la distance au centre) : aucun astre à lui seul
    {-2, "8k_earth_nightmap.jpg"},         // lumières de nuit de la Terre (composite de mesures par satellite, NASA « Black Marble », via Solar System Scope)
};
constexpr int kRingMap = 10, kNightMap = 11;
// Étendue des anneaux de Saturne en km du centre (NASA Saturn Fact Sheet : anneau D 66 900 km à anneau F 140 150 km),
// rapportée au rayon équatorial réel de Saturne (60 268 km, Archinal et al. 2018) et non au rayon moyen.
constexpr double kRingInnerKm = 66900.0, kRingOuterKm = 140150.0;
constexpr int kSphereMapCount = static_cast<int>(sizeof(kSphereMaps) / sizeof(kSphereMaps[0]));

// Exoplanète à rendre en sphère 3D éclairée par son étoile hôte (surface non cartographiée, modèle selon rayon & Teq).
struct ExoSphere {
    Vec3 posWorld{0, 0, 0};       // position héliocentrique (al)
    Vec3 starWorld{0, 0, 0};      // position héliocentrique de l'étoile hôte (al)
    double radiusKm = 0.0;
    double teqK = 300.0;
    uint32_t seed = 0;
};

struct SpherePush {
    float centre[4], droite[4], haut[4], avant[4], soleil[4], rot0[4], rot1[4], rot2[4], ombre[4], ombre2[4];
};

class SphereRenderer {
public:
    void create(const Gpu& g, VkFormat hdrFormat, const std::string& textureDir) {
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.anisotropyEnable = VK_TRUE;
        sci.maxAnisotropy = 8.0f;
        sci.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(g.dev, &sci, nullptr, &sampler_), "échantillonneur des cartes");
        const VkDescriptorSetLayoutBinding bind[2] = {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                      {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 2;
        dl.pBindings = bind;
        check(vkCreateDescriptorSetLayout(g.dev, &dl, nullptr, &setLayout_), "agencement des cartes");
        const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * (kSphereMapCount + 1)};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = kSphereMapCount + 1;
        dp.poolSizeCount = 1;
        dp.pPoolSizes = &ps;
        check(vkCreateDescriptorPool(g.dev, &dp, nullptr, &pool_), "réserve des cartes");
        const VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(SpherePush)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1;
        li.pSetLayouts = &setLayout_;
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "agencement des sphères");
        vs_ = shader(g, "ecran.vert.spv");
        fs_ = shader(g, "sphere.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs_;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs_;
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
        VkPipelineColorBlendAttachmentState att{};      // la sphère cache ce qui est derrière ; son bord est adouci
        att.blendEnable = VK_TRUE;
        att.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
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
        rci.pColorAttachmentFormats = &hdrFormat;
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
        check(vkCreateGraphicsPipelines(g.dev, VK_NULL_HANDLE, 1, &pci, nullptr, &pipeline_), "pipeline des sphères");

        // Carte neutre 1x1 (teinte grise uniforme, surface non cartographiée) pour Pluton et les lunes au rayon mesuré sans carte.
        {
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.imageType = VK_IMAGE_TYPE_2D;
            ii.format = VK_FORMAT_R8G8B8A8_SRGB;
            ii.extent = {1, 1, 1};
            ii.mipLevels = 1;
            ii.arrayLayers = 1;
            ii.samples = VK_SAMPLE_COUNT_1_BIT;
            ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            check(vkCreateImage(g.dev, &ii, nullptr, &neutral_.image), "carte neutre");
            VkMemoryRequirements mr;
            vkGetImageMemoryRequirements(g.dev, neutral_.image, &mr);
            VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            mai.allocationSize = mr.size;
            mai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vkAllocateMemory(g.dev, &mai, nullptr, &neutral_.mem), "mémoire de la carte neutre");
            vkBindImageMemory(g.dev, neutral_.image, neutral_.mem, 0);
            const uint8_t px[4] = {176, 176, 176, 255};
            Buffer staging = createBuffer(g, 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            void* p = nullptr;
            check(vkMapMemory(g.dev, staging.mem, 0, 4, 0, &p), "accès à la carte neutre");
            std::memcpy(p, px, 4);
            vkUnmapMemory(g.dev, staging.mem);
            VkCommandBuffer cmd = beginOnce(g);
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.srcAccessMask = 0;
            b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = neutral_.image;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {1, 1, 1};
            vkCmdCopyBufferToImage(cmd, staging.buf, neutral_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            endOnce(g, cmd);
            destroy(g, staging);
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = neutral_.image;
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = ii.format;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            check(vkCreateImageView(g.dev, &vi, nullptr, &neutral_.view), "vue de la carte neutre");
            VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            da.descriptorPool = pool_;
            da.descriptorSetCount = 1;
            da.pSetLayouts = &setLayout_;
            check(vkAllocateDescriptorSets(g.dev, &da, &neutral_.set), "ressources de la carte neutre");
            const VkDescriptorImageInfo info[2] = {{sampler_, neutral_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                   {sampler_, neutral_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
            VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
            for (uint32_t j = 0; j < 2; ++j) {
                wr[j].dstSet = neutral_.set;
                wr[j].dstBinding = j;
                wr[j].descriptorCount = 1;
                wr[j].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                wr[j].pImageInfo = &info[j];
            }
            vkUpdateDescriptorSets(g.dev, 2, wr, 0, nullptr);
            neutral_.ready = true;
        }

        // Décodage des cartes dans un fil à part : la fenêtre n'attend pas.
        loader_ = std::thread([this, textureDir]() {
            for (int i = 0; i < kSphereMapCount && !stop_; ++i) {
                int w = 0, h = 0, comp = 0;
                unsigned char* px = stbi_load((textureDir + "/" + kSphereMaps[i].file).c_str(), &w, &h, &comp, 4);
                if (!px) continue;      // carte absente : l'astre reste un point
                std::lock_guard<std::mutex> lock(mutex_);
                decoded_.push_back({i, w, h, px});
            }
        });
    }

    // À appeler entre deux images : envoie à la carte graphique au plus une carte décodée.
    void uploadPending(const Gpu& g) {
        std::vector<Buffer> retired;
        VkCommandBuffer cmd = beginOnce(g);
        uploadPending(g, cmd, retired);
        endOnce(g, cmd);
        for (Buffer& b : retired) destroy(g, b);
    }

    void uploadPending(const Gpu& g, VkCommandBuffer cmd, std::vector<Buffer>& retired) {
        Decoded d{};
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (decoded_.empty()) return;
            d = decoded_.back();
            decoded_.pop_back();
        }
        Texture& t = textures_[d.index];
        const auto w = static_cast<uint32_t>(d.w), h = static_cast<uint32_t>(d.h);
        const uint32_t mips = 1 + static_cast<uint32_t>(std::floor(std::log2(static_cast<double>(std::max(w, h)))));
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_R8G8B8A8_SRGB;      // la carte est une image pour écran : la carte graphique la ramène en lumière linéaire
        ii.extent = {w, h, 1};
        ii.mipLevels = mips;
        ii.arrayLayers = 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateImage(g.dev, &ii, nullptr, &t.image), "carte de surface");
        VkMemoryRequirements mr;
        vkGetImageMemoryRequirements(g.dev, t.image, &mr);
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = memoryType(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(g.dev, &mai, nullptr, &t.mem), "mémoire de la carte");
        vkBindImageMemory(g.dev, t.image, t.mem, 0);
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * 4;
        Buffer staging = createBuffer(g, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* p = nullptr;
        check(vkMapMemory(g.dev, staging.mem, 0, bytes, 0, &p), "accès à la carte");
        std::memcpy(p, d.pixels, bytes);
        vkUnmapMemory(g.dev, staging.mem);
        stbi_image_free(d.pixels);

        auto barrier = [&](uint32_t level, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds2) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = from;
            b.newLayout = to;
            b.srcAccessMask = sa;
            b.dstAccessMask = da;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = t.image;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, 1, 0, 1};
            vkCmdPipelineBarrier(cmd, ss, ds2, 0, 0, nullptr, 0, nullptr, 1, &b);
        };
        for (uint32_t l = 0; l < mips; ++l)
            barrier(l, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd, staging.buf, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        // Niveaux réduits (pour les vues lointaines) : chaque niveau est la moitié du précédent.
        int32_t mw = static_cast<int32_t>(w), mh = static_cast<int32_t>(h);
        for (uint32_t l = 1; l < mips; ++l) {
            barrier(l - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkImageBlit blit{};
            blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l - 1, 0, 1};
            blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1};
            blit.srcOffsets[1] = {mw, mh, 1};
            mw = std::max(mw / 2, 1);
            mh = std::max(mh / 2, 1);
            blit.dstOffsets[1] = {mw, mh, 1};
            vkCmdBlitImage(cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
            barrier(l - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
        barrier(mips - 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        retired.push_back(staging);

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = t.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = ii.format;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, 1};
        check(vkCreateImageView(g.dev, &vi, nullptr, &t.view), "vue de la carte");
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool = pool_;
        da.descriptorSetCount = 1;
        da.pSetLayouts = &setLayout_;
        check(vkAllocateDescriptorSets(g.dev, &da, &t.set), "ressources de la carte");
        t.ready = true;
        // Chaque carte prête : sa propre image aux deux emplacements, sauf Saturne qui reçoit l'image de ses anneaux
        // dès qu'elle est prête elle aussi (et la Terre celle des lumières de nuit).
        bool waited = false;
        for (int k = 0; k < kSphereMapCount; ++k) {
            const Texture& own = textures_[k];
            if (!own.ready) continue;
            const bool needRebind = k == d.index || (d.index == kRingMap && kSphereMaps[k].naif == eph::kSaturnBary) ||
                                    (d.index == kNightMap && kSphereMaps[k].naif == eph::kEarth);
            if (!needRebind) continue;
            if (k != d.index && !waited) {
                vkDeviceWaitIdle(g.dev);
                waited = true;
            }
            const bool ringed = kSphereMaps[k].naif == eph::kSaturnBary && textures_[kRingMap].ready;
            const bool lit = kSphereMaps[k].naif == eph::kEarth && textures_[kNightMap].ready;
            const VkDescriptorImageInfo info[2] = {{sampler_, own.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                                   {sampler_, ringed ? textures_[kRingMap].view : lit ? textures_[kNightMap].view : own.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
            VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
            for (uint32_t j = 0; j < 2; ++j) {
                wr[j].dstSet = own.set;
                wr[j].dstBinding = j;
                wr[j].descriptorCount = 1;
                wr[j].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                wr[j].pImageInfo = &info[j];
            }
            vkUpdateDescriptorSets(g.dev, 2, wr, 0, nullptr);
        }
    }

    // Distance de la sphère la plus proche dessinée à cette image (infinie s'il n'y en a pas).
    double nearestDist() const {
        double d = 1e300;
        for (const Draw& x : draws_) d = std::min(d, x.dist);
        return d;
    }

    bool allLoaded() const {
        for (const auto& t : textures_)
            if (!t.ready) return false;
        return true;
    }

    // Choisit les astres assez gros à l'écran pour être dessinés en sphère (au moins 1,2 pixel de rayon), du plus
    // lointain au plus proche. Rend, pour chaque astre du simulateur, s'il est dessiné en sphère.
    void prepare(const Sim& sim, const Camera& cam, uint32_t width, uint32_t height, std::vector<bool>& asSphere) {
        draws_.clear();
        asSphere.assign(sim.bodies.size(), false);
        const double pixel = 2.0 * cam.tanHalf / height;      // taille angulaire d'un pixel
        const double days = sim.years * 365.25 + kTdbMinusUtc / 86400.0;
        for (int i = 0; i < static_cast<int>(sim.bodies.size()); ++i) {
            const Body& b = sim.bodies[static_cast<size_t>(i)];
            if (b.kind != Kind::Sun && b.kind != Kind::Planet && b.kind != Kind::Star) continue;
            if (!sim.visible(i)) continue;
            const bool star = b.kind == Kind::Star;
            // Rayon à la date montrée : cycle de vie pour le Soleil/étoiles nommées ; pour toute étoile sans rayon mesuré,
            // calcul physique Stefan-Boltzmann garanti > 0 afin qu'aucune étoile proche ne reste transparente.
            double radiusKm = b.lifeOn ? b.lifeRadiusKm : b.radiusKm;
            if (star && radiusKm <= 0.0 && !(b.lifeOn && b.lifeBlack)) {
                if (b.gaiaStar) {
                    const double tEst = (std::isfinite(b.bv) && b.bv >= -0.4 && b.bv <= 3.0) ? rayon_etoile::temperatureBv(b.bv) : 5000.0;
                    radiusKm = rayon_etoile::rayonKmGaia(b.gaiaAbsMag, tEst);
                } else {
                    const double magV = (sim.stars && b.star >= 0) ? static_cast<double>(sim.stars->mag()[b.star]) : static_cast<double>(kSunAbsMag);
                    radiusKm = rayon_etoile::rayonKmFallback(magV, b.bv);
                }
            }
            if (radiusKm <= 0) continue;
            const int naif = b.kind == Kind::Sun || star ? static_cast<int>(eph::kSun) : b.naif;
            int map = -1;
            for (int k = 0; k < kSphereMapCount; ++k)
                if (kSphereMaps[k].naif == naif && textures_[k].ready) map = k;
            if (map < 0 && (b.kind == Kind::Planet || star) && neutral_.ready) map = kNeutralMap;
            if (map < 0) continue;
            // Géantes gazeuses & de glace : rayon équatorial réel + aplatissement polaire f (NASA / Archinal et al. 2018).
            double rEqKm = radiusKm, flat = 0.0, ringInR = 0.0, ringOutR = 0.0;
            int surfMode = 0;
            if (b.kind == Kind::Planet) {
                if (naif == eph::kSaturnBary) {
                    rEqKm = 60268.0; flat = 0.09796; surfMode = 6;
                    if (textures_[kRingMap].ready) { ringInR = kRingInnerKm / rEqKm; ringOutR = kRingOuterKm / rEqKm; }
                } else if (naif == eph::kJupiterBary) {
                    rEqKm = 71492.0; flat = 0.06487; surfMode = 5;
                    ringInR = 122500.0 / rEqKm; ringOutR = 129000.0 / rEqKm;
                } else if (naif == eph::kUranusBary) {
                    rEqKm = 25559.0; flat = 0.02293; surfMode = 7;
                    ringInR = 38000.0 / rEqKm; ringOutR = 52000.0 / rEqKm;
                } else if (naif == eph::kNeptuneBary) {
                    rEqKm = 24764.0; flat = 0.01708; surfMode = 8;
                    ringInR = 52000.0 / rEqKm; ringOutR = 64000.0 / rEqKm;
                } else if (naif == eph::kEarth) {
                    surfMode = 2;
                } else if (naif == eph::kVenus) {
                    surfMode = 3;
                } else if (naif == eph::kMarsBary) {
                    surfMode = 4;
                } else if (naif == 606) {      // Titan : brume atmosphérique dense
                    surfMode = 9;
                } else {
                    surfMode = 1;              // corps rocheux/glacé sans atmosphère (Lune, Mercure, Pluton, lunes) : Lommel-Seeliger
                }
            }
            const Vec3 p = sim.position(i), c = p - cam.pos;
            const double dist = std::sqrt(dot(c, c)), z = dot(c, cam.fwd);
            const double rho = (rEqKm / kLyInKm) / dist;
            if (z <= 0 || rho >= 0.995 || rho / pixel < 1.2) continue;
            ori::Mat3 m{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
            if (!ori::eclipticToBody(naif, days, m) && map != kNeutralMap && !star) continue;
            const bool ringed = ringOutR > ringInR && ringInR > 0.0;
            Draw d{};
            d.map = map;
            d.dist = dist;
            const Vec3 u = unit(c);
            const float fx = static_cast<float>(u.x), fy = static_cast<float>(u.y), fz = static_cast<float>(u.z);
            d.pc = SpherePush{{fx, fy, fz, static_cast<float>(rho)},
                              {static_cast<float>(cam.right.x), static_cast<float>(cam.right.y), static_cast<float>(cam.right.z), static_cast<float>(cam.tanHalf * cam.aspect)},
                              {static_cast<float>(cam.up.x), static_cast<float>(cam.up.y), static_cast<float>(cam.up.z), static_cast<float>(cam.tanHalf)},
                              {static_cast<float>(cam.fwd.x), static_cast<float>(cam.fwd.y), static_cast<float>(cam.fwd.z), static_cast<float>(pixel)},
                              {0, 0, 0, b.kind == Kind::Sun || star ? -kSunGain : kSurfaceGain},
                              {static_cast<float>(m.m[0][0]), static_cast<float>(m.m[0][1]), static_cast<float>(m.m[0][2]), ringed ? static_cast<float>(ringInR) : 0.0f},
                              {static_cast<float>(m.m[1][0]), static_cast<float>(m.m[1][1]), static_cast<float>(m.m[1][2]), ringed ? static_cast<float>(ringOutR) : 0.0f},
                              {static_cast<float>(m.m[2][0]), static_cast<float>(m.m[2][1]), static_cast<float>(m.m[2][2]), 0},
                              {0, 0, 0, 0},
                              {0, 0, static_cast<float>(flat), static_cast<float>(surfMode)}};
            const bool uniform = star || (b.kind == Kind::Sun && b.lifeOn && !b.lifeMapped);
            const double starTeff = (b.lifeOn && b.lifeTeff > 0) ? b.lifeTeff
                                    : (b.kind == Kind::Sun ? rayon_etoile::kTsoleil
                                                           : rayon_etoile::temperatureBv(std::clamp(b.bv, -0.4, 2.6)));
            const float starLogR = static_cast<float>(std::log10(std::max(radiusKm / rayon_etoile::kRsoleilKm, 0.005)));
            const float starSeed = static_cast<float>((static_cast<uint32_t>(i) * 2654435761u) & 1023u) * 0.01f;
            const float starPhase = static_cast<float>(std::fmod(std::fabs(days), 10000.0));
            if (b.lifeOn && b.lifeBlack) {      // trou noir : disque noir de son ombre (2,6 rayons de Schwarzschild)
                d.pc.ombre[0] = d.pc.ombre[1] = d.pc.ombre[2] = 0.0f;
                d.pc.ombre[3] = -1.0f;
                d.pc.soleil[3] = -1e-6f;
                d.pc.ombre2[0] = 0.0f;
            } else if (uniform) {      // étoile sans carte mesurée : colorOfBv retourne déjà du sRGB linéaire (zéro double-gamma !)
                const double bvNow = b.lifeOn ? b.lifeBv : b.bv;
                const auto c = colorOfBv(std::clamp(bvNow, -0.4, 2.8));
                const double r = c[0] / 255.0, gr = c[1] / 255.0, bl = c[2] / 255.0;
                const double mx = std::max({r, gr, bl, 1e-6});
                const double t = starTeff / rayon_etoile::kTsoleil;
                d.pc.ombre[0] = static_cast<float>(r / mx);
                d.pc.ombre[1] = static_cast<float>(gr / mx);
                d.pc.ombre[2] = static_cast<float>(bl / mx);
                d.pc.ombre[3] = -1.0f;      // drapeau : photosphère procédurale réaliste (granulation + Claret + couronne)
                d.pc.soleil[3] = static_cast<float>(-kSunGain * std::clamp(t * t * t * t, 0.08, 16.0));
                d.pc.ombre2[0] = static_cast<float>(starTeff / 1000.0);
                d.pc.ombre2[1] = starLogR;
                d.pc.ombre2[2] = starSeed;
                d.pc.ombre2[3] = starPhase;
            } else if (b.kind == Kind::Sun) {
                d.pc.ombre2[0] = static_cast<float>(starTeff / 1000.0);
                d.pc.ombre2[1] = starLogR;
                d.pc.ombre2[2] = starSeed;
                d.pc.ombre2[3] = starPhase;
                if (b.lifeOn) {      // le Soleil à la date montrée : sa carte teintée par sa température (sRGB linéaire direct)
                    const auto c = colorOfBv(b.lifeBv), c0 = colorOfBv(kSunBv);
                    for (int k = 0; k < 3; ++k) d.pc.ombre[k] = static_cast<float>((c[k] / 255.0) / std::max(c0[k] / 255.0, 1e-4));
                    const float mx = std::max({d.pc.ombre[0], d.pc.ombre[1], d.pc.ombre[2], 1e-6f});
                    for (int k = 0; k < 3; ++k) d.pc.ombre[k] /= mx;
                    d.pc.ombre[3] = -2.0f;      // drapeau : la carte, teintée
                    const double t = b.lifeTeff / rayon_etoile::kTsoleil;
                    d.pc.soleil[3] = static_cast<float>(-kSunGain * std::clamp(t * t * t * t, 0.08, 16.0));
                }
            } else {
                const Vec3 toSun = unit(Vec3{-p.x, -p.y, -p.z});
                d.pc.soleil[0] = static_cast<float>(toSun.x);
                d.pc.soleil[1] = static_cast<float>(toSun.y);
                d.pc.soleil[2] = static_cast<float>(toSun.z);
                if (naif == eph::kEarth && textures_[kNightMap].ready) {
                    d.pc.rot2[3] = 1.0f;
                    d.pc.ombre2[1] = kNightGain;
                }
                // Éclipses : parmi la planète de cet astre et ses lunes, celui qui est le mieux aligné devant le Soleil.
                const double radius = rEqKm / kLyInKm, sunDist = std::sqrt(dot(p, p));
                d.pc.ombre2[0] = static_cast<float>(std::asin(std::min(1.0, (sim.bodies[0].lifeOn ? sim.bodies[0].lifeRadiusKm : 695700.0) / kLyInKm / sunDist)));
                double best = 1e300;
                for (int j = 0; j < static_cast<int>(sim.bodies.size()); ++j) {
                    const Body& o = sim.bodies[static_cast<size_t>(j)];
                    if (j == i || o.kind != Kind::Planet || !sim.visible(j) || o.radiusKm <= 0) continue;
                    if (o.parent != i && b.parent != j && !(b.parent > 0 && o.parent == b.parent)) continue;      // lune, planète, ou lune sœur
                    const Vec3 v = sim.position(j) - p;
                    const double along = dot(v, toSun);
                    if (along <= 0) continue;
                    const Vec3 perp{v.x - along * toSun.x, v.y - along * toSun.y, v.z - along * toSun.z};
                    const double miss = std::sqrt(dot(perp, perp)) - o.radiusKm / kLyInKm - radius;      // écart à l'alignement, en longueur
                    if (miss < best && miss < 4.0 * radius) {
                        best = miss;
                        d.pc.ombre[0] = static_cast<float>(v.x / radius);
                        d.pc.ombre[1] = static_cast<float>(v.y / radius);
                        d.pc.ombre[2] = static_cast<float>(v.z / radius);
                        d.pc.ombre[3] = static_cast<float>(o.radiusKm / rEqKm);
                    }
                }
            }
            // Rectangle de l'écran qui contient le disque (+ anneaux ou fine couronne stellaire).
            const double cx = (dot(c, cam.right) / (z * cam.tanHalf * cam.aspect) * 0.5 + 0.5) * width, cy = (-dot(c, cam.up) / (z * cam.tanHalf) * 0.5 + 0.5) * height;
            const double tx = (cx / width * 2.0 - 1.0) * cam.tanHalf * cam.aspect, ty = (cy / height * 2.0 - 1.0) * cam.tanHalf;
            const double extScale = ringed ? ringOutR : (b.kind == Kind::Sun || star ? 1.16 : 1.04);
            const double rpx = rho / pixel * 1.15 * (1.0 + tx * tx + ty * ty) * extScale + 4;
            const double x0 = std::clamp(cx - rpx, 0.0, static_cast<double>(width)), x1 = std::clamp(cx + rpx, 0.0, static_cast<double>(width));
            const double y0 = std::clamp(cy - rpx, 0.0, static_cast<double>(height)), y1 = std::clamp(cy + rpx, 0.0, static_cast<double>(height));
            if (x1 - x0 < 1 || y1 - y0 < 1) continue;
            d.scissor = {{static_cast<int32_t>(x0), static_cast<int32_t>(y0)}, {static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0)}};
            draws_.push_back(d);
            asSphere[static_cast<size_t>(i)] = true;
        }
        std::sort(draws_.begin(), draws_.end(), [](const Draw& a, const Draw& b) { return a.dist > b.dist; });
    }

    // Ajoute des exoplanètes proches comme vraies sphères 3D opaques éclairées par leur étoile hôte
    // (surfaces non cartographiées : modèle visuel selon rayon et température d'équilibre Teq).
    void addExoplanets(const Sim& sim, const Camera& cam, uint32_t width, uint32_t height, const std::vector<ExoSphere>& exos) {
        (void)sim;
        if (exos.empty() || !neutral_.ready) return;
        const double pixel = 2.0 * cam.tanHalf / height;
        bool added = false;
        for (const ExoSphere& ex : exos) {
            if (ex.radiusKm <= 0.0) continue;
            const Vec3 c = ex.posWorld - cam.pos;
            const double dist = std::sqrt(dot(c, c)), z = dot(c, cam.fwd);
            if (dist <= 0.0 || z <= 0.0) continue;
            const double rho = (ex.radiusKm / kLyInKm) / dist;
            if (rho >= 0.995 || rho / pixel < 1.2) continue;
            const Vec3 u = unit(c);
            const Vec3 toStar = unit(ex.starWorld - ex.posWorld);
            const double rEarth = ex.radiusKm / 6371.0;
            // Classification physique simple (Fulton et al. 2017 / Chen & Kipping 2017) : teinte linéaire de secours (non cartographiée).
            int exoMode = 10;      // 10 rocheuse, 11 tempérée/océan, 12 mini-Neptune/glace, 13 géante gazeuse / Jupiter chaud
            float tr = 0.56f, tg = 0.46f, tb = 0.38f;
            if (rEarth >= 6.0) {
                exoMode = 13;
                if (ex.teqK > 1100.0) { tr = 0.72f; tg = 0.38f; tb = 0.24f; }
                else { tr = 0.78f; tg = 0.68f; tb = 0.52f; }
            } else if (rEarth >= 2.0) {
                exoMode = 12;
                tr = 0.34f; tg = 0.62f; tb = 0.86f;
            } else if (ex.teqK >= 220.0 && ex.teqK <= 350.0) {
                exoMode = 11;
                tr = 0.26f; tg = 0.52f; tb = 0.78f;
            } else if (ex.teqK > 800.0) {
                exoMode = 10;
                tr = 0.44f; tg = 0.28f; tb = 0.22f;
            }
            const float seedF = static_cast<float>(ex.seed & 1023u) * 0.01f;
            Draw d{};
            d.map = kNeutralMap;
            d.dist = dist;
            d.pc = SpherePush{{static_cast<float>(u.x), static_cast<float>(u.y), static_cast<float>(u.z), static_cast<float>(rho)},
                              {static_cast<float>(cam.right.x), static_cast<float>(cam.right.y), static_cast<float>(cam.right.z), static_cast<float>(cam.tanHalf * cam.aspect)},
                              {static_cast<float>(cam.up.x), static_cast<float>(cam.up.y), static_cast<float>(cam.up.z), static_cast<float>(cam.tanHalf)},
                              {static_cast<float>(cam.fwd.x), static_cast<float>(cam.fwd.y), static_cast<float>(cam.fwd.z), static_cast<float>(pixel)},
                              {static_cast<float>(toStar.x), static_cast<float>(toStar.y), static_cast<float>(toStar.z), kSurfaceGain},
                              {1, 0, 0, 0},
                              {0, 1, 0, 0},
                              {0, 0, 1, 0},
                              {tr, tg, tb, -3.0f},      // drapeau -3 : exoplanète procédurale éclairée par son étoile hôte
                              {seedF, static_cast<float>(std::clamp(ex.teqK / 1000.0, 0.05, 5.0)), 0.0f, static_cast<float>(exoMode)}};
            const double cx = (dot(c, cam.right) / (z * cam.tanHalf * cam.aspect) * 0.5 + 0.5) * width;
            const double cy = (-dot(c, cam.up) / (z * cam.tanHalf) * 0.5 + 0.5) * height;
            const double tx = (cx / width * 2.0 - 1.0) * cam.tanHalf * cam.aspect, ty = (cy / height * 2.0 - 1.0) * cam.tanHalf;
            const double rpx = rho / pixel * 1.18 * (1.0 + tx * tx + ty * ty) + 4;
            const double x0 = std::clamp(cx - rpx, 0.0, static_cast<double>(width)), x1 = std::clamp(cx + rpx, 0.0, static_cast<double>(width));
            const double y0 = std::clamp(cy - rpx, 0.0, static_cast<double>(height)), y1 = std::clamp(cy + rpx, 0.0, static_cast<double>(height));
            if (x1 - x0 < 1 || y1 - y0 < 1) continue;
            d.scissor = {{static_cast<int32_t>(x0), static_cast<int32_t>(y0)}, {static_cast<uint32_t>(x1 - x0), static_cast<uint32_t>(y1 - y0)}};
            draws_.push_back(d);
            added = true;
        }
        if (added) std::sort(draws_.begin(), draws_.end(), [](const Draw& a, const Draw& b) { return a.dist > b.dist; });
    }

    // À appeler dans la passe en grande dynamique, après les étoiles.
    void draw(VkCommandBuffer cmd, uint32_t width, uint32_t height) const {
        if (draws_.empty()) return;
        const VkViewport vp{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        for (const Draw& d : draws_) {
            vkCmdSetScissor(cmd, 0, 1, &d.scissor);
            const VkDescriptorSet set = d.map == kNeutralMap ? neutral_.set : textures_[d.map].set;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(SpherePush), &d.pc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
    }

    void release(const Gpu& g) {
        stop_ = true;
        if (loader_.joinable()) loader_.join();
        for (auto& d : decoded_) stbi_image_free(d.pixels);
        if (neutral_.ready) {
            vkDestroyImageView(g.dev, neutral_.view, nullptr);
            vkDestroyImage(g.dev, neutral_.image, nullptr);
            vkFreeMemory(g.dev, neutral_.mem, nullptr);
        }
        for (auto& t : textures_) {
            if (!t.ready) continue;
            vkDestroyImageView(g.dev, t.view, nullptr);
            vkDestroyImage(g.dev, t.image, nullptr);
            vkFreeMemory(g.dev, t.mem, nullptr);
        }
        vkDestroyPipeline(g.dev, pipeline_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyShaderModule(g.dev, vs_, nullptr);
        vkDestroyShaderModule(g.dev, fs_, nullptr);
        vkDestroyDescriptorPool(g.dev, pool_, nullptr);
        vkDestroyDescriptorSetLayout(g.dev, setLayout_, nullptr);
        vkDestroySampler(g.dev, sampler_, nullptr);
    }

private:
    // Réglage d'exposition des surfaces : choisi pour que le côté jour soit lisible à l'écran. En vraie lumière, une
    // planète proche serait des milliers de fois plus brillante que les étoiles et l'image serait blanche.
    static constexpr float kSurfaceGain = 2.6f, kSunGain = 9.0f;
    // Les lumières de nuit sont, en vrai, des dizaines de milliers de fois plus faibles que le côté jour : cet éclat est
    // un réglage d'affichage pour qu'elles se voient.
    static constexpr float kNightGain = 1.6f;

    struct Texture {
        VkImage image{};
        VkDeviceMemory mem{};
        VkImageView view{};
        VkDescriptorSet set{};
        bool ready = false;
    };
    struct Decoded {
        int index, w, h;
        unsigned char* pixels;
    };
    struct Draw {
        int map;
        double dist;
        SpherePush pc;
        VkRect2D scissor;
    };

    VkSampler sampler_{};
    VkDescriptorSetLayout setLayout_{};
    VkDescriptorPool pool_{};
    VkPipelineLayout layout_{};
    VkPipeline pipeline_{};
    VkShaderModule vs_{}, fs_{};
    static constexpr int kNeutralMap = kSphereMapCount;
    Texture textures_[kSphereMapCount];
    Texture neutral_;
    std::vector<Draw> draws_;
    std::thread loader_;
    std::mutex mutex_;
    std::vector<Decoded> decoded_;
    std::atomic<bool> stop_{false};
};

}  // namespace univers