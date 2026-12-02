// Appli PC « Univers » : passé cosmologique contraint du Groupe local (−13,2 Ga → −1,0 Ga),
// issu du zoom fin GADGET-4 / genetIC v17 (docs/histoire_paire_fin_v17.json, docs/depart-contraint.md).
//
// Règle de vérité (CLAUDE.md) : modèle contraint à la manière de HESTIA/CLUES (matière noire seule),
// représentant UN passé possible, jamais une mesure. À z = 0, le réglage v17 donne une paire 30 % plus lourde
// (2,10 + 1,74 × 10¹² M☉) et 240 kpc plus écartée (1 028 kpc, −61 km/s) que mesuré (785 kpc, −110 km/s).
// Raccord continu à −1,0 Ga avec le film / les centres de référence de l'appli (sans saut de séparation).
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace univers {

constexpr double kPasseRaccordGa = -1.0;

inline constexpr const char* kPasseStatut =
    "modèle contraint HESTIA/CLUES : un passé possible (matière noire seule, paire 30 % plus lourde / +240 kpc vs mesuré)";
inline constexpr const char* kPasseStatutCourt =
    "Modèle contraint (HESTIA/CLUES, matière noire seule — un passé possible)";
inline constexpr const char* kPasseEcartZ0 =
    "Écart connu du réglage v17 à z = 0 : 1 028 kpc / −61 km/s (paire 2,10 + 1,74 × 10¹² masses solaires, +30 % et +240 kpc) "
    "contre 785 kpc / −110 km/s mesurés.";

struct PasseInstant {
    double a = 0.0;          // facteur d'échelle cosmologique (0,10 → 1,00)
    double tGa = 0.0;        // temps relatif à aujourd'hui en milliards d'années (−13,2456 → 0,0)
    double m1Sun = 0.0;      // masse M200 du halo 1 (Voie lactée ou Andromède, en M☉)
    double m2Sun = 0.0;      // masse M200 du halo 2 (Voie lactée ou Andromède, en M☉)
    double sepKpc = 0.0;     // séparation brute de la paire dans v17 (kpc)
    double vRadKms = 0.0;    // vitesse radiale (km/s ; > 0 expansion, < 0 approche)
    double vTransKms = 0.0;  // vitesse transverse (km/s)
};

struct PasseEtat {
    bool valide = false;
    double tGa = 0.0;
    double a = 0.0;
    double m1Sun = 0.0;
    double m2Sun = 0.0;
    double mTotSun = 0.0;
    double sepKpc = 0.0;              // séparation brute v17 à tGa (kpc)
    double sepRaccordKpc = 0.0;       // séparation raccordée continûment à −1,0 Ga (kpc)
    double decalageRaccordKpc = 0.0;  // sepV17(−1 Ga) − sepRef(−1 Ga) (kpc)
    double facteurRaccord = 1.0;      // sepRef(−1 Ga) / sepV17(−1 Ga)
    double vRadKms = 0.0;
    double vTransKms = 0.0;
};

class PasseContraint {
public:
    bool pret() const { return ready_; }
    size_t taille() const { return instants_.size(); }
    double tMinGa() const { return ready_ ? instants_.front().tGa : kPasseRaccordGa; }
    double tMaxGa() const { return ready_ ? instants_.back().tGa : 0.0; }
    double tRaccordGa() const { return kPasseRaccordGa; }
    bool couvre(double tGa) const { return ready_ && tGa >= tMinGa() - 1e-6 && tGa <= kPasseRaccordGa + 1e-6; }
    const std::string& statutJson() const { return statutJson_; }
    const std::string& sourceChemin() const { return sourcePath_; }
    const std::vector<PasseInstant>& instants() const { return instants_; }

    const PasseInstant& aujourdhui() const {
        static const PasseInstant kVide{};
        return ready_ ? instants_.back() : kVide;
    }

    // Charge un fichier histoire_paire_fin_v17.json. Jamais bloquant : rend false si absent ou invalide.
    bool charger(const std::string& path) {
        ready_ = false;
        instants_.clear();
        statutJson_.clear();
        sourcePath_.clear();
        if (path.empty()) return false;
        std::ifstream f(path);
        if (!f) return false;
        std::ostringstream ss;
        ss << f.rdbuf();
        const std::string text = ss.str();
        if (text.empty()) return false;

        // Lecture du champ "statut" (chaîne JSON top-level)
        statutJson_ = extractJsonString(text, "\"statut\"", 0, text.size());
        if (statutJson_.empty()) statutJson_ = kPasseStatut;

        // Localise le tableau "histoire": [ ... ]
        const size_t hKey = text.find("\"histoire\"");
        if (hKey == std::string::npos) return false;
        const size_t arrStart = text.find('[', hKey);
        if (arrStart == std::string::npos) return false;

        // Parcourt chaque objet de premier niveau dans "histoire"
        size_t pos = arrStart + 1;
        while (pos < text.size()) {
            while (pos < text.size() && (std::isspace(static_cast<unsigned char>(text[pos])) || text[pos] == ',')) ++pos;
            if (pos >= text.size() || text[pos] == ']') break;
            if (text[pos] != '{') return false;
            const size_t objEnd = findMatchingBrace(text, pos);
            if (objEnd == std::string::npos) return false;

            PasseInstant inst;
            bool ok = true;
            ok &= extractJsonNumber(text, "\"a\"", pos, objEnd, inst.a);
            ok &= extractJsonNumber(text, "\"t_ga\"", pos, objEnd, inst.tGa);
            ok &= extractJsonNumber(text, "\"separation_kpc\"", pos, objEnd, inst.sepKpc);
            ok &= extractJsonNumber(text, "\"v_radiale_kms\"", pos, objEnd, inst.vRadKms);
            ok &= extractJsonNumber(text, "\"v_transverse_kms\"", pos, objEnd, inst.vTransKms);
            ok &= extractSubObjectNumber(text, "\"voie_lactee_ou_andromede_1\"", "\"m200\"", pos, objEnd, inst.m1Sun);
            ok &= extractSubObjectNumber(text, "\"voie_lactee_ou_andromede_2\"", "\"m200\"", pos, objEnd, inst.m2Sun);
            if (ok && std::isfinite(inst.a) && std::isfinite(inst.tGa) && std::isfinite(inst.sepKpc) &&
                inst.m1Sun > 0.0 && inst.m2Sun > 0.0 && inst.sepKpc > 0.0) {
                instants_.push_back(inst);
            }
            pos = objEnd + 1;
        }

        if (instants_.size() < 2) {
            instants_.clear();
            return false;
        }
        std::sort(instants_.begin(), instants_.end(),
                  [](const PasseInstant& x, const PasseInstant& y) { return x.tGa < y.tGa; });
        if (!(instants_.front().tGa < kPasseRaccordGa - 0.1 && instants_.back().tGa >= kPasseRaccordGa)) {
            instants_.clear();
            return false;
        }
        sourcePath_ = path;
        ready_ = true;
        return true;
    }

    // Recherche automatique : donnees/pc/ puis docs/ (fallback depuis dépôt ou sous-dossier build).
    bool chargerAuto(const std::string& dataDir) {
        if (!dataDir.empty()) {
            const char sep = (dataDir.back() == '/' || dataDir.back() == '\\') ? '\0' : '/';
            const std::string p = sep ? (dataDir + sep + "histoire_paire_fin_v17.json") : (dataDir + "histoire_paire_fin_v17.json");
            if (charger(p)) return true;
        }
        if (charger("docs/histoire_paire_fin_v17.json")) return true;
        if (charger("../docs/histoire_paire_fin_v17.json")) return true;
        if (charger("../../docs/histoire_paire_fin_v17.json")) return true;
        return false;
    }

    // État interpolé à tGa (dans [tMinGa(), tMaxGa()]). Si sepRefRaccordKpc > 0, calcule le raccord continu
    // à −1,0 Ga (facteur sepRef / sepV17(−1 Ga) et décalage en kpc) afin d'éviter tout saut au raccord.
    PasseEtat evaluer(double tGa, double sepRefRaccordKpc = 0.0) const {
        PasseEtat e;
        if (!ready_) return e;
        const PasseInstant cur = interpolerBrut(tGa);
        const PasseInstant join = interpolerBrut(kPasseRaccordGa);
        e.valide = true;
        e.tGa = std::clamp(tGa, tMinGa(), tMaxGa());
        e.a = cur.a;
        e.m1Sun = cur.m1Sun;
        e.m2Sun = cur.m2Sun;
        e.mTotSun = cur.m1Sun + cur.m2Sun;
        e.sepKpc = cur.sepKpc;
        e.vRadKms = cur.vRadKms;
        e.vTransKms = cur.vTransKms;
        if (sepRefRaccordKpc > 0.0 && join.sepKpc > 0.0) {
            e.facteurRaccord = sepRefRaccordKpc / join.sepKpc;
            e.decalageRaccordKpc = join.sepKpc - sepRefRaccordKpc;
            e.sepRaccordKpc = cur.sepKpc * e.facteurRaccord;
        } else {
            e.facteurRaccord = 1.0;
            e.decalageRaccordKpc = 0.0;
            e.sepRaccordKpc = cur.sepKpc;
        }
        return e;
    }

private:
    bool ready_ = false;
    std::vector<PasseInstant> instants_;
    std::string statutJson_;
    std::string sourcePath_;

    PasseInstant interpolerBrut(double tGa) const {
        if (tGa <= instants_.front().tGa) return instants_.front();
        if (tGa >= instants_.back().tGa) return instants_.back();
        auto it = std::lower_bound(instants_.begin(), instants_.end(), tGa,
                                   [](const PasseInstant& inst, double val) { return inst.tGa < val; });
        if (it == instants_.begin()) return *it;
        const PasseInstant& b = *it;
        const PasseInstant& a = *(it - 1);
        const double span = b.tGa - a.tGa;
        const double w = span > 1e-12 ? std::clamp((tGa - a.tGa) / span, 0.0, 1.0) : 0.0;
        auto mix = [w](double x, double y) { return x + (y - x) * w; };
        return {
            mix(a.a, b.a),
            tGa,
            mix(a.m1Sun, b.m1Sun),
            mix(a.m2Sun, b.m2Sun),
            mix(a.sepKpc, b.sepKpc),
            mix(a.vRadKms, b.vRadKms),
            mix(a.vTransKms, b.vTransKms),
        };
    }

    static size_t findMatchingBrace(const std::string& s, size_t openPos) {
        int depth = 0;
        bool inStr = false;
        for (size_t i = openPos; i < s.size(); ++i) {
            const char c = s[i];
            if (inStr) {
                if (c == '\\' && i + 1 < s.size()) { ++i; continue; }
                if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') inStr = true;
            else if (c == '{') ++depth;
            else if (c == '}') {
                --depth;
                if (depth == 0) return i;
            }
        }
        return std::string::npos;
    }

    static bool extractJsonNumber(const std::string& s, const char* key, size_t start, size_t end, double& out) {
        const size_t k = s.find(key, start);
        if (k == std::string::npos || k >= end) return false;
        const size_t colon = s.find(':', k + std::strlen(key));
        if (colon == std::string::npos || colon >= end) return false;
        size_t p = colon + 1;
        while (p < end && std::isspace(static_cast<unsigned char>(s[p]))) ++p;
        if (p >= end) return false;
        char* endPtr = nullptr;
        const double val = std::strtod(s.c_str() + p, &endPtr);
        if (endPtr == s.c_str() + p) return false;
        out = val;
        return true;
    }

    static bool extractSubObjectNumber(const std::string& s, const char* objKey, const char* numKey,
                                       size_t start, size_t end, double& out) {
        const size_t k = s.find(objKey, start);
        if (k == std::string::npos || k >= end) return false;
        const size_t subOpen = s.find('{', k);
        if (subOpen == std::string::npos || subOpen >= end) return false;
        const size_t subEnd = findMatchingBrace(s, subOpen);
        if (subEnd == std::string::npos || subEnd > end) return false;
        return extractJsonNumber(s, numKey, subOpen, subEnd, out);
    }

    static std::string extractJsonString(const std::string& s, const char* key, size_t start, size_t end) {
        const size_t k = s.find(key, start);
        if (k == std::string::npos || k >= end) return {};
        const size_t colon = s.find(':', k + std::strlen(key));
        if (colon == std::string::npos || colon >= end) return {};
        const size_t q1 = s.find('"', colon + 1);
        if (q1 == std::string::npos || q1 >= end) return {};
        std::string out;
        for (size_t i = q1 + 1; i < end; ++i) {
            if (s[i] == '\\' && i + 1 < end) { out.push_back(s[++i]); continue; }
            if (s[i] == '"') return out;
            out.push_back(s[i]);
        }
        return {};
    }
};

}  // namespace univers
