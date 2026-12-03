// Appli PC « Univers » : serveur de flux interactif local (--flux-web <port>) sur loopback 127.0.0.1.
// Diffusion d'images JPEG 4:4:4 rapide (mouvement) et PNG sans perte (repos) en mémoire via Windows WIC
// (avec repli automatique stb_image_write) + états JSON légers vers le pont Web Python
// (pipeline/web_bridge/serveur_univers.py), et réception des commandes souris/clavier/tactile en JSON ligne par ligne.
// Cadrage binaire Moteur -> Pont : [uint32 LE taille_charge][uint8 type : 1=JPEG, 2=JSON état, 3=PNG][charge utile].
#pragma once

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <objbase.h>
#include <wincodec.h>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <stb_image_write.h>

namespace univers::flux_web {

constexpr uint8_t kTypeJpeg = 1;
constexpr uint8_t kTypeState = 2;
constexpr uint8_t kTypePng = 3;

constexpr int kMinW = 360;
constexpr int kMaxW = 2560;
constexpr int kMinH = 360;
constexpr int kMaxH = 1440;
constexpr int kMinQ = 20;
constexpr int kMaxQ = 98;
constexpr int kDefaultW = 1600;
constexpr int kDefaultH = 900;
constexpr int kDefaultQ = 92;

enum class CmdType {
    None,
    MouseMove,
    MouseBtn,
    Wheel,
    Key,
    Text,
    Orbit,
    Zoom,
    Goto,
    Action,
    Resize,
    Quit,
};

struct WebCmd {
    CmdType type = CmdType::None;
    double x = 0.0;
    double y = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    double factor = 1.0;
    int button = 0;
    int vk = 0;
    int w = 0;
    int h = 0;
    int q = 0;
    double dpr = 1.0;
    bool down = false;
    bool ctrl = false;
    std::string text;
};

// ---------------------------------------------------------------- outils JSON (sans dépendance)

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

inline int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

inline bool parseHex4(const std::string& s, size_t pos, uint32_t& out) {
    if (pos + 4 > s.size()) return false;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        const int h = hexNibble(s[pos + static_cast<size_t>(i)]);
        if (h < 0) return false;
        v = (v << 4) | static_cast<uint32_t>(h);
    }
    out = v;
    return true;
}

inline size_t skipWs(const std::string& s, size_t i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i;
    return i;
}

// Lit une chaîne JSON à partir du guillemet ouvrant s[pos] == '"'. Avance nextPos juste après le guillemet fermant.
inline bool readJsonString(const std::string& s, size_t pos, std::string& out, size_t* nextPos = nullptr) {
    if (pos >= s.size() || s[pos] != '"') return false;
    out.clear();
    size_t i = pos + 1;
    while (i < s.size()) {
        const char c = s[i++];
        if (c == '"') {
            if (nextPos) *nextPos = i;
            return true;
        }
        if (c == '\\') {
            if (i >= s.size()) return false;
            const char e = s[i++];
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4(s, i, cp)) return false;
                    i += 4;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        uint32_t lo = 0;
                        if (parseHex4(s, i + 2, lo) && lo >= 0xDC00u && lo <= 0xDFFFu) {
                            i += 6;
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

inline size_t skipJsonValue(const std::string& s, size_t pos) {
    pos = skipWs(s, pos);
    if (pos >= s.size()) return s.size();
    const char c = s[pos];
    if (c == '"') {
        std::string tmp;
        size_t next = pos;
        return readJsonString(s, pos, tmp, &next) ? next : s.size();
    }
    if (c == '{' || c == '[') {
        const char open = c, close = (c == '{') ? '}' : ']';
        int depth = 0;
        size_t i = pos;
        while (i < s.size()) {
            if (s[i] == '"') {
                std::string tmp;
                size_t next = i;
                if (!readJsonString(s, i, tmp, &next)) return s.size();
                i = next;
                continue;
            }
            if (s[i] == open) ++depth;
            else if (s[i] == close && --depth == 0) return i + 1;
            ++i;
        }
        return s.size();
    }
    size_t i = pos;
    while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return i;
}

// Cherche un champ au premier niveau d'un objet JSON plat `{...}`.
inline bool findJsonField(const std::string& obj, const char* key, size_t& valPos) {
    size_t i = skipWs(obj, 0);
    if (i >= obj.size() || obj[i] != '{') return false;
    ++i;
    while (i < obj.size()) {
        i = skipWs(obj, i);
        if (i >= obj.size() || obj[i] == '}') return false;
        if (obj[i] == ',') { ++i; continue; }
        std::string k;
        size_t afterKey = i;
        if (!readJsonString(obj, i, k, &afterKey)) return false;
        i = skipWs(obj, afterKey);
        if (i >= obj.size() || obj[i] != ':') return false;
        i = skipWs(obj, i + 1);
        if (k == key) {
            valPos = i;
            return true;
        }
        i = skipJsonValue(obj, i);
    }
    return false;
}

inline bool readJsonDouble(const std::string& obj, const char* key, double& out) {
    size_t p = 0;
    if (!findJsonField(obj, key, p) || p >= obj.size()) return false;
    const char* start = obj.c_str() + p;
    char* end = nullptr;
    const double v = std::strtod(start, &end);
    if (end == start || !std::isfinite(v)) return false;
    out = v;
    return true;
}

inline bool readJsonInt(const std::string& obj, const char* key, int& out) {
    double v = 0.0;
    if (!readJsonDouble(obj, key, v)) return false;
    if (v < -1e9 || v > 1e9) return false;
    out = static_cast<int>(std::llround(v));
    return true;
}

inline bool readJsonBool(const std::string& obj, const char* key, bool& out) {
    size_t p = 0;
    if (!findJsonField(obj, key, p) || p >= obj.size()) return false;
    if (obj.compare(p, 4, "true") == 0) { out = true; return true; }
    if (obj.compare(p, 5, "false") == 0) { out = false; return true; }
    if (obj[p] == '1') { out = true; return true; }
    if (obj[p] == '0') { out = false; return true; }
    return false;
}

inline bool readJsonStrField(const std::string& obj, const char* key, std::string& out) {
    size_t p = 0;
    if (!findJsonField(obj, key, p)) return false;
    return readJsonString(obj, p, out);
}

inline std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

// Parse une ligne JSON reçue du pont Web. Retourne false sans jamais planter si malformée.
inline bool parseCommand(const std::string& line, WebCmd& out) {
    out = WebCmd{};
    if (line.size() < 2 || line.size() > 65536) return false;
    std::string t;
    if (!readJsonStrField(line, "t", t)) return false;

    if (t == "mouse_move") {
        if (!readJsonDouble(line, "x", out.x) || !readJsonDouble(line, "y", out.y)) return false;
        out.type = CmdType::MouseMove;
        return true;
    }
    if (t == "mouse_btn") {
        if (!readJsonInt(line, "b", out.button)) return false;
        if (!readJsonBool(line, "down", out.down)) return false;
        readJsonDouble(line, "x", out.x);
        readJsonDouble(line, "y", out.y);
        out.button = std::clamp(out.button, 0, 2);
        out.type = CmdType::MouseBtn;
        return true;
    }
    if (t == "wheel") {
        if (!readJsonDouble(line, "dy", out.dy)) return false;
        readJsonBool(line, "ctrl", out.ctrl);
        readJsonDouble(line, "x", out.x);
        readJsonDouble(line, "y", out.y);
        out.type = CmdType::Wheel;
        return true;
    }
    if (t == "key") {
        if (!readJsonInt(line, "vk", out.vk) || !readJsonBool(line, "down", out.down)) return false;
        out.type = CmdType::Key;
        return true;
    }
    if (t == "text") {
        if (!readJsonStrField(line, "s", out.text)) return false;
        out.type = CmdType::Text;
        return true;
    }
    if (t == "orbit") {
        if (!readJsonDouble(line, "dx", out.dx) || !readJsonDouble(line, "dy", out.dy)) return false;
        out.type = CmdType::Orbit;
        return true;
    }
    if (t == "zoom") {
        if (!readJsonDouble(line, "factor", out.factor) || out.factor <= 0.0) return false;
        out.factor = std::clamp(out.factor, 0.05, 20.0);
        out.type = CmdType::Zoom;
        return true;
    }
    if (t == "goto") {
        if (!readJsonStrField(line, "name", out.text) || out.text.empty()) return false;
        out.type = CmdType::Goto;
        return true;
    }
    if (t == "action") {
        if (!readJsonStrField(line, "cmd", out.text) || out.text.empty()) return false;
        out.type = CmdType::Action;
        return true;
    }
    if (t == "resize") {
        int w = 0, h = 0, q = 0;
        double dpr = 1.0;
        const bool hasW = readJsonInt(line, "w", w);
        const bool hasH = readJsonInt(line, "h", h);
        const bool hasQ = readJsonInt(line, "q", q);
        const bool hasDpr = readJsonDouble(line, "dpr", dpr);
        if (!hasW && !hasH && !hasQ && !hasDpr) return false;
        if (hasW) out.w = std::clamp(w, kMinW, kMaxW);
        if (hasH) out.h = std::clamp(h, kMinH, kMaxH);
        if (hasQ) out.q = std::clamp(q, kMinQ, kMaxQ);
        if (hasDpr) out.dpr = std::clamp(dpr, 1.0, 2.5);
        out.type = CmdType::Resize;
        return true;
    }
    if (t == "quit") {
        out.type = CmdType::Quit;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- cadrage binaire & JSON d'état

inline void packFrame(uint8_t type, const uint8_t* payload, size_t len, std::vector<uint8_t>& out) {
    out.resize(5 + len);
    const uint32_t sz = static_cast<uint32_t>(len);
    out[0] = static_cast<uint8_t>(sz & 0xFFu);
    out[1] = static_cast<uint8_t>((sz >> 8) & 0xFFu);
    out[2] = static_cast<uint8_t>((sz >> 16) & 0xFFu);
    out[3] = static_cast<uint8_t>((sz >> 24) & 0xFFu);
    out[4] = type;
    if (len > 0 && payload) std::memcpy(out.data() + 5, payload, len);
}

inline std::string buildStateJson(const std::string& target, const std::string& dist, const std::string& date,
                                  double fps, bool cinema, bool belts, bool paused) {
    char fpsBuf[32];
    const double cleanFps = std::isfinite(fps) && fps >= 0.0 ? fps : 0.0;
    std::snprintf(fpsBuf, sizeof fpsBuf, "%.1f", cleanFps);
    std::string s;
    s.reserve(target.size() + dist.size() + date.size() + 128);
    s += "{\"target\":\"";
    s += jsonEscape(target);
    s += "\",\"dist\":\"";
    s += jsonEscape(dist);
    s += "\",\"date\":\"";
    s += jsonEscape(date);
    s += "\",\"fps\":";
    s += fpsBuf;
    s += ",\"cinema\":";
    s += cinema ? "true" : "false";
    s += ",\"belts\":";
    s += belts ? "true" : "false";
    s += ",\"paused\":";
    s += paused ? "true" : "false";
    s += "}";
    return s;
}

// ---------------------------------------------------------------- encodage JPEG en mémoire

inline void stbiWriteVec(void* ctx, void* data, int size) {
    if (!ctx || !data || size <= 0) return;
    auto* v = static_cast<std::vector<uint8_t>*>(ctx);
    const auto* p = static_cast<const uint8_t*>(data);
    v->insert(v->end(), p, p + size);
}

inline bool encodeJpegRgb(const uint8_t* rgb, int w, int h, int quality, std::vector<uint8_t>& out) {
    out.clear();
    if (!rgb || w <= 0 || h <= 0) return false;
    const int q = std::clamp(quality, kMinQ, kMaxQ);
    out.reserve(static_cast<size_t>(w) * static_cast<size_t>(h) / 6 + 4096);
    const int ok = stbi_write_jpg_to_func(stbiWriteVec, &out, w, h, 3, rgb, q);
    return ok != 0 && out.size() >= 4 && out[0] == 0xFFu && out[1] == 0xD8u;
}

inline bool encodeJpegFromBgra(const uint8_t* bgra, int w, int h, int quality,
                               std::vector<uint8_t>& rgbScratch, std::vector<uint8_t>& out) {
    if (!bgra || w <= 0 || h <= 0) return false;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    rgbScratch.resize(n * 3);
    uint8_t* dst = rgbScratch.data();
    for (size_t i = 0; i < n; ++i) {
        dst[i * 3 + 0] = bgra[i * 4 + 2];
        dst[i * 3 + 1] = bgra[i * 4 + 1];
        dst[i * 3 + 2] = bgra[i * 4 + 0];
    }
    return encodeJpegRgb(dst, w, h, quality, out);
}

inline bool encodePngFromBgra(const uint8_t* bgra, int w, int h,
                              std::vector<uint8_t>& rgbScratch, std::vector<uint8_t>& out) {
    out.clear();
    if (!bgra || w <= 0 || h <= 0) return false;
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    rgbScratch.resize(n * 3);
    uint8_t* dst = rgbScratch.data();
    for (size_t i = 0; i < n; ++i) {
        dst[i * 3 + 0] = bgra[i * 4 + 2];
        dst[i * 3 + 1] = bgra[i * 4 + 1];
        dst[i * 3 + 2] = bgra[i * 4 + 0];
    }
    out.reserve(n / 2 + 4096);
    const int ok = stbi_write_png_to_func(stbiWriteVec, &out, w, h, 3, dst, w * 3);
    return ok != 0 && out.size() >= 8 && out[0] == 0x89u && out[1] == 'P' && out[2] == 'N' && out[3] == 'G';
}

#ifdef _WIN32
template <typename T>
struct ComGuard {
    T* ptr = nullptr;
    ~ComGuard() { reset(); }
    void reset() {
        if (ptr) {
            ptr->Release();
            ptr = nullptr;
        }
    }
    T** put() {
        reset();
        return &ptr;
    }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

// Encodeur natif Windows WIC (JPEG 4:4:4 haute netteté en mouvement + PNG sans perte au repos),
// initialisé par fil (COINIT_MULTITHREADED), avec repli automatique vers stb_image_write si WIC/COM échoue.
class WicEncoder {
public:
    WicEncoder() = default;
    ~WicEncoder() {
        factory_.reset();
        if (comOwned_) {
            CoUninitialize();
            comOwned_ = false;
        }
    }
    WicEncoder(const WicEncoder&) = delete;
    WicEncoder& operator=(const WicEncoder&) = delete;

    bool encodeJpegBgra(const uint8_t* bgra, int w, int h, int quality, std::vector<uint8_t>& out) {
        if (!bgra || w <= 0 || h <= 0) return false;
        const int q = std::clamp(quality, kMinQ, kMaxQ);
        if (encodeWic(bgra, w, h, GUID_ContainerFormatJpeg, q, true, out) &&
            out.size() >= 4 && out[0] == 0xFFu && out[1] == 0xD8u) {
            return true;
        }
        return encodeJpegFromBgra(bgra, w, h, q, fallbackScratch_, out);
    }

    bool encodePngBgra(const uint8_t* bgra, int w, int h, std::vector<uint8_t>& out) {
        if (!bgra || w <= 0 || h <= 0) return false;
        if (encodeWic(bgra, w, h, GUID_ContainerFormatPng, 100, false, out) &&
            out.size() >= 8 && out[0] == 0x89u && out[1] == 'P' && out[2] == 'N' && out[3] == 'G') {
            return true;
        }
        return encodePngFromBgra(bgra, w, h, fallbackScratch_, out);
    }

    bool wicAvailable() { return ensureInit(); }

private:
    bool ensureInit() {
        if (initTried_) return static_cast<bool>(factory_);
        initTried_ = true;
        const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hrCom == S_OK || hrCom == S_FALSE) {
            comOwned_ = true;
        } else if (hrCom != RPC_E_CHANGED_MODE) {
            return false;
        }
        const HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                            IID_IWICImagingFactory, reinterpret_cast<void**>(factory_.put()));
        return SUCCEEDED(hr) && static_cast<bool>(factory_);
    }

    bool encodeWic(const uint8_t* bgra, int w, int h, const GUID& container, int quality, bool isJpeg, std::vector<uint8_t>& out) {
        out.clear();
        if (!ensureInit()) return false;

        ComGuard<IStream> stream;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()))) return false;

        ComGuard<IWICBitmapEncoder> encoder;
        if (FAILED(factory_->CreateEncoder(container, nullptr, encoder.put()))) return false;
        if (FAILED(encoder->Initialize(stream.ptr, WICBitmapEncoderNoCache))) return false;

        ComGuard<IWICBitmapFrameEncode> frame;
        ComGuard<IPropertyBag2> props;
        if (FAILED(encoder->CreateNewFrame(frame.put(), props.put()))) return false;

        if (props) {
            if (isJpeg) {
                PROPBAG2 opts[2]{};
                opts[0].pstrName = const_cast<LPOLESTR>(L"ImageQuality");
                opts[1].pstrName = const_cast<LPOLESTR>(L"JpegYCrCbSubsampling");
                VARIANT vals[2]{};
                vals[0].vt = VT_R4;
                vals[0].fltVal = static_cast<float>(quality) / 100.0f;
                vals[1].vt = VT_UI1;
                vals[1].bVal = static_cast<BYTE>(WICJpegYCrCbSubsampling444);
                if (FAILED(props->Write(2, opts, vals))) {
                    props->Write(1, opts, vals);      // repli : qualité seule si sous-échantillonnage non pris en charge
                }
            } else {
                PROPBAG2 opt{};
                opt.pstrName = const_cast<LPOLESTR>(L"FilterOption");
                VARIANT val{};
                val.vt = VT_UI1;
                val.bVal = static_cast<BYTE>(WICPngFilterSub);
                props->Write(1, &opt, &val);
            }
        }
        if (FAILED(frame->Initialize(props.ptr))) return false;
        if (FAILED(frame->SetSize(static_cast<UINT>(w), static_cast<UINT>(h)))) return false;

        WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
        if (FAILED(frame->SetPixelFormat(&pf))) return false;

        HRESULT hrWrite = E_FAIL;
        if (IsEqualGUID(pf, GUID_WICPixelFormat32bppBGRA)) {
            const UINT stride = static_cast<UINT>(w) * 4u;
            hrWrite = frame->WritePixels(static_cast<UINT>(h), stride, stride * static_cast<UINT>(h),
                                         const_cast<BYTE*>(reinterpret_cast<const BYTE*>(bgra)));
        } else if (IsEqualGUID(pf, GUID_WICPixelFormat24bppBGR)) {
            // WIC JPEG attend 24bppBGR : compactage rapide BGRA -> BGR (sans inversion de canaux, ~0,5 ms en 1080p RAM cachée).
            const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
            bgrScratch_.resize(n * 3);
            uint8_t* dst = bgrScratch_.data();
            const uint8_t* src = bgra;
            for (size_t i = 0; i < n; ++i) {
                dst[0] = src[0];
                dst[1] = src[1];
                dst[2] = src[2];
                dst += 3;
                src += 4;
            }
            const UINT stride = static_cast<UINT>(w) * 3u;
            hrWrite = frame->WritePixels(static_cast<UINT>(h), stride, stride * static_cast<UINT>(h), bgrScratch_.data());
        } else {
            ComGuard<IWICBitmap> srcBmp;
            const UINT stride = static_cast<UINT>(w) * 4u;
            if (SUCCEEDED(factory_->CreateBitmapFromMemory(static_cast<UINT>(w), static_cast<UINT>(h), GUID_WICPixelFormat32bppBGRA,
                                                           stride, stride * static_cast<UINT>(h),
                                                           const_cast<BYTE*>(reinterpret_cast<const BYTE*>(bgra)), srcBmp.put()))) {
                ComGuard<IWICFormatConverter> conv;
                if (SUCCEEDED(factory_->CreateFormatConverter(conv.put())) &&
                    SUCCEEDED(conv->Initialize(srcBmp.ptr, pf, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                    hrWrite = frame->WriteSource(conv.ptr, nullptr);
                }
            }
        }
        if (FAILED(hrWrite)) return false;
        if (FAILED(frame->Commit())) return false;
        if (FAILED(encoder->Commit())) return false;

        STATSTG stat{};
        if (FAILED(stream->Stat(&stat, STATFLAG_NONAME))) return false;
        const size_t bytes = static_cast<size_t>(stat.cbSize.QuadPart);
        if (bytes < 4 || bytes > 64u * 1024u * 1024u) return false;

        HGLOBAL hMem = nullptr;
        if (FAILED(GetHGlobalFromStream(stream.ptr, &hMem)) || !hMem) return false;
        const void* raw = GlobalLock(hMem);
        if (!raw) return false;
        out.resize(bytes);
        std::memcpy(out.data(), raw, bytes);
        GlobalUnlock(hMem);
        return true;
    }

    bool initTried_ = false;
    bool comOwned_ = false;
    ComGuard<IWICImagingFactory> factory_;
    std::vector<uint8_t> bgrScratch_;
    std::vector<uint8_t> fallbackScratch_;
};
#endif

// ---------------------------------------------------------------- détection du port --flux-web

inline int parseFluxPortFromArgs(const std::string& cmdLine, const char* envVal) {
    const std::string flag = "--flux-web";
    size_t pos = cmdLine.find(flag);
    while (pos != std::string::npos) {
        const size_t after = pos + flag.size();
        const bool startOk = (pos == 0 || std::isspace(static_cast<unsigned char>(cmdLine[pos - 1])) || cmdLine[pos - 1] == '"');
        if (startOk && after < cmdLine.size() && (std::isspace(static_cast<unsigned char>(cmdLine[after])) || cmdLine[after] == '=')) {
            size_t i = after;
            while (i < cmdLine.size() && (std::isspace(static_cast<unsigned char>(cmdLine[i])) || cmdLine[i] == '=' || cmdLine[i] == '"')) ++i;
            const int port = std::atoi(cmdLine.c_str() + i);
            if (port >= 1 && port <= 65535) return port;
        }
        pos = cmdLine.find(flag, after);
    }
    if (envVal && envVal[0]) {
        const int port = std::atoi(envVal);
        if (port >= 1 && port <= 65535) return port;
    }
    return 0;
}

#ifdef _WIN32
inline int detectFluxPort() {
    const char* cl = GetCommandLineA();
    return parseFluxPortFromArgs(cl ? std::string(cl) : std::string(), std::getenv("UNIVERS_FLUX_WEB"));
}

// ---------------------------------------------------------------- serveur TCP loopback 127.0.0.1 (thread-safe)

class Server {
public:
    Server() = default;
    ~Server() { stop(); }
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    bool start(int port) {
        std::lock_guard<std::mutex> lock(mtx_);
        stopLocked();
        if (port < 1 || port > 65535) return false;
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
        wsaReady_ = true;

        SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { stopLocked(); return false; }

        int one = 1;
        ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof(one));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(port));
        if (::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
            ::closesocket(s);
            stopLocked();
            return false;
        }
        if (::bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
            ::listen(s, 2) == SOCKET_ERROR) {
            ::closesocket(s);
            stopLocked();
            return false;
        }
        u_long nb = 1;
        ::ioctlsocket(s, FIONBIO, &nb);
        listen_ = s;
        port_ = port;
        listening_.store(true, std::memory_order_release);
        return true;
    }

    void stop() {
        std::lock_guard<std::mutex> lock(mtx_);
        stopLocked();
    }

    bool isListening() const { return listening_.load(std::memory_order_acquire); }
    bool hasClient() const { return hasClient_.load(std::memory_order_acquire); }
    int port() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return port_;
    }

    // Accepte un client loopback (un seul à la fois) et lit toutes les lignes JSON disponibles.
    void poll(std::vector<WebCmd>& cmds) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!pendingCmds_.empty()) {
            cmds.insert(cmds.end(), std::make_move_iterator(pendingCmds_.begin()), std::make_move_iterator(pendingCmds_.end()));
            pendingCmds_.clear();
        }
        if (listen_ == INVALID_SOCKET) return;
        // Accepter un nouveau client si aucun n'est connecté (ou rejeter proprement si occupé).
        for (;;) {
            sockaddr_in peer{};
            int plen = sizeof(peer);
            SOCKET c = ::accept(listen_, reinterpret_cast<sockaddr*>(&peer), &plen);
            if (c == INVALID_SOCKET) break;
            if (client_ != INVALID_SOCKET) {
                // Un nouveau client remplace un éventuel client mort ; sinon on ferme l'excédent.
                char peek = 0;
                const int r = ::recv(client_, &peek, 1, MSG_PEEK);
                if (r == 0 || (r == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK)) {
                    drainClientRxLocked(cmds);
                    closeClientLocked();
                } else {
                    ::closesocket(c);
                    continue;
                }
            }
            int one = 1;
            ::setsockopt(c, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one), sizeof(one));
            int sndBuf = 4 * 1024 * 1024;      // 4 Mio pour laisser passer un PNG 1440p sans perte sans blocage WSAEWOULDBLOCK
            ::setsockopt(c, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&sndBuf), sizeof(sndBuf));
            u_long nb = 1;
            ::ioctlsocket(c, FIONBIO, &nb);
            client_ = c;
            hasClient_.store(true, std::memory_order_release);
            rxBuf_.clear();
        }
        if (client_ == INVALID_SOCKET) return;
        if (drainClientRxLocked(cmds)) closeClientLocked();
    }

    // Envoie un paquet cadré [4B LE len][1B type][payload]. Thread-safe : appelable depuis le fil d'encodage.
    bool sendFrame(uint8_t type, const uint8_t* payload, size_t len) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (client_ == INVALID_SOCKET) return false;
        packFrame(type, payload, len, txBuf_);
        const char* p = reinterpret_cast<const char*>(txBuf_.data());
        size_t sent = 0;
        const size_t total = txBuf_.size();
        const int maxWaits = (type == kTypeJpeg) ? 4 : 25;      // ~40 ms JPEG, ~250 ms PNG ou état
        int waits = 0;
        while (sent < total) {
            const int n = ::send(client_, p + sent, static_cast<int>(std::min<size_t>(total - sent, 65536)), 0);
            if (n > 0) {
                sent += static_cast<size_t>(n);
                continue;
            }
            const int err = (n == SOCKET_ERROR) ? WSAGetLastError() : 0;
            if (n == SOCKET_ERROR && err == WSAEWOULDBLOCK) {
                if (sent == 0 && type == kTypeJpeg && waits >= 1) return true;      // tampon plein avant envoi : on saute proprement cette image
                if (++waits > maxWaits) {
                    drainClientRxLocked(pendingCmds_);
                    closeClientLocked();      // envoi partiel bloqué : fermeture propre pour resynchroniser le pont
                    return false;
                }
                fd_set wfds;
                FD_ZERO(&wfds);
                FD_SET(client_, &wfds);
                timeval tv{};
                tv.tv_usec = 10000;      // 10 ms
                ::select(0, nullptr, &wfds, nullptr, &tv);
                continue;
            }
            drainClientRxLocked(pendingCmds_);
            closeClientLocked();
            return false;
        }
        return true;
    }

    bool sendState(const std::string& json) {
        return sendFrame(kTypeState, reinterpret_cast<const uint8_t*>(json.data()), json.size());
    }

private:
    void stopLocked() {
        closeClientLocked();
        if (listen_ != INVALID_SOCKET) {
            ::closesocket(listen_);
            listen_ = INVALID_SOCKET;
        }
        listening_.store(false, std::memory_order_release);
        if (wsaReady_) {
            WSACleanup();
            wsaReady_ = false;
        }
        port_ = 0;
    }

    bool drainClientRxLocked(std::vector<WebCmd>& cmds) {
        if (client_ == INVALID_SOCKET) return false;
        char tmp[4096];
        bool disconnected = false;
        for (;;) {
            const int n = ::recv(client_, tmp, sizeof(tmp), 0);
            if (n > 0) {
                if (rxBuf_.size() + static_cast<size_t>(n) > 65536) {
                    disconnected = true;
                    break;
                }
                rxBuf_.append(tmp, static_cast<size_t>(n));
            } else if (n == 0) {
                disconnected = true;
                break;
            } else {
                const int err = WSAGetLastError();
                if (err != WSAEWOULDBLOCK) disconnected = true;
                break;
            }
        }
        size_t start = 0;
        for (;;) {
            const size_t nl = rxBuf_.find('\n', start);
            if (nl == std::string::npos) break;
            std::string line = rxBuf_.substr(start, nl - start);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            WebCmd cmd;
            if (parseCommand(line, cmd)) cmds.push_back(std::move(cmd));
            start = nl + 1;
        }
        if (start > 0) rxBuf_.erase(0, start);
        return disconnected;
    }

    void closeClientLocked() {
        if (client_ != INVALID_SOCKET) {
            ::closesocket(client_);
            client_ = INVALID_SOCKET;
        }
        hasClient_.store(false, std::memory_order_release);
        rxBuf_.clear();
    }

    mutable std::mutex mtx_;
    std::atomic<bool> listening_{false};
    std::atomic<bool> hasClient_{false};
    bool wsaReady_ = false;
    int port_ = 0;
    SOCKET listen_ = INVALID_SOCKET;
    SOCKET client_ = INVALID_SOCKET;
    std::string rxBuf_;
    std::vector<uint8_t> txBuf_;
    std::vector<WebCmd> pendingCmds_;
};
#endif

}  // namespace univers::flux_web
