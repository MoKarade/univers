// Appli PC « Univers » : le film du Groupe local au FORMAT 3 (natif/physique/film_v3.h) relu SUR LA CARTE GRAPHIQUE, à la
// date exacte de chaque image affichée. Même partage que film_carte.h (format 2) : les images brutes vont sur la carte
// dans des cases, des fils à part lisent d'avance dans le sens du temps, et un petit calcul (shaders/film_etat_v3.comp)
// écrit l'état de chaque étoile dans le tampon que gaia.vert lit.
//
// Ce qui change avec le format 3 :
//   - une image P (tous les traceurs, toutes les 20 Ma) ne se lit que pour la tranche de ces galaxies ;
//   - les traceurs qui tournent vite ont des images à eux entre deux dates P (classes C, M, L : tous les 2, 4, 10 Ma). Pour
//     chaque classe, on ne lit que la tranche de ses traceurs qui sont des étoiles de ces galaxies (les fichiers des classes
//     sont rangés dans l'ordre du film) ;
//   - chaque traceur a ses deux images voisines (dates P, ou dates P et de sa classe) : Hermite sur ces deux images, avec
//     les vitesses écrites, comme FilmV3::etats. Les quatre familles (P seuls, C, M, L) ont chacune leur paire d'images.
// Une case par image et par famille : P, C, M et L ont leurs propres cases (tailles différentes).
#pragma once
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "film_etoiles.h"
#include "gaia_orbites.h"

namespace univers {

class FilmGpuV3 {
public:
    using Film = phys::film::FilmV3;
    static constexpr int kFam = 4;                          // 0 : P seuls ; 1 : C ; 2 : M ; 3 : L
    static constexpr int kSlots[kFam] = {6, 12, 10, 8};    // cases par famille : 2 images voulues + celles lues d'avance
    static constexpr int kMaxSlots = 12;
    static constexpr int kMaxAhead = 10;
    static constexpr double kAheadSeconds = 0.6;
    static constexpr int kWorkers = 4;
    static constexpr int kPStaging = 6;
    bool ok = false;
    long uploads = 0;

    bool create(const Gpu& g, FilmStars& fs, GaiaOrbits& orb) {
        if (!fs.ready || !fs.v3 || orb.count != fs.ordre.size() + 1) return false;
        const Film& f = fs.film3;
        n_ = static_cast<uint32_t>(fs.ordre.size());
        base_ = fs.base();
        total_[0] = f.traceursP();
        lo_[0] = base_; hi_[0] = base_ + n_;
        const auto& cl = f.classes();
        const auto& rc = f.rangsDansClasse();
        const Film::Famille fam[kFam] = {Film::P, Film::C, Film::M, Film::L};
        for (int k = 1; k < kFam; ++k) {
            total_[k] = f.traceursClasse(fam[k]);
            uint64_t lo = UINT64_MAX, hi = 0;
            for (uint64_t i = base_; i < base_ + n_; ++i)
                if (cl[i] == fam[k]) { lo = std::min<uint64_t>(lo, rc[i]); hi = std::max<uint64_t>(hi, rc[i] + 1ull); }
            lo_[k] = hi ? lo : 0; hi_[k] = hi;
        }
        // Pour chaque étoile de l'appli : sa famille et son rang dans la tranche de sa classe.
        std::vector<uint32_t> info(n_);
        for (uint32_t s = 0; s < n_; ++s) {
            const uint64_t R = base_ + fs.ordre[s];
            int k = 0;
            for (int j = 1; j < kFam; ++j) if (cl[R] == fam[j]) k = j;
            const uint64_t idx = k ? rc[R] - lo_[k] : 0;
            if (idx >= (1u << 30)) return false;
            info[s] = static_cast<uint32_t>(k) << 30 | static_cast<uint32_t>(idx);
        }
        VkDeviceSize offK = 0, half = 0;
        for (int k = 0; k < kFam; ++k) {
            slotBytes_[k] = std::max<VkDeviceSize>(((hi_[k] - lo_[k]) * Film::kEnreg + 255) & ~VkDeviceSize(255), 256);
            if (k) { offK_[k] = offK; offK += slotBytes_[k] * kSlots[k]; }
            half += slotBytes_[k] * (k ? 2 : 1);
        }
        rawP_ = createBuffer(g, slotBytes_[0] * kSlots[0], VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        rawK_ = createBuffer(g, std::max<VkDeviceSize>(offK, 256), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ordre_ = uploadStorage(g, fs.ordre.data(), static_cast<VkDeviceSize>(n_) * 4);
        info_ = uploadStorage(g, info.data(), static_cast<VkDeviceSize>(n_) * 4);
        // Gain de lumière (revue F1) ; une valeur négative marque une étoile écartée (ignorer.bin) : lumière nulle.
        hasGain_ = fs.gain.size() == n_;
        std::vector<float> gain(n_, 1.0f);
        if (hasGain_) gain = fs.gain;
        if (fs.hidden.size() == n_)
            for (uint32_t s = 0; s < n_; ++s) if (fs.hidden[s]) gain[s] = -1.0f;
        gain_ = uploadStorage(g, gain.data(), static_cast<VkDeviceSize>(n_) * 4);
        // Zone d'envoi : deux jeux (la carte peut encore lire celui de l'image précédente), chacun assez grand pour une image P
        // de secours et deux images de chaque classe ; les images P normales passent directement par pStaging_.
        stagingHalf_ = half;
        staging_ = createBuffer(g, stagingHalf_ * 2, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkMapMemory(g.dev, staging_.mem, 0, VK_WHOLE_SIZE, 0, &stagingMap_), "film v3 sur la carte");
        for (PSlot& ps : pStaging_) {
            ps.buf = createBuffer(g, slotBytes_[0], VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            check(vkMapMemory(g.dev, ps.buf.mem, 0, VK_WHOLE_SIZE, 0, &ps.map), "film v3 P sur la carte");
            ps.state = PState::Free;
            ps.date = -1;
            ps.bytes = 0;
        }
        stateBuf_ = orb.state.buf;
        createPipeline(g, orb.state.buf);
        for (auto& sl : slot_) sl.fill(-1);
        for (auto& u : used_) u.fill(0);
        dossier_ = fs.dossier;
        for (std::thread& w : workers_) w = std::thread([this] { work(); });
        std::printf("film v3 sur la carte : %u etoiles (rangs %llu a %llu) ; classes C %llu, M %llu, L %llu ; cases %.0f Mo\n", n_,
                    static_cast<unsigned long long>(base_), static_cast<unsigned long long>(base_ + n_), static_cast<unsigned long long>(hi_[1] - lo_[1]),
                    static_cast<unsigned long long>(hi_[2] - lo_[2]), static_cast<unsigned long long>(hi_[3] - lo_[3]),
                    static_cast<double>(slotBytes_[0] * kSlots[0] + offK) / 1.0e6);
        ok = true;
        return true;
    }

    bool update(const Gpu& g, FilmStars& fs, GaiaOrbits& orb, double tGa, int dir, double gaPerSecond, phys::Vec3 sun, phys::Vec3 sunVel, double gaiaOff, long step,
                bool allowAhead = true) {
        if (!ok) return false;
        {
            bool freed = false;
            {
                std::lock_guard<std::mutex> l(m_);
                freed = freeInFlightPLocked(stagingSet_);
            }
            if (freed) cv_.notify_all();
        }
        const Film& f = fs.film3;
        const Film::Famille fam[kFam] = {Film::P, Film::C, Film::M, Film::L};
        Film::Noeuds nd[kFam];
        bool has[kFam] = {};
        for (int k = 0; k < kFam; ++k) {
            if (hi_[k] <= lo_[k]) continue;
            if (!f.noeudsDe(fam[k], tGa, nd[k])) return false;
            has[k] = true;
        }
        if (!has[0]) return false;
        // Images voulues : pour chaque famille, ses deux nœuds (une date P se lit dans la case P).
        Key want[kFam][2];
        std::vector<Key> wanted;
        for (int k = 0; k < kFam; ++k) {
            if (!has[k]) continue;
            want[k][0] = keyOf(f, k, nd[k].a);
            want[k][1] = keyOf(f, k, nd[k].b);
            for (const Key& x : want[k])
                if (std::find(wanted.begin(), wanted.end(), x) == wanted.end()) wanted.push_back(x);
        }
        // Lecture d'avance : dans le sens du temps, les dates suivantes de chaque famille (autant qu'en parcourt un quart de
        // seconde, au moins une, au plus kMaxAhead) ; à l'arrêt, une de chaque côté pour P.
        ahead_.clear();
        for (int k = 0; k < kFam; ++k) {
            if (!has[k]) continue;
            const uint32_t bit = k == 0 ? 1u : k == 1 ? 2u : k == 2 ? 8u : 16u;
            const double span = std::max(f.date(nd[k].b) - f.date(nd[k].a), 1.0e-6);
            const int m = dir == 0 ? (k == 0 ? 1 : 0) : std::clamp(static_cast<int>(std::ceil(gaPerSecond * kAheadSeconds / span)), 1, std::min(kMaxAhead, kSlots[k] - 2));
            for (int sens : {+1, -1}) {
                if (dir != 0 && sens != dir) continue;
                int d = sens > 0 ? nd[k].b : nd[k].a, got = 0;
                for (int j = d + sens; j >= 0 && j < f.dates() && got < m; j += sens)
                    if (f.famillesA(j) & bit) { ahead_.push_back({k, j}); ++got; }
            }
        }
        std::sort(ahead_.begin(), ahead_.end(), [&](const Key& x, const Key& y) {
            const double dx = f.date(x.date), dy = f.date(y.date);
            if (dx != dy) return dir >= 0 ? dx < dy : dx > dy;
            return x.k > y.k;      // mêmes dates : C/M/L avant P
        });
        {
            bool freed = false;
            {
                std::lock_guard<std::mutex> l(m_);
                for (PSlot& ps : pStaging_) {
                    if (ps.state != PState::Ready) continue;
                    const Key pk{0, ps.date};
                    if (!isAhead(pk) && std::find(wanted.begin(), wanted.end(), pk) == wanted.end()) {
                        ps.state = PState::Free;
                        ps.date = -1;
                        ps.bytes = 0;
                        freed = true;
                    }
                }
            }
            if (freed) cv_.notify_all();
        }
        const bool pTurn = allowAhead;
        requestAhead(true);
        ++clock_;
        // Images voulues absentes des cases : prises parmi pStaging_ (prêtes ou en cours de lecture), done_, ou lues tout de suite.
        const size_t nw = wanted.size();
        std::vector<std::vector<uint8_t>> img(nw);
        std::vector<int> directP(nw, -1);
        std::vector<size_t> directBytes(nw, 0);
        std::vector<std::future<bool>> reading(nw);
        std::vector<char> missing(nw, 0), readyP(nw, 0);
        for (size_t j = 0; j < nw; ++j) {
            if (find(wanted[j]) >= 0) continue;
            if (wanted[j].k == 0) {
                if (hasReadyP(wanted[j].date)) { readyP[j] = 1; continue; }
                waitFillingP(wanted[j].date);
                if (hasReadyP(wanted[j].date)) { readyP[j] = 1; continue; }
            }
            missing[j] = 1;
            if (!take(wanted[j], img[j])) {
                if (wanted[j].k == 0) {
                    const int ps = claimFreePSlot(wanted[j].date);
                    if (ps >= 0) {
                        directP[j] = ps;
                        reading[j] = std::async(std::launch::async, [this, ps, date = wanted[j].date, &directBytes, j] {
                            std::vector<uint8_t>& scratch = directScratch_[static_cast<size_t>(ps)];
                            if (scratch.size() < static_cast<size_t>(slotBytes_[0])) scratch.resize(static_cast<size_t>(slotBytes_[0]));
                            size_t outBytes = 0;
                            const bool good = readSliceInto(date, scratch.data(), scratch.size(), outBytes);
                            if (good && outBytes > 0)
                                std::memcpy(pStaging_[static_cast<size_t>(ps)].map, scratch.data(), outBytes);
                            directBytes[j] = outBytes;
                            return good;
                        });
                        continue;
                    }
                }
                reading[j] = std::async(std::launch::async, [this, &wanted, &img, j] { return readSlice(wanted[j], img[j]); });
            }
        }
        bool complete = true;
        for (size_t j = 0; j < nw; ++j) {
            if (!reading[j].valid()) continue;
            const bool okRead = reading[j].get();
            if (directP[j] >= 0) {
                const size_t ps = static_cast<size_t>(directP[j]);
                std::lock_guard<std::mutex> l(m_);
                if (okRead) {
                    pStaging_[ps].state = PState::Ready;
                    pStaging_[ps].bytes = static_cast<VkDeviceSize>(directBytes[j]);
                } else {
                    pStaging_[ps].state = PState::Free;
                    pStaging_[ps].date = -1;
                    pStaging_[ps].bytes = 0;
                }
                cv_.notify_all();
            }
            if (!okRead) complete = false;
        }
        if (!complete) {
            std::lock_guard<std::mutex> l(m_);
            for (size_t j = 0; j < nw; ++j) {
                if (!missing[j] || directP[j] >= 0 || img[j].empty()) continue;
                if (done_.find(wanted[j]) == done_.end()) done_[wanted[j]] = std::move(img[j]);
            }
            return false;
        }
        const auto slotSnap = slot_;
        const auto usedSnap = used_;
        const size_t copiesSnap = copies_.size();
        const size_t copiesKSnap = copiesK_.size();
        const size_t pCopiesSnap = pCopies_.size();
        const VkDeviceSize stagingUsedSnap = stagingUsed_;
        const bool copiedSnap = copied_;
        const long uploadsSnap = uploads;
        bool placedAll = true;
        for (size_t j = 0; j < nw; ++j) {
            if (readyP[j] || directP[j] >= 0) {
                if (!tryQueueReadyP(wanted[j].date, wanted, false)) { placedAll = false; break; }
            } else if (missing[j]) {
                if (place(g, wanted[j], img[j], wanted, false) < 0) { placedAll = false; break; }
            }
        }
        if (!placedAll) {
            slot_ = slotSnap;
            used_ = usedSnap;
            copies_.resize(copiesSnap);
            copiesK_.resize(copiesKSnap);
            if (pCopies_.size() > pCopiesSnap) {
                std::lock_guard<std::mutex> l(m_);
                for (size_t i = pCopiesSnap; i < pCopies_.size(); ++i) {
                    PSlot& ps = pStaging_[static_cast<size_t>(pCopies_[i].pSlot)];
                    if (ps.state == PState::Queued) ps.state = PState::Ready;
                }
            }
            pCopies_.resize(pCopiesSnap);
            stagingUsed_ = stagingUsedSnap;
            copied_ = copiedSnap;
            uploads = uploadsSnap;
            return false;
        }
        for (const Key& x : wanted) used_[static_cast<size_t>(x.k)][static_cast<size_t>(find(x))] = clock_;
        // Images lues d'avance : P directement via pStaging_ (sans copie CPU, 1 max en alternance), C/M/L via staging_.
        if (pTurn && pCopies_.empty()) {
            int bestPs = -1, bestDate = -1;
            {
                std::lock_guard<std::mutex> l(m_);
                for (int s = 0; s < kPStaging; ++s) {
                    const PSlot& ps = pStaging_[static_cast<size_t>(s)];
                    if (ps.state != PState::Ready) continue;
                    const Key pk{0, ps.date};
                    if (!isAhead(pk) || find(pk) >= 0) continue;
                    if (bestPs < 0 || (dir >= 0 ? f.date(ps.date) < f.date(bestDate) : f.date(ps.date) > f.date(bestDate))) {
                        bestPs = s;
                        bestDate = ps.date;
                    }
                }
            }
            if (bestPs >= 0) queuePSlot(bestPs, bestDate, wanted, true);
        }
        if (stagingUsed_ < (16ull << 20)) {
            for (int sent = 0; sent < 2; ++sent) {
                std::vector<uint8_t> pre;
                Key a{-1, -1};
                {
                    std::lock_guard<std::mutex> l(m_);
                    auto best = done_.end();
                    for (auto it = done_.begin(); it != done_.end();) {
                        const bool useful = isAhead(it->first) || std::find(wanted.begin(), wanted.end(), it->first) != wanted.end();
                        if (!useful) { it = done_.erase(it); continue; }
                        if (find(it->first) < 0 && it->first.k != 0 &&
                            (sent == 0 || stagingUsed_ + it->second.size() <= (16ull << 20))) {
                            if (best == done_.end() ||
                                (dir >= 0 ? f.date(it->first.date) < f.date(best->first.date) : f.date(it->first.date) > f.date(best->first.date)) ||
                                (it->first.date == best->first.date && it->first.k > best->first.k))
                                best = it;
                        }
                        ++it;
                    }
                    if (best != done_.end()) {
                        a = best->first;
                        pre = std::move(best->second);
                        done_.erase(best);
                    }
                }
                if (a.k < 0 || place(g, a, pre, wanted, true) < 0) break;
                if (stagingUsed_ >= (16ull << 20)) break;
            }
        }
        Push p{};
        for (int k = 0; k < kFam; ++k) {
            if (!has[k]) continue;
            for (int e = 0; e < 2; ++e) {
                const Key& x = want[k][e];
                const uint32_t off = static_cast<uint32_t>(((x.k ? offK_[x.k] : 0) + static_cast<VkDeviceSize>(find(x)) * slotBytes_[x.k]) / 4);
                (e ? p.offB : p.offA)[k] = off;
                if (x.k == 0) p.flags |= 1u << (2 * k + e);
            }
            p.h[k] = static_cast<float>(nd[k].h);
            p.u[k] = static_cast<float>(nd[k].u);
        }
        p.sunP[0] = static_cast<float>(sun.x); p.sunP[1] = static_cast<float>(sun.y); p.sunP[2] = static_cast<float>(sun.z); p.sunP[3] = 1.0f;
        p.sunV[0] = static_cast<float>(sunVel.x); p.sunV[1] = static_cast<float>(sunVel.y); p.sunV[2] = static_cast<float>(sunVel.z);
        p.n = n_;
        p.gaiaOff = static_cast<float>(gaiaOff);
        p.hasGain = hasGain_ ? 1u : 0u;
        const bool same = lastValid_ && copies_.empty() && pCopies_.empty() && copiesK_.empty() && std::memcmp(&p, &push_, sizeof(Push)) == 0;
        push_ = p;
        hasDispatch_ = !same;
        ledThisFrame_ = true;
        orb.markExternalExact(step);
        return true;
    }

    // Comme FilmGpu::record : envois en attente, puis calcul des états, avec leurs barrières.
    void record(VkCommandBuffer cmd) {
        if (!ok) return;
        {
            bool freed = false;
            {
                std::lock_guard<std::mutex> l(m_);
                freed = freeInFlightPLocked(stagingSet_);
            }
            if (freed) cv_.notify_all();
        }
        if (copied_) {
            VkMemoryBarrier pre{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            pre.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            pre.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &pre, 0, nullptr, 0, nullptr);
        }
        if (!copies_.empty()) {
            vkCmdCopyBuffer(cmd, staging_.buf, rawP_.buf, static_cast<uint32_t>(copies_.size()), copies_.data());
            copies_.clear();
        }
        if (!pCopies_.empty()) {
            for (const PCopy& pc : pCopies_)
                vkCmdCopyBuffer(cmd, pStaging_[static_cast<size_t>(pc.pSlot)].buf.buf, rawP_.buf, 1, &pc.region);
            const PState inFlight = stagingSet_ == 0 ? PState::InFlight0 : PState::InFlight1;
            {
                std::lock_guard<std::mutex> l(m_);
                for (const PCopy& pc : pCopies_)
                    pStaging_[static_cast<size_t>(pc.pSlot)].state = inFlight;
            }
            pCopies_.clear();
        }
        if (!copiesK_.empty()) {
            vkCmdCopyBuffer(cmd, staging_.buf, rawK_.buf, static_cast<uint32_t>(copiesK_.size()), copiesK_.data());
            copiesK_.clear();
        }
        if (copied_) {
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
            copied_ = false;
        }
        stagingUsed_ = 0;
        stagingSet_ = 1 - stagingSet_;
        lastValid_ = ledThisFrame_;
        ledThisFrame_ = false;
        if (!hasDispatch_) return;
        hasDispatch_ = false;
        VkBufferMemoryBarrier preState{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        preState.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        preState.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        preState.srcQueueFamilyIndex = preState.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        preState.buffer = stateBuf_;
        preState.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1, &preState, 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &set_, 0, nullptr);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push_), &push_);
        vkCmdDispatch(cmd, (n_ + 1 + 255) / 256, 1, 1);
        VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.buffer = stateBuf_;
        b.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 1, &b, 0, nullptr);
    }

    void release(const Gpu& g) {
        if (!ok) return;
        {
            std::lock_guard<std::mutex> l(m_);
            stop_ = true;
        }
        cv_.notify_all();
        for (std::thread& w : workers_)
            if (w.joinable()) w.join();
        for (PSlot& ps : pStaging_) {
            if (ps.map) vkUnmapMemory(g.dev, ps.buf.mem);
            ps.map = nullptr;
            destroy(g, ps.buf);
        }
        vkUnmapMemory(g.dev, staging_.mem);
        destroy(g, staging_);
        destroy(g, rawP_);
        destroy(g, rawK_);
        destroy(g, ordre_);
        destroy(g, info_);
        destroy(g, gain_);
        vkDestroyPipeline(g.dev, pipe_, nullptr);
        vkDestroyPipelineLayout(g.dev, layout_, nullptr);
        vkDestroyDescriptorPool(g.dev, pool_, nullptr);
        vkDestroyDescriptorSetLayout(g.dev, setLayout_, nullptr);
        vkDestroyShaderModule(g.dev, cs_, nullptr);
        ok = false;
    }

private:
    struct Key {
        int k = -1, date = -1;      // famille de la case (0 : P) et date dans le film
        bool operator==(const Key& o) const { return k == o.k && date == o.date; }
        bool operator<(const Key& o) const { return k != o.k ? k < o.k : date < o.date; }
    };
    struct Push {
        uint32_t offA[4], offB[4];
        float h[4], u[4], sunP[4], sunV[4];
        uint32_t flags, n;
        float gaiaOff;
        uint32_t hasGain;
    };
    static_assert(sizeof(Push) == 112, "film_etat_v3.comp : constantes de 112 octets");
    enum class PState { Free, Filling, Ready, Queued, InFlight0, InFlight1 };
    struct PSlot {
        Buffer buf{};
        void* map = nullptr;
        PState state = PState::Free;
        int date = -1;
        VkDeviceSize bytes = 0;
    };
    struct PCopy {
        int pSlot = -1;
        VkBufferCopy region{};
    };

    uint32_t n_ = 0;
    uint64_t base_ = 0;
    std::array<uint64_t, kFam> lo_{}, hi_{}, total_{};      // tranche lue de chaque fichier (P : étoiles de ces galaxies)
    std::array<VkDeviceSize, kFam> slotBytes_{}, offK_{};
    VkDeviceSize stagingHalf_ = 0, stagingUsed_ = 0;
    int stagingSet_ = 0;
    bool hasGain_ = false, copied_ = false;
    Buffer rawP_{}, rawK_{}, ordre_{}, info_{}, gain_{}, staging_{};
    std::array<PSlot, kPStaging> pStaging_{};
    std::array<std::vector<uint8_t>, kPStaging> directScratch_{};
    VkBuffer stateBuf_ = VK_NULL_HANDLE;
    Push push_{};
    bool hasDispatch_ = false, lastValid_ = false, ledThisFrame_ = false;
    std::vector<VkBufferCopy> copies_, copiesK_;
    std::vector<PCopy> pCopies_;
    void* stagingMap_ = nullptr;
    std::array<std::array<int, kMaxSlots>, kFam> slot_{};      // date dans chaque case (-1 : vide)
    std::array<std::array<long, kMaxSlots>, kFam> used_{};
    long clock_ = 0;
    std::vector<Key> ahead_, aheadSnapshot_;
    VkPipeline pipe_{};
    VkPipelineLayout layout_{};
    VkDescriptorSetLayout setLayout_{};
    VkDescriptorPool pool_{};
    VkDescriptorSet set_{};
    VkShaderModule cs_{};

    std::string dossier_;
    std::array<std::thread, kWorkers> workers_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Key> asked_;
    std::map<Key, std::vector<uint8_t>> done_;
    std::set<Key> reading_;
    bool stop_ = false;

    static Key keyOf(const Film& f, int k, int date) { return f.estDateP(date) ? Key{0, date} : Key{k, date}; }
    int find(const Key& x) const {
        for (int s = 0; s < kSlots[x.k]; ++s)
            if (slot_[static_cast<size_t>(x.k)][static_cast<size_t>(s)] == x.date) return s;
        return -1;
    }
    bool isAhead(const Key& x) const { return std::find(ahead_.begin(), ahead_.end(), x) != ahead_.end(); }
    bool isAheadLocked(const Key& x) const { return std::find(aheadSnapshot_.begin(), aheadSnapshot_.end(), x) != aheadSnapshot_.end(); }
    bool freeInFlightPLocked(int setIdx) {
        const PState target = setIdx == 0 ? PState::InFlight0 : PState::InFlight1;
        bool freed = false;
        for (PSlot& ps : pStaging_) {
            if (ps.state == target) {
                ps.state = PState::Free;
                ps.date = -1;
                ps.bytes = 0;
                freed = true;
            }
        }
        return freed;
    }
    bool hasActivePSlotLocked(int date) const {
        for (const PSlot& ps : pStaging_)
            if ((ps.state == PState::Filling || ps.state == PState::Ready || ps.state == PState::Queued) && ps.date == date) return true;
        return false;
    }
    int findFreePSlotLocked() const {
        for (int s = 0; s < kPStaging; ++s)
            if (pStaging_[static_cast<size_t>(s)].state == PState::Free) return s;
        return -1;
    }
    int claimFreePSlot(int date) {
        std::lock_guard<std::mutex> l(m_);
        const int s = findFreePSlotLocked();
        if (s >= 0) {
            PSlot& ps = pStaging_[static_cast<size_t>(s)];
            ps.state = PState::Filling;
            ps.date = date;
            ps.bytes = 0;
            return s;
        }
        return -1;
    }
    void waitFillingP(int date) {
        std::unique_lock<std::mutex> l(m_);
        cv_.wait(l, [this, date] {
            for (const PSlot& ps : pStaging_)
                if (ps.state == PState::Filling && ps.date == date) return false;
            return true;
        });
    }
    int chooseSlot(size_t k, const std::vector<Key>& wanted, bool forAhead) const {
        int best = -1;
        long bestKey = 0;
        for (int s = 0; s < kSlots[k]; ++s) {
            const int h = slot_[k][static_cast<size_t>(s)];
            const Key hk{static_cast<int>(k), h};
            if (h >= 0 && std::find(wanted.begin(), wanted.end(), hk) != wanted.end()) continue;
            const bool aheadImage = h >= 0 && isAhead(hk);
            if (forAhead && aheadImage) continue;
            const long key = h < 0 ? LONG_MIN : !aheadImage ? LONG_MIN / 2 + used_[k][static_cast<size_t>(s)] : used_[k][static_cast<size_t>(s)];
            if (best < 0 || key < bestKey) { best = s; bestKey = key; }
        }
        return best;
    }
    bool queuePSlot(int pSlot, int date, const std::vector<Key>& wanted, bool forAhead) {
        const int best = chooseSlot(0, wanted, forAhead);
        if (best < 0) return false;
        VkDeviceSize bytes = 0;
        {
            std::lock_guard<std::mutex> l(m_);
            PSlot& ps = pStaging_[static_cast<size_t>(pSlot)];
            if (ps.state != PState::Ready || ps.date != date) return false;
            bytes = (ps.bytes + 3) & ~VkDeviceSize(3);
            ps.state = PState::Queued;
        }
        const VkDeviceSize dst = static_cast<VkDeviceSize>(best) * slotBytes_[0];
        pCopies_.push_back({pSlot, VkBufferCopy{0, dst, bytes}});
        copied_ = true;
        slot_[0][static_cast<size_t>(best)] = date;
        used_[0][static_cast<size_t>(best)] = clock_;
        ++uploads;
        return true;
    }
    bool hasReadyP(int date) {
        std::lock_guard<std::mutex> l(m_);
        for (const PSlot& ps : pStaging_)
            if (ps.state == PState::Ready && ps.date == date) return true;
        return false;
    }
    bool tryQueueReadyP(int date, const std::vector<Key>& wanted, bool forAhead) {
        int pSlot = -1;
        {
            std::lock_guard<std::mutex> l(m_);
            for (int s = 0; s < kPStaging; ++s) {
                const PSlot& ps = pStaging_[static_cast<size_t>(s)];
                if (ps.state == PState::Ready && ps.date == date) { pSlot = s; break; }
            }
        }
        return pSlot >= 0 && queuePSlot(pSlot, date, wanted, forAhead);
    }
    void requestAhead(bool allowNewP) {
        bool added = false;
        {
            std::lock_guard<std::mutex> l(m_);
            aheadSnapshot_ = ahead_;
            asked_.erase(std::remove_if(asked_.begin(), asked_.end(), [this](const Key& a) { return !isAhead(a); }), asked_.end());
            for (const Key& a : ahead_) {
                if (find(a) >= 0 || done_.count(a) || reading_.count(a) || std::find(asked_.begin(), asked_.end(), a) != asked_.end()) continue;
                if (a.k == 0 && (!allowNewP || hasActivePSlotLocked(a.date))) continue;
                asked_.push_back(a);
                added = true;
            }
        }
        if (added) cv_.notify_all();
    }
    bool take(const Key& x, std::vector<uint8_t>& out) {
        std::lock_guard<std::mutex> l(m_);
        auto it = done_.find(x);
        if (it == done_.end()) return false;
        out = std::move(it->second);
        done_.erase(it);
        return true;
    }
    // Tranche utile du fichier de l'image (P : ces galaxies ; classe : ses traceurs de ces galaxies). Fichier de taille
    // inattendue (en cours d'écriture, tronqué) : rien n'est lu.
    bool readSlice(const Key& x, std::vector<uint8_t>& out) const {
        static const char lettre[kFam] = {'p', 'c', 'm', 'l'};
        const size_t k = static_cast<size_t>(x.k);
        return Film::lireTranche(dossier_, lettre[k], x.date, lo_[k], hi_[k] - lo_[k], total_[k], out);
    }
    bool readSliceInto(int date, void* dst, size_t maxBytes, size_t& outBytes) const {
        return Film::lireTrancheDans(dossier_, 'p', date, lo_[0], hi_[0] - lo_[0], total_[0], dst, maxBytes, outBytes);
    }
    void work() {
        std::vector<uint8_t> scratch;
        for (;;) {
            Key x;
            int pSlot = -1;
            {
                std::unique_lock<std::mutex> l(m_);
                auto pickAsked = [&]() -> int {
                    const bool hasFreeP = findFreePSlotLocked() >= 0;
                    for (size_t idx = 0; idx < asked_.size(); ++idx) {
                        if (asked_[idx].k != 0 || hasFreeP) return static_cast<int>(idx);
                    }
                    return -1;
                };
                int pick = -1;
                cv_.wait(l, [&] {
                    if (stop_) return true;
                    pick = pickAsked();
                    return pick >= 0;
                });
                if (stop_) return;
                x = asked_[static_cast<size_t>(pick)];
                asked_.erase(asked_.begin() + pick);
                if (x.k == 0) {
                    if (hasActivePSlotLocked(x.date) || done_.count(x)) continue;
                    pSlot = findFreePSlotLocked();
                    if (pSlot >= 0) {
                        PSlot& ps = pStaging_[static_cast<size_t>(pSlot)];
                        ps.state = PState::Filling;
                        ps.date = x.date;
                        ps.bytes = 0;
                    }
                }
                reading_.insert(x);
            }
            if (pSlot >= 0) {
                if (scratch.size() < static_cast<size_t>(slotBytes_[0])) scratch.resize(static_cast<size_t>(slotBytes_[0]));
                size_t outBytes = 0;
                const bool good = readSliceInto(x.date, scratch.data(), scratch.size(), outBytes);
                if (good && outBytes > 0)
                    std::memcpy(pStaging_[static_cast<size_t>(pSlot)].map, scratch.data(), outBytes);
                {
                    std::lock_guard<std::mutex> l(m_);
                    reading_.erase(x);
                    PSlot& ps = pStaging_[static_cast<size_t>(pSlot)];
                    if (good) {
                        ps.state = PState::Ready;
                        ps.bytes = static_cast<VkDeviceSize>(outBytes);
                    } else {
                        ps.state = PState::Free;
                        ps.date = -1;
                        ps.bytes = 0;
                    }
                }
                cv_.notify_all();
                continue;
            }
            std::vector<uint8_t> img;
            const bool good = readSlice(x, img);
            std::lock_guard<std::mutex> l(m_);
            reading_.erase(x);
            if (!good) continue;
            done_[x] = std::move(img);
            while (done_.size() > 3u * kMaxAhead + 4u) {      // on garde la plus récente ; on jette une image qui ne sert plus
                auto loin = done_.begin();
                for (auto it = done_.begin(); it != done_.end(); ++it)
                    if (!isAheadLocked(it->first)) { loin = it; break; }
                done_.erase(loin);
            }
        }
    }
    // Case pour l'image x de sa famille : une case vide ; sinon une image qui ne sert plus (ni voulue ni lue d'avance), la
    // moins récemment utilisée ; sinon (image voulue seulement) une image lue d'avance, la moins récente. Rend -1 sinon.
    int place(const Gpu& g, const Key& x, const std::vector<uint8_t>& img, const std::vector<Key>& wanted, bool forAhead) {
        const size_t k = static_cast<size_t>(x.k);
        const int best = chooseSlot(k, wanted, forAhead);
        if (best < 0) return -1;
        const VkDeviceSize bytes = (img.size() + 3) & ~VkDeviceSize(3);
        const VkDeviceSize dst = (k ? offK_[k] : 0) + static_cast<VkDeviceSize>(best) * slotBytes_[k];
        std::vector<VkBufferCopy>& copies = k ? copiesK_ : copies_;
        if (stagingUsed_ + bytes <= stagingHalf_) {
            const VkDeviceSize off = static_cast<VkDeviceSize>(stagingSet_) * stagingHalf_ + stagingUsed_;
            std::memcpy(static_cast<char*>(stagingMap_) + off, img.data(), img.size());
            copies.push_back({off, dst, bytes});
            stagingUsed_ += (bytes + 255) & ~VkDeviceSize(255);
            copied_ = true;
        } else if (forAhead) {
            return -1;
        } else {
            // Zone d'envoi pleine pour cette image : envois en attente faits tout de suite, puis celui-ci, avec attente.
            vkQueueWaitIdle(g.queue);
            flushNow(g);
            const VkDeviceSize off = static_cast<VkDeviceSize>(stagingSet_) * stagingHalf_;
            std::memcpy(static_cast<char*>(stagingMap_) + off, img.data(), img.size());
            VkCommandBuffer c = beginOnce(g);
            const VkBufferCopy region{off, dst, bytes};
            vkCmdCopyBuffer(c, staging_.buf, k ? rawK_.buf : rawP_.buf, 1, &region);
            endOnce(g, c);
        }
        slot_[k][static_cast<size_t>(best)] = x.date;
        used_[k][static_cast<size_t>(best)] = clock_;
        ++uploads;
        return best;
    }
    void flushNow(const Gpu& g) {
        if (copies_.empty() && pCopies_.empty() && copiesK_.empty()) return;
        VkCommandBuffer c = beginOnce(g);
        if (!copies_.empty()) vkCmdCopyBuffer(c, staging_.buf, rawP_.buf, static_cast<uint32_t>(copies_.size()), copies_.data());
        for (const PCopy& pc : pCopies_)
            vkCmdCopyBuffer(c, pStaging_[static_cast<size_t>(pc.pSlot)].buf.buf, rawP_.buf, 1, &pc.region);
        if (!copiesK_.empty()) vkCmdCopyBuffer(c, staging_.buf, rawK_.buf, static_cast<uint32_t>(copiesK_.size()), copiesK_.data());
        endOnce(g, c);
        if (!pCopies_.empty()) {
            {
                std::lock_guard<std::mutex> l(m_);
                for (const PCopy& pc : pCopies_) {
                    PSlot& ps = pStaging_[static_cast<size_t>(pc.pSlot)];
                    ps.state = PState::Free;
                    ps.date = -1;
                    ps.bytes = 0;
                }
            }
            pCopies_.clear();
            cv_.notify_all();
        }
        copies_.clear();
        copiesK_.clear();
        stagingUsed_ = 0;
    }
    static Buffer uploadStorage(const Gpu& g, const void* data, VkDeviceSize size) {
        Buffer staging = createBuffer(g, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* p = nullptr;
        check(vkMapMemory(g.dev, staging.mem, 0, size, 0, &p), "film v3 sur la carte");
        std::memcpy(p, data, size);
        vkUnmapMemory(g.dev, staging.mem);
        Buffer dst = createBuffer(g, size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkCommandBuffer c = beginOnce(g);
        const VkBufferCopy region{0, 0, size};
        vkCmdCopyBuffer(c, staging.buf, dst.buf, 1, &region);
        endOnce(g, c);
        destroy(g, staging);
        return dst;
    }
    void createPipeline(const Gpu& g, VkBuffer states) {
        constexpr uint32_t kB = 6;
        VkDescriptorSetLayoutBinding binds[kB];
        for (uint32_t i = 0; i < kB; ++i) binds[i] = {i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = kB;
        dl.pBindings = binds;
        check(vkCreateDescriptorSetLayout(g.dev, &dl, nullptr, &setLayout_), "agencement du film v3");
        const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kB};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets = 1;
        dp.poolSizeCount = 1;
        dp.pPoolSizes = &ps;
        check(vkCreateDescriptorPool(g.dev, &dp, nullptr, &pool_), "réserve du film v3");
        VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        da.descriptorPool = pool_;
        da.descriptorSetCount = 1;
        da.pSetLayouts = &setLayout_;
        check(vkAllocateDescriptorSets(g.dev, &da, &set_), "jeu du film v3");
        const VkDescriptorBufferInfo info[kB] = {{rawP_.buf, 0, VK_WHOLE_SIZE}, {rawK_.buf, 0, VK_WHOLE_SIZE}, {ordre_.buf, 0, VK_WHOLE_SIZE},
                                                 {info_.buf, 0, VK_WHOLE_SIZE}, {gain_.buf, 0, VK_WHOLE_SIZE}, {states, 0, VK_WHOLE_SIZE}};
        VkWriteDescriptorSet w[kB];
        for (uint32_t i = 0; i < kB; ++i) {
            w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w[i].dstSet = set_;
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[i].pBufferInfo = &info[i];
        }
        vkUpdateDescriptorSets(g.dev, kB, w, 0, nullptr);
        cs_ = shader(g, "film_etat_v3.comp.spv");
        const VkPushConstantRange pcr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount = 1;
        li.pSetLayouts = &setLayout_;
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pcr;
        check(vkCreatePipelineLayout(g.dev, &li, nullptr, &layout_), "agencement du calcul du film v3");
        VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cp.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = cs_;
        cp.stage.pName = "main";
        cp.layout = layout_;
        check(vkCreateComputePipelines(g.dev, VK_NULL_HANDLE, 1, &cp, nullptr, &pipe_), "calcul du film v3");
    }
};

}  // namespace univers