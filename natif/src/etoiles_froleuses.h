// Appli PC « Univers » : étoiles qui frôlent le Soleil à moins d'un parsec.
//
// Sources publiées, extraites de app/gen/data13.js (pipeline/build_enc.py) :
//   - 41 rencontres sans réserve de Bailer-Jones (2022, ApJL 935, L9 ; Gaia DR3, 61 étoiles < 1 pc dont 20 douteuses ou
//     binaires écartées ici) ;
//   - Étoile de Scholz (WISE 0720−0846) : Dupuy et al. (2019, AJ 158, 174).
// Statut : paramètres de passage calculés par intégration orbitale galactique à partir de l'astrométrie et des
// vitesses radiales mesurées (médianes et intervalles de confiance à 90 % : 5e–95e centiles).
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace univers {

struct PassingStar {
    const char* name;
    const char* gaiaId;         // identifiant Gaia DR3 (ou "scholz")
    int64_t catalogIdx;         // indice dans etoiles.bin (-1 si hors catalogue principal)
    double tYears;              // date du passage au plus près depuis J2000 (ans ; < 0 : passé, > 0 : futur)
    double t5Years, t95Years;   // intervalle de confiance 5 %–95 % (ans)
    double dPc;                 // distance minimale médiane (pc)
    double d5Pc, d95Pc;         // intervalle de confiance 5 %–95 % (pc)
    double vKms;                // vitesse relative au périhélie (km/s)
    const char* source;
};

constexpr double kPassingPcToAu = 206264.806247;
constexpr double kPassingPcToLy = 3.2615637769;

inline constexpr const char* kBailerJones2022 = "Bailer-Jones 2022 (ApJL 935, L9 ; Gaia DR3)";
inline constexpr const char* kDupuy2019 = "Dupuy et al. 2019 (AJ 158, 174)";

inline constexpr PassingStar kPassingStars[] = {
    {"Gliese 710", "4270814637616488064", 58966, +1292100.0, +1257100.0, +1334100.0, 0.0636, 0.0595, 0.0678, 14.43, kBailerJones2022},
    {"HD 7977", "510911618569239040", -1, -2761000.0, -2797900.0, -2719500.0, 0.0641, 0.0191, 0.1171, 26.77, kBailerJones2022},
    {"UCAC4 689-035468", "213090546082530816", -1, +8316400.0, +7874300.0, +8873600.0, 0.2482, 0.0716, 0.4848, 22.98, kBailerJones2022},
    {"Étoile de Scholz", "scholz", -1, -80500.0, -81650.0, -79350.0, 0.3331, 0.3171, 0.3490, 83.20, kDupuy2019},
    {"CD-25 8217", "5469802896279029504", -1, +11118700.0, +10280800.0, +12221800.0, 0.3483, 0.2487, 0.7277, 3.16, kBailerJones2022},
    {"Gaia DR3 3372104035275483392", "3372104035275483392", -1, +1706100.0, +1518400.0, +1981600.0, 0.3603, 0.2952, 0.4412, 47.65, kBailerJones2022},
    {"UCAC4 436-020327", "3106500096597409792", -1, -8694900.0, -9598500.0, -7822800.0, 0.3650, 0.0884, 1.0270, 36.18, kBailerJones2022},
    {"Gaia DR3 929788371508812288", "929788371508812288", -1, -364100.0, -384400.0, -342800.0, 0.4625, 0.4321, 0.4943, 195.27, kBailerJones2022},
    {"Gaia DR3 6913732624445112832", "6913732624445112832", -1, +2908100.0, +2782200.0, +3051200.0, 0.4641, 0.3145, 0.6271, 105.16, kBailerJones2022},
    {"UCAC4 311-264091", "6608946489396474752", -1, -2768000.0, -2818600.0, -2711700.0, 0.5544, 0.5182, 0.5926, 44.81, kBailerJones2022},
    {"LAMOST J045521.42+114441.2", "3295253979286613376", -1, +1687000.0, +1609700.0, +1782100.0, 0.5589, 0.5190, 0.6067, 61.77, kBailerJones2022},
    {"LSPM J2146+3813", "1952802469918554368", -1, +82500.0, +82300.0, +82800.0, 0.5677, 0.5658, 0.5698, 83.19, kBailerJones2022},
    {"UCAC4 076-006432", "5261593808165974784", -1, -895900.0, -907500.0, -882800.0, 0.5971, 0.5862, 0.6085, 71.11, kBailerJones2022},
    {"Gaia DR3 3054509410098672000", "3054509410098672000", -1, -556800.0, -561200.0, -551600.0, 0.6156, 0.6088, 0.6223, 70.34, kBailerJones2022},
    {"Gaia DR3 3600338081985998080", "3600338081985998080", -1, +1007800.0, +930400.0, +1109100.0, 0.6577, 0.5936, 0.7270, 37.42, kBailerJones2022},
    {"Gaia DR3 398496965625177216", "398496965625177216", -1, +467200.0, +431700.0, +514600.0, 0.7280, 0.6757, 0.7918, 151.90, kBailerJones2022},
    {"UCAC4 416-013858", "3007538204640292480", -1, -4231800.0, -4302400.0, -4157200.0, 0.7424, 0.5801, 0.9189, 86.36, kBailerJones2022},
    {"UCAC4 642-044066", "911145876981562496", -1, +3660300.0, +3513700.0, +3817700.0, 0.7485, 0.5030, 1.0138, 31.19, kBailerJones2022},
    {"Gaia DR3 2184252351930210560", "2184252351930210560", -1, +5193900.0, +4172100.0, +7172700.0, 0.7570, 0.5891, 0.8872, 24.73, kBailerJones2022},
    {"Gaia DR3 6483100752169539584", "6483100752169539584", -1, -3836600.0, -5038200.0, -3005600.0, 0.7872, 0.4350, 1.0657, 34.89, kBailerJones2022},
    {"Gaia DR3 4155835025908320640", "4155835025908320640", -1, +326500.0, +308100.0, +349400.0, 0.7876, 0.7373, 0.8519, 283.67, kBailerJones2022},
    {"Gaia DR3 3443909634992792320", "3443909634992792320", -1, -3140400.0, -3813600.0, -2595900.0, 0.8098, 0.4858, 1.2158, 58.00, kBailerJones2022},
    {"HD 168769", "6726602067616477056", -1, -2056800.0, -2073600.0, -2038300.0, 0.8152, 0.7899, 0.8411, 26.85, kBailerJones2022},
    {"BD-21 1529", "2926732831673735168", -1, -1657900.0, -1665300.0, -1650000.0, 0.8191, 0.8030, 0.8347, 66.50, kBailerJones2022},
    {"TYC 1662-1962-1", "1791617849154434688", -1, -1533100.0, -1544600.0, -1520100.0, 0.8367, 0.8195, 0.8538, 55.90, kBailerJones2022},
    {"Gaia DR3 3218956015577464064", "3218956015577464064", -1, -3162100.0, -3594800.0, -2769000.0, 0.8445, 0.7395, 0.9569, 58.10, kBailerJones2022},
    {"TYC 5972-2542-1", "2929487348824926336", -1, -5238300.0, -5338500.0, -5128500.0, 0.8451, 0.5189, 1.1666, 70.82, kBailerJones2022},
    {"Gaia DR3 3621143693841328896", "3621143693841328896", -1, -1522300.0, -1823300.0, -1276200.0, 0.8588, 0.7334, 1.0473, 85.02, kBailerJones2022},
    {"UCAC4 464-006057", "3260079227925564160", -1, +928500.0, +912200.0, +947100.0, 0.8618, 0.8465, 0.8778, 32.77, kBailerJones2022},
    {"UPM J1121-5549", "5346007675222666752", -1, -284600.0, -287000.0, -281800.0, 0.8679, 0.8593, 0.8752, 76.32, kBailerJones2022},
    {"Gaia DR3 899893234465049216", "899893234465049216", -1, +1122200.0, +908300.0, +1528800.0, 0.8787, 0.7094, 1.1944, 41.54, kBailerJones2022},
    {"UCAC4 213-008644", "5553958176239495040", -1, -308800.0, -329600.0, -288200.0, 0.8898, 0.8297, 0.9492, 78.46, kBailerJones2022},
    {"UCAC2 21925028", "2924378502398307840", -1, -1871100.0, -1888900.0, -1851200.0, 0.8988, 0.8802, 0.9185, 85.58, kBailerJones2022},
    {"StKM 1-928", "3972130276695660288", -1, -522000.0, -526300.0, -516900.0, 0.8998, 0.8908, 0.9077, 31.21, kBailerJones2022},
    {"UCAC4 207-009110", "5551538941421122304", -1, -3858300.0, -4048500.0, -3661200.0, 0.9095, 0.8595, 0.9545, 30.06, kBailerJones2022},
    {"Gaia DR3 2020810807491120896", "2020810807491120896", -1, -1559800.0, -1936300.0, -1269900.0, 0.9219, 0.2574, 2.0505, 76.75, kBailerJones2022},
    {"Ross 248", "1926461164913660160", 58959, +36500.0, +36400.0, +36600.0, 0.9345, 0.9313, 0.9381, 80.91, kBailerJones2022},
    {"Gaia DR3 3142271161216457472", "3142271161216457472", -1, -455500.0, -496400.0, -415200.0, 0.9363, 0.8496, 1.0252, 114.02, kBailerJones2022},
    {"UCAC4 178-118700", "5896469620419457536", -1, +5478700.0, +4940400.0, +6240500.0, 0.9557, 0.8150, 1.0472, 20.57, kBailerJones2022},
    {"Proxima du Centaure", "5853498713190525696", 34913, +26600.0, +26600.0, +26700.0, 0.9577, 0.9509, 0.9653, 32.39, kBailerJones2022},
    {"Gaia DR3 1726458694148645888", "1726458694148645888", -1, +5582800.0, +4868600.0, +6666300.0, 0.9651, 0.3329, 2.6665, 37.46, kBailerJones2022},
    {"BD-05 3573", "3676827188919831936", -1, +7335300.0, +7202400.0, +7490200.0, 0.9907, 0.8697, 1.1050, 13.88, kBailerJones2022},
};
constexpr int kPassingStarCount = static_cast<int>(sizeof(kPassingStars) / sizeof(kPassingStars[0]));

// Recherche une étoile frôleuse par nom exact, indice du catalogue principal, ou identifiant Gaia DR3.
inline const PassingStar* findPassingStar(const std::string& name, int64_t starIdx = -1) {
    if (starIdx >= 0) {
        for (const PassingStar& ps : kPassingStars)
            if (ps.catalogIdx >= 0 && ps.catalogIdx == starIdx) return &ps;
    }
    for (const PassingStar& ps : kPassingStars) {
        if (name == ps.name) return &ps;
        if (ps.gaiaId[0] != '\0' && std::string(ps.gaiaId) != "scholz" && name.find(ps.gaiaId) != std::string::npos)
            return &ps;
    }
    return nullptr;
}

inline std::string formatPassTimeFr(double tYears) {
    const double a = std::fabs(tYears);
    char buf[96];
    if (a >= 1.0e6) {
        std::snprintf(buf, sizeof buf, "%.2f millions d'années", a / 1.0e6);
    } else if (a >= 1.0e3) {
        std::snprintf(buf, sizeof buf, "%.1f milliers d'années", a / 1.0e3);
    } else {
        std::snprintf(buf, sizeof buf, "%.0f ans", a);
    }
    std::string s = buf;
    for (char& ch : s) if (ch == '.') ch = ',';
    return (tYears < 0 ? "il y a " : "dans ") + s;
}

inline std::string formatPassDistFr(double dPc) {
    char buf[96];
    const double au = dPc * kPassingPcToAu;
    const double ly = dPc * kPassingPcToLy;
    std::snprintf(buf, sizeof buf, "%.0f UA (%.3f pc ; %.2f al)", au, dPc, ly);
    std::string s = buf;
    for (char& ch : s) if (ch == '.') ch = ',';
    return s;
}

}  // namespace univers
