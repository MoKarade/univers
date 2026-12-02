// Appli PC « Univers » : données Gaia DR4 (ESA, publication du 2 décembre 2026).
// Charge à la demande (jamais bloquant si absent) les tables préparées par pipeline/natif/gaia_dr4_extraire_paliers.py
// et les comptages du manifeste :
//   - gaia_dr4_manifeste.json
//   - gaia_dr4_m31_m33_resume.json / gaia_dr4_lmc_smc_resume.json
//   - gaia_dr4_exoplanetes.tsv
//   - gaia_dr4_lentilles_fortes.tsv
//   - gaia_dr4_compagnons_compacts.tsv
//   - gaia_dr4_etoiles_proches.tsv
//   - gaia_dr4_binaires_remarquables.tsv
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace univers {

struct Dr4Exoplanet {
    int64_t sourceId = 0;
    std::string name, knownSystem, status, solutionType, source;
    double raDeg = 0, decDeg = 0, distPc = NAN, periodDays = NAN, eccentricity = NAN, massMjup = NAN;
    bool confirmed() const { return status.find("mesur") != std::string::npos || status.find("confirm") != std::string::npos; }
};

struct Dr4GravLens {
    int64_t sourceId = 0;
    std::string name, status, source;
    double raDeg = 0, decDeg = 0, redshift = NAN, zProb = NAN, chi2r = NAN;
    int nComponents = 0;
};

struct Dr4CompactCompanion {
    int64_t sourceId = 0;
    std::string name, kind, status, source;
    double raDeg = 0, decDeg = 0, distPc = NAN, m1Sun = NAN, m2Sun = NAN, periodDays = NAN;
};

struct Dr4NearbyStar {
    int64_t sourceId = 0;
    std::string name, gliese, sptype, status, source;
    double raDeg = 0, decDeg = 0, distPc = NAN, rvKms = NAN, massSun = NAN, teffK = NAN;
};

struct Dr4NotableBinary {
    int64_t sourceId = 0;
    std::string name, solutionType, status, source;
    double raDeg = 0, decDeg = 0, distPc = NAN, periodDays = NAN, eccentricity = NAN, inclinationDeg = NAN, m1Sun = NAN, m2Sun = NAN;
};

struct Dr4Summary {
    bool loaded = false;
    std::string release, datePublication;
    uint64_t nearbyStars = 0, brightStars = 0;
    uint64_t exoplanetsRaw = 0, exoplanetsConfirmed = 0, exoplanetsCandidates = 0, exoplanetsSpuriousDropped = 0;
    uint64_t m31M33Total = 0, m31Members = 0, m33Members = 0;
    double m31VrMedianKms = NAN, m33VrMedianKms = NAN;
    uint64_t satDetections = 0, satModels = 0, extinctionCells = 0;
    uint64_t gravLensCombinations = 0, gravLensRedshifts = 0, gravLensExported = 0;
    uint64_t nssMasses = 0, nssMultiples = 0, nssTwoBody = 0, variCompact = 0, variTransits = 0, ssoSources = 0;
    uint64_t gaiaRvTotal = 0, lmcSmcTotal = 0, lmcMembers = 0, smcMembers = 0;
    double lmcVrMedianKms = NAN, smcVrMedianKms = NAN;
    uint64_t gaiaBinRvBefore = 0, gaiaBinRvAfter = 0, gaiaBinReliableAfter = 0, gaiaBinMatchedDr4 = 0;
};

namespace dr4_detail {

inline std::string trimCopy(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

inline std::string lowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::vector<std::string> splitTsvRow(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    for (char c : line) {
        if (c == '\t') {
            cols.push_back(std::move(cur));
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    cols.push_back(std::move(cur));
    return cols;
}

inline double parseDouble(const std::string& s) {
    const std::string t = trimCopy(s);
    if (t.empty() || t == "null" || t == "NaN") return NAN;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    return end == t.c_str() ? NAN : v;
}

inline int64_t parseI64(const std::string& s) {
    const std::string t = trimCopy(s);
    if (t.empty()) return 0;
    char* end = nullptr;
    const long long v = std::strtoll(t.c_str(), &end, 10);
    return end == t.c_str() ? 0 : static_cast<int64_t>(v);
}

inline std::string slurpText(const std::string& path) {
    std::ifstream f(path);
    if (!f) return {};
    std::ostringstream os;
    os << f.rdbuf();
    return os.str();
}

// Extrait une valeur scalaire (nombre, bool ou chaîne) associée à la clé JSON exacte `"cle"`.
inline bool jsonValueToken(const std::string& json, const std::string& key, std::string& out, bool& quoted) {
    const std::string pat = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = json.find(pat, pos)) != std::string::npos) {
        size_t i = pos + pat.size();
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
        if (i >= json.size() || json[i] != ':') {
            pos += pat.size();
            continue;
        }
        ++i;
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
        if (i >= json.size()) return false;
        if (json[i] == '{' || json[i] == '[') {
            pos += pat.size();
            continue;
        }
        if (json[i] == '"') {
            quoted = true;
            ++i;
            out.clear();
            while (i < json.size() && json[i] != '"') {
                if (json[i] == '\\' && i + 1 < json.size()) ++i;
                out.push_back(json[i++]);
            }
            return true;
        }
        quoted = false;
        const size_t start = i;
        while (i < json.size() && json[i] != ',' && json[i] != '}' && json[i] != ']' &&
               !std::isspace(static_cast<unsigned char>(json[i])))
            ++i;
        out = json.substr(start, i - start);
        return !out.empty();
    }
    return false;
}

inline uint64_t jsonU64(const std::string& json, const std::string& key, uint64_t def = 0) {
    std::string tok;
    bool quoted = false;
    if (!jsonValueToken(json, key, tok, quoted) || quoted || tok == "null") return def;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(tok.c_str(), &end, 10);
    return end == tok.c_str() ? def : static_cast<uint64_t>(v);
}

inline double jsonF64(const std::string& json, const std::string& key, double def = NAN) {
    std::string tok;
    bool quoted = false;
    if (!jsonValueToken(json, key, tok, quoted) || quoted || tok == "null" || tok == "NaN") return def;
    return parseDouble(tok);
}

inline std::string jsonStr(const std::string& json, const std::string& key, const std::string& def = "") {
    std::string tok;
    bool quoted = false;
    if (!jsonValueToken(json, key, tok, quoted) || !quoted) return def;
    return tok;
}

template <class Fn>
inline bool forEachTsvRow(const std::string& path, size_t minCols, const std::string& firstHeaderCol, Fn&& fn) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    bool headerDone = false;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols = splitTsvRow(line);
        if (!headerDone && !cols.empty() && cols[0] == firstHeaderCol) {
            headerDone = true;
            continue;
        }
        headerDone = true;
        if (cols.size() < minCols) continue;
        fn(cols);
    }
    return true;
}

}  // namespace dr4_detail

struct GaiaDr4Catalogue {
    Dr4Summary summary;
    std::vector<Dr4Exoplanet> exoplanets;
    std::vector<Dr4GravLens> gravLenses;
    std::vector<Dr4CompactCompanion> compactCompanions;
    std::vector<Dr4NearbyStar> nearbyStars;
    std::vector<Dr4NotableBinary> notableBinaries;

    bool pret() const { return summary.loaded; }

    void vider() {
        summary = Dr4Summary{};
        exoplanets.clear();
        gravLenses.clear();
        compactCompanions.clear();
        nearbyStars.clear();
        notableBinaries.clear();
    }

    // Charge les fichiers Gaia DR4 depuis `dir` (sans erreur si absents).
    bool charge(const std::string& dir) {
        using namespace dr4_detail;
        vider();
        if (dir.empty()) return false;
        const std::string base = (dir.back() == '/' || dir.back() == '\\') ? dir : (dir + "/");
        bool anyLoaded = false;

        if (const std::string m = slurpText(base + "gaia_dr4_manifeste.json"); !m.empty()) {
            anyLoaded = true;
            summary.release = jsonStr(m, "release", "Gaia DR4 (ESA)");
            summary.datePublication = jsonStr(m, "date_publication", "2026-12-02");
            summary.nearbyStars = jsonU64(m, "etoiles_proches");
            summary.brightStars = jsonU64(m, "etoiles_brillantes");
            summary.exoplanetsRaw = jsonU64(m, "exoplanetes_brutes");
            summary.exoplanetsConfirmed = jsonU64(m, "exoplanetes_confirmees");
            summary.exoplanetsCandidates = jsonU64(m, "exoplanetes_candidates");
            summary.exoplanetsSpuriousDropped = jsonU64(m, "exoplanetes_spurious_ecartees");
            summary.m31M33Total = jsonU64(m, "m31_m33_total");
            summary.m31Members = jsonU64(m, "m31_membres_p50");
            summary.m33Members = jsonU64(m, "m33_membres_p50");
            summary.satDetections = jsonU64(m, "satellites_asteroides_detections");
            summary.satModels = jsonU64(m, "satellites_asteroides_modeles");
            summary.extinctionCells = jsonU64(m, "extinction_cellules_healpix");
            summary.gravLensCombinations = jsonU64(m, "lentilles_fortes_combinaisons");
            summary.gravLensRedshifts = jsonU64(m, "lentilles_fortes_redshifts");
            summary.gravLensExported = jsonU64(m, "lentilles_fortes_exportees");
            summary.nssMasses = jsonU64(m, "nss_masses");
            summary.nssMultiples = jsonU64(m, "nss_multiples");
            summary.nssTwoBody = jsonU64(m, "nss_twobody_orbits");
            summary.variCompact = jsonU64(m, "vari_compact_compagnons");
            summary.variTransits = jsonU64(m, "vari_transits_planetaires");
            summary.ssoSources = jsonU64(m, "sso_sources");
            summary.gaiaRvTotal = jsonU64(m, "gaia_source_with_rv");
            summary.lmcSmcTotal = jsonU64(m, "lmc_smc_total");
            summary.lmcMembers = jsonU64(m, "lmc_membres_p50");
            summary.smcMembers = jsonU64(m, "smc_membres_p50");
            summary.gaiaBinRvBefore = jsonU64(m, "rv_avant");
            summary.gaiaBinRvAfter = jsonU64(m, "rv_apres");
            summary.gaiaBinReliableAfter = jsonU64(m, "orbite_fiable_apres");
            summary.gaiaBinMatchedDr4 = jsonU64(m, "etoiles_enrichies_dr4");
        }

        if (const std::string j = slurpText(base + "gaia_dr4_m31_m33_resume.json"); !j.empty()) {
            anyLoaded = true;
            if (summary.m31M33Total == 0) summary.m31M33Total = jsonU64(j, "total_lignes");
            if (summary.m31Members == 0) summary.m31Members = jsonU64(j, "membres_m31_p50");
            if (summary.m33Members == 0) summary.m33Members = jsonU64(j, "membres_m33_p50");
            summary.m31VrMedianKms = jsonF64(j, "vr_m31_mediane_kms");
            summary.m33VrMedianKms = jsonF64(j, "vr_m33_mediane_kms");
        }

        if (const std::string j = slurpText(base + "gaia_dr4_lmc_smc_resume.json"); !j.empty()) {
            anyLoaded = true;
            if (summary.lmcSmcTotal == 0) summary.lmcSmcTotal = jsonU64(j, "total_lignes");
            if (summary.lmcMembers == 0) summary.lmcMembers = jsonU64(j, "membres_lmc_p50");
            if (summary.smcMembers == 0) summary.smcMembers = jsonU64(j, "membres_smc_p50");
            summary.lmcVrMedianKms = jsonF64(j, "vr_lmc_mediane_kms");
            summary.smcVrMedianKms = jsonF64(j, "vr_smc_mediane_kms");
        }

        anyLoaded |= forEachTsvRow(base + "gaia_dr4_exoplanetes.tsv", 12, "source_id", [&](const std::vector<std::string>& c) {
            Dr4Exoplanet e;
            e.sourceId = parseI64(c[0]);
            e.name = c[1];
            e.knownSystem = c[2];
            e.status = c[3];
            e.raDeg = parseDouble(c[4]);
            e.decDeg = parseDouble(c[5]);
            e.distPc = parseDouble(c[6]);
            e.periodDays = parseDouble(c[7]);
            e.eccentricity = parseDouble(c[8]);
            e.massMjup = parseDouble(c[9]);
            e.solutionType = c[10];
            e.source = c[11];
            if (lowerAscii(e.solutionType).find("spurious") != std::string::npos ||
                lowerAscii(e.status).find("spurious") != std::string::npos)
                return;
            exoplanets.push_back(std::move(e));
        });

        anyLoaded |= forEachTsvRow(base + "gaia_dr4_lentilles_fortes.tsv", 10, "source_id", [&](const std::vector<std::string>& c) {
            Dr4GravLens g;
            g.sourceId = parseI64(c[0]);
            g.name = c[1];
            g.raDeg = parseDouble(c[2]);
            g.decDeg = parseDouble(c[3]);
            g.nComponents = static_cast<int>(parseI64(c[4]));
            g.redshift = parseDouble(c[5]);
            g.zProb = parseDouble(c[6]);
            g.chi2r = parseDouble(c[7]);
            g.status = c[8];
            g.source = c[9];
            gravLenses.push_back(std::move(g));
        });

        anyLoaded |= forEachTsvRow(base + "gaia_dr4_compagnons_compacts.tsv", 11, "source_id", [&](const std::vector<std::string>& c) {
            Dr4CompactCompanion cc;
            cc.sourceId = parseI64(c[0]);
            cc.name = c[1];
            cc.kind = c[2];
            cc.raDeg = parseDouble(c[3]);
            cc.decDeg = parseDouble(c[4]);
            cc.distPc = parseDouble(c[5]);
            cc.m1Sun = parseDouble(c[6]);
            cc.m2Sun = parseDouble(c[7]);
            cc.periodDays = parseDouble(c[8]);
            cc.status = c[9];
            cc.source = c[10];
            compactCompanions.push_back(std::move(cc));
        });

        anyLoaded |= forEachTsvRow(base + "gaia_dr4_etoiles_proches.tsv", 12, "source_id", [&](const std::vector<std::string>& c) {
            Dr4NearbyStar s;
            s.sourceId = parseI64(c[0]);
            s.name = c[1];
            s.gliese = c[2];
            s.sptype = c[3];
            s.raDeg = parseDouble(c[4]);
            s.decDeg = parseDouble(c[5]);
            s.distPc = parseDouble(c[6]);
            s.rvKms = parseDouble(c[7]);
            s.massSun = parseDouble(c[8]);
            s.teffK = parseDouble(c[9]);
            s.status = c[10];
            s.source = c[11];
            nearbyStars.push_back(std::move(s));
        });

        anyLoaded |= forEachTsvRow(base + "gaia_dr4_binaires_remarquables.tsv", 13, "source_id", [&](const std::vector<std::string>& c) {
            Dr4NotableBinary b;
            b.sourceId = parseI64(c[0]);
            b.name = c[1];
            b.solutionType = c[2];
            b.raDeg = parseDouble(c[3]);
            b.decDeg = parseDouble(c[4]);
            b.distPc = parseDouble(c[5]);
            b.periodDays = parseDouble(c[6]);
            b.eccentricity = parseDouble(c[7]);
            b.inclinationDeg = parseDouble(c[8]);
            b.m1Sun = parseDouble(c[9]);
            b.m2Sun = parseDouble(c[10]);
            b.status = c[11];
            b.source = c[12];
            notableBinaries.push_back(std::move(b));
        });

        summary.loaded = anyLoaded;
        return anyLoaded;
    }

    const Dr4NearbyStar* trouverEtoileProche(const std::string& nom, const std::string& aliases = "") const {
        if (nearbyStars.empty() || nom.empty()) return nullptr;
        const std::string nLow = dr4_detail::lowerAscii(dr4_detail::trimCopy(nom));
        const std::string aLow = dr4_detail::lowerAscii(aliases);
        for (const Dr4NearbyStar& s : nearbyStars) {
            const std::string sn = dr4_detail::lowerAscii(dr4_detail::trimCopy(s.name));
            const std::string sg = dr4_detail::lowerAscii(dr4_detail::trimCopy(s.gliese));
            if (!sn.empty() && (sn == nLow || (!aLow.empty() && aLow.find(sn) != std::string::npos))) return &s;
            if (!sg.empty() && (sg == nLow || (!aLow.empty() && aLow.find(sg) != std::string::npos))) return &s;
        }
        return nullptr;
    }

    std::vector<const Dr4Exoplanet*> exoplanetesPourAstre(const std::string& nom, const std::string& aliases = "") const {
        std::vector<const Dr4Exoplanet*> out;
        if (exoplanets.empty() || nom.empty()) return out;
        const std::string nLow = dr4_detail::lowerAscii(dr4_detail::trimCopy(nom));
        const std::string aLow = dr4_detail::lowerAscii(aliases);
        for (const Dr4Exoplanet& e : exoplanets) {
            const std::string kn = dr4_detail::lowerAscii(dr4_detail::trimCopy(e.knownSystem));
            if (kn.empty()) continue;
            if (kn == nLow || nLow.find(kn) != std::string::npos || (!aLow.empty() && aLow.find(kn) != std::string::npos))
                out.push_back(&e);
        }
        return out;
    }
};

}  // namespace univers
