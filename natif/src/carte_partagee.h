// Carte graphique partagée avec un autre calcul (28/11/2026 : avec le calcul du film en route, 96 % de la carte et 14,7 Go
// sur 16, l'appli tombait à 1 ou 2 images par seconde).
//
// Mesuré ce jour-là (fenêtre cachée, 1 000 al du Soleil, film en route) : chaque étape de l'image prend 20 à 50 fois plus
// longtemps que carte libre ; la file Vulkan en priorité haute (VK_KHR_global_priority) est refusée par le pilote.
//
// Ce module :
//  1. demande à Windows une priorité de passage plus haute pour l'appli sur la carte (D3DKMTSetProcessSchedulingPriorityClass,
//     sur l'appli elle-même ; le calcul n'est pas touché) ;
//  2. regarde toutes les 2 secondes la mémoire de la carte prise par les AUTRES programmes (NVML, bibliothèque du pilote
//     NVIDIA, moins ce que l'appli elle-même occupe, VK_EXT_memory_budget) : au-delà de kOnGo, « mode léger » (moins de
//     travail par image), retiré sous kOffGo. UNIVERS_LEGER=oui / non le force.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>

#include "commun.h"

namespace univers {

class CartePartagee {
public:
    static constexpr double kOnGo = 4.0, kOffGo = 3.0;      // mémoire prise par les autres programmes : mode léger au-dessus de 4 Go
    bool light = false;           // mode léger en cours
    double othersGo = -1;         // dernière mesure (Go) ; -1 : inconnue
    std::string priority = "inconnue";

    void init(const Gpu& g) {
        pd_ = g.pd;
        budget_ = g.memoryBudget;
        // 1. Priorité de passage de l'appli sur la carte (gdi32.dll). Haute, sinon au-dessus de la normale.
        using SetPrio = long(__stdcall*)(HANDLE, int);
        if (HMODULE gdi = GetModuleHandleA("gdi32.dll"))
            if (auto f = reinterpret_cast<SetPrio>(reinterpret_cast<void*>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass")))) {
                const char* env = std::getenv("UNIVERS_PRIORITE");
                if (env && std::string(env) == "normale") priority = "normale (demandée)";
                else if (f(GetCurrentProcess(), 4) == 0) priority = "haute";      // D3DKMT_SCHEDULINGPRIORITYCLASS_HIGH
                else if (f(GetCurrentProcess(), 3) == 0) priority = "au-dessus de la normale";
                else priority = "normale (refusée)";
            }
        // 2. NVML (nvml.dll, installée avec le pilote NVIDIA) : mémoire occupée sur la carte, tous programmes confondus.
        if (HMODULE nv = LoadLibraryA("nvml.dll")) {
            auto initNv = reinterpret_cast<int (*)()>(reinterpret_cast<void*>(GetProcAddress(nv, "nvmlInit_v2")));
            auto byIndex = reinterpret_cast<int (*)(unsigned, void**)>(reinterpret_cast<void*>(GetProcAddress(nv, "nvmlDeviceGetHandleByIndex_v2")));
            memInfo_ = reinterpret_cast<int (*)(void*, NvMem*)>(reinterpret_cast<void*>(GetProcAddress(nv, "nvmlDeviceGetMemoryInfo")));
            if (initNv && byIndex && memInfo_ && initNv() == 0 && byIndex(0, &dev_) == 0) nvOk_ = true;
        }
        const char* force = std::getenv("UNIVERS_LEGER");
        if (force) {
            forced_ = true;
            light = std::string(force) == "oui";
        }
        std::printf("carte partagee : priorite %s ; mesure de la memoire des autres programmes : %s%s\n", priority.c_str(), nvOk_ ? "oui" : "non",
                    forced_ ? (light ? " ; mode leger force" : " ; mode leger interdit") : "");
    }

    // À appeler régulièrement (toutes les 2 s) : rend true si le mode a changé.
    bool update() {
        if (!nvOk_ || !budget_) return false;
        NvMem m{};
        if (memInfo_(dev_, &m) != 0) return false;
        const double own = ownBytes();
        othersGo = (static_cast<double>(m.used) - own) / 1.0e9;
        if (forced_) return false;
        const bool want = light ? othersGo > kOffGo : othersGo > kOnGo;
        if (want == light) return false;
        light = want;
        return true;
    }

private:
    struct NvMem {
        unsigned long long total, free, used;
    };
    VkPhysicalDevice pd_{};
    void* dev_ = nullptr;
    int (*memInfo_)(void*, NvMem*) = nullptr;
    bool nvOk_ = false, forced_ = false, budget_ = false;

    // Mémoire de la carte occupée par l'appli (VK_EXT_memory_budget, tas de la carte).
    double ownBytes() const {
        VkPhysicalDeviceMemoryBudgetPropertiesEXT b{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
        VkPhysicalDeviceMemoryProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &b};
        vkGetPhysicalDeviceMemoryProperties2(pd_, &p);
        double s = 0;
        for (uint32_t i = 0; i < p.memoryProperties.memoryHeapCount; ++i)
            if (p.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) s += static_cast<double>(b.heapUsage[i]);
        return s;
    }
};

}  // namespace univers
