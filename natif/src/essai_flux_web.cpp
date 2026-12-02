// Contrôle 100 % CPU du serveur de flux web local (flux_web.h) :
//   - parseur JSON des commandes client (souris, clavier, tactile, goto, action, resize borné, quit, entrées malformées) ;
//   - cadrage binaire [uint32 LE taille][uint8 type][charge utile] ;
//   - sérialisation JSON d'état ;
//   - encodage JPEG réel en mémoire (stb_image_write, FF D8 ... FF D9) ;
//   - aller-retour TCP loopback 127.0.0.1 sous Windows.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "flux_web.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace univers::flux_web;

namespace {

int gFail = 0;

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "ECHEC : %s\n", msg);
        ++gFail;
    }
}

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void testParser() {
    WebCmd c;

    check(parseCommand(R"({"t":"mouse_move","x":640.5,"y":360.25})", c), "mouse_move valide");
    check(c.type == CmdType::MouseMove && std::fabs(c.x - 640.5) < 1e-9 && std::fabs(c.y - 360.25) < 1e-9, "mouse_move valeurs");

    check(parseCommand(R"({"t":"mouse_btn","b":1,"down":true,"x":120,"y":88})", c), "mouse_btn droit down");
    check(c.type == CmdType::MouseBtn && c.button == 1 && c.down && std::fabs(c.x - 120.0) < 1e-9 && std::fabs(c.y - 88.0) < 1e-9, "mouse_btn valeurs");

    check(parseCommand(R"({"t":"mouse_btn","b":9,"down":false,"x":0,"y":0})", c), "mouse_btn borne");
    check(c.type == CmdType::MouseBtn && c.button == 2 && !c.down, "mouse_btn clamp [0..2]");

    check(parseCommand(R"({"t":"wheel","dy":-1.5,"ctrl":true,"x":400,"y":300})", c), "wheel ctrl");
    check(c.type == CmdType::Wheel && std::fabs(c.dy + 1.5) < 1e-9 && c.ctrl, "wheel valeurs");

    check(parseCommand(R"({"t":"key","vk":72,"down":true})", c), "key H");
    check(c.type == CmdType::Key && c.vk == 72 && c.down, "key valeurs");

    check(parseCommand(R"({"t":"text","s":"Androm\u00e8de"})", c), "text unicode escape");
    check(c.type == CmdType::Text && c.text == "Andromède", "text UTF-8 decode");

    check(parseCommand(R"({"t":"orbit","dx":12.5,"dy":-4.25})", c), "orbit");
    check(c.type == CmdType::Orbit && std::fabs(c.dx - 12.5) < 1e-9 && std::fabs(c.dy + 4.25) < 1e-9, "orbit valeurs");

    check(parseCommand(R"({"t":"zoom","factor":1.25})", c), "zoom");
    check(c.type == CmdType::Zoom && std::fabs(c.factor - 1.25) < 1e-9, "zoom valeur");
    check(!parseCommand(R"({"t":"zoom","factor":0})", c), "zoom <= 0 rejete");
    check(!parseCommand(R"({"t":"zoom","factor":-2})", c), "zoom negatif rejete");

    check(parseCommand(R"({"t":"goto","name":"Sagittarius A*"})", c), "goto Sgr A*");
    check(c.type == CmdType::Goto && c.text == "Sagittarius A*", "goto nom");

    check(parseCommand(R"({"t":"action","cmd":"belts"})", c), "action belts");
    check(c.type == CmdType::Action && c.text == "belts", "action cmd");

    check(parseCommand(R"({"t":"resize","w":1920,"h":1080,"q":85})", c), "resize normal");
    check(c.type == CmdType::Resize && c.w == 1920 && c.h == 1080 && c.q == 85, "resize valeurs");

    check(parseCommand(R"({"t":"resize","w":100,"h":200,"q":5})", c), "resize borne basse");
    check(c.type == CmdType::Resize && c.w == kMinW && c.h == kMinH && c.q == kMinQ, "resize clamp min [360,360,20]");

    check(parseCommand(R"({"t":"resize","w":7680,"h":4320,"q":150})", c), "resize borne haute");
    check(c.type == CmdType::Resize && c.w == kMaxW && c.h == kMaxH && c.q == kMaxQ && kMaxQ == 98, "resize clamp max [1920,1080,98]");

    check(parseCommand(R"({"t":"resize","q":65})", c), "resize qualite seule");
    check(c.type == CmdType::Resize && c.w == 0 && c.h == 0 && c.q == 65, "resize qualite seule valeurs");

    check(parseCommand(R"({"t":"quit"})", c), "quit");
    check(c.type == CmdType::Quit, "quit type");

    // Entrées malformées ou hostiles : doivent renvoyer false sans jamais planter.
    const char* bad[] = {
        "",
        "{",
        "}",
        "not json",
        R"({"t":"inconnu"})",
        R"({"t":"mouse_move","x":10})",
        R"({"t":"mouse_btn","b":0})",
        R"({"t":"goto","name":""})",
        R"({"t":"action"})",
        R"({"t":"resize"})",
        R"({"t":"text","s":"chaine non fermee)",
        R"({"t":"text","s":"\uZZZZ"})",
        R"({"t":"orbit","dx":NaN,"dy":1})",
        R"({"t":"mouse_move","x":1e999,"y":0})",
    };
    for (const char* s : bad) {
        check(!parseCommand(s, c), "entree malformee rejetee");
    }
    std::string huge(70000, 'a');
    check(!parseCommand(huge, c), "entree > 64 Ko rejetee");
}

void testFramingAndState() {
    const std::string payload = R"({"ok":true})";
    std::vector<uint8_t> frame;
    packFrame(kTypeState, reinterpret_cast<const uint8_t*>(payload.data()), payload.size(), frame);
    check(frame.size() == 5 + payload.size(), "taille trame = 5 + charge");
    check(readLe32(frame.data()) == payload.size(), "en-tete uint32 LE = taille charge");
    check(frame[4] == kTypeState, "type octet = 2");
    check(std::memcmp(frame.data() + 5, payload.data(), payload.size()) == 0, "charge identique");

    packFrame(kTypeJpeg, nullptr, 0, frame);
    check(frame.size() == 5 && readLe32(frame.data()) == 0 && frame[4] == kTypeJpeg, "trame vide");

    const std::string st = buildStateJson("Andromède \"M31\"", "2,54 millions d'al", "2 décembre 2026", 59.84, true, false, true);
    check(st.find(R"("target":"Andromède \"M31\"")") != std::string::npos, "state target echappe");
    check(st.find(R"("fps":59.8)") != std::string::npos, "state fps");
    check(st.find(R"("cinema":true)") != std::string::npos, "state cinema");
    check(st.find(R"("belts":false)") != std::string::npos, "state belts");
    check(st.find(R"("paused":true)") != std::string::npos, "state paused");

    check(parseFluxPortFromArgs(R"("C:\dev\UniversPC.exe" --flux-web 8766)", nullptr) == 8766, "port CLI espace");
    check(parseFluxPortFromArgs(R"(UniversPC.exe --flux-web=9012)", nullptr) == 9012, "port CLI egal");
    check(parseFluxPortFromArgs(R"(UniversPC.exe)", "8770") == 8770, "port env fallback");
    check(parseFluxPortFromArgs(R"(UniversPC.exe --flux-web 99999)", nullptr) == 0, "port hors borne rejete");
    check(parseFluxPortFromArgs(R"(UniversPC.exe)", nullptr) == 0, "port absent");
}

void testJpegEncoding() {
    const int w = 96, h = 64;
    std::vector<uint8_t> rgb(static_cast<size_t>(w) * h * 3);
    std::vector<uint8_t> bgra(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            const uint8_t r = static_cast<uint8_t>((x * 255) / (w - 1));
            const uint8_t g = static_cast<uint8_t>((y * 255) / (h - 1));
            const uint8_t b = static_cast<uint8_t>(((x + y) % 16 == 0) ? 255 : 24);
            rgb[i * 3 + 0] = r;
            rgb[i * 3 + 1] = g;
            rgb[i * 3 + 2] = b;
            bgra[i * 4 + 0] = b;
            bgra[i * 4 + 1] = g;
            bgra[i * 4 + 2] = r;
            bgra[i * 4 + 3] = 255;
        }
    }

    std::vector<uint8_t> jpgRgb, jpgLow, jpgHigh, scratch;
    check(encodeJpegRgb(rgb.data(), w, h, 80, jpgRgb), "encodeJpegRgb reussi");
    check(jpgRgb.size() > 200, "JPEG taille > 200 octets");
    check(jpgRgb[0] == 0xFFu && jpgRgb[1] == 0xD8u, "JPEG en-tete FF D8");
    check(jpgRgb[jpgRgb.size() - 2] == 0xFFu && jpgRgb[jpgRgb.size() - 1] == 0xD9u, "JPEG fin FF D9");

    check(encodeJpegFromBgra(bgra.data(), w, h, 30, scratch, jpgLow), "encodeJpegFromBgra q=30");
    check(encodeJpegFromBgra(bgra.data(), w, h, 92, scratch, jpgHigh), "encodeJpegFromBgra q=92");
    check(jpgLow[0] == 0xFFu && jpgLow[1] == 0xD8u && jpgLow[jpgLow.size() - 2] == 0xFFu && jpgLow[jpgLow.size() - 1] == 0xD9u, "JPEG BGRA q=30 marqueurs");
    check(jpgHigh[0] == 0xFFu && jpgHigh[1] == 0xD8u && jpgHigh[jpgHigh.size() - 2] == 0xFFu && jpgHigh[jpgHigh.size() - 1] == 0xD9u, "JPEG BGRA q=92 marqueurs");
    check(jpgHigh.size() > jpgLow.size(), "JPEG q=92 plus gros que q=30");
}

#ifdef _WIN32
bool recvExact(SOCKET s, uint8_t* dst, size_t n) {
    size_t got = 0;
    while (got < n) {
        const int r = ::recv(s, reinterpret_cast<char*>(dst + got), static_cast<int>(n - got), 0);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
    }
    return true;
}

void testLoopbackSocket() {
    Server srv;
    int port = 0;
    for (int p = 54810; p < 54860; ++p) {
        if (srv.start(p)) { port = p; break; }
    }
    check(port > 0 && srv.isListening(), "demarrage serveur loopback 127.0.0.1");
    if (port == 0) return;

    SOCKET cli = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(cli != INVALID_SOCKET, "creation socket client");
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    check(::connect(cli, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "connexion client loopback");

    const char* msg = "{\"t\":\"goto\",\"name\":\"Pluton\"}\n{\"t\":\"quit\"}\n";
    check(::send(cli, msg, static_cast<int>(std::strlen(msg)), 0) == static_cast<int>(std::strlen(msg)), "envoi commandes JSON");

    std::vector<WebCmd> cmds;
    for (int tries = 0; tries < 50 && cmds.size() < 2; ++tries) {
        srv.poll(cmds);
        if (cmds.size() < 2) Sleep(5);
    }
    check(srv.hasClient(), "client accepte");
    check(cmds.size() == 2, "2 commandes recues");
    if (cmds.size() == 2) {
        check(cmds[0].type == CmdType::Goto && cmds[0].text == "Pluton", "commande 1 = goto Pluton");
        check(cmds[1].type == CmdType::Quit, "commande 2 = quit");
    }

    const std::string st = buildStateJson("Pluton", "39,5 UA", "2 décembre 2026", 60.0, false, true, false);
    check(srv.sendState(st), "envoi paquet etat JSON");
    uint8_t hdr[5] = {};
    check(recvExact(cli, hdr, 5), "reception en-tete 5 octets");
    const uint32_t sz = readLe32(hdr);
    check(sz == st.size() && hdr[4] == kTypeState, "en-tete paquet etat conforme");
    std::string body(sz, '\0');
    check(recvExact(cli, reinterpret_cast<uint8_t*>(body.data()), sz), "reception charge etat");
    check(body == st, "charge etat identique");

    ::closesocket(cli);
    srv.stop();
}

void testWicEncoders() {
    WicEncoder enc;
    check(enc.wicAvailable(), "Windows WIC disponible");

    // 1. JPEG 4:4:4 BGRA sur mire 1920x1080 (étoiles fines + texte/grille contrastée)
    const int jw = 1920, jh = 1080;
    std::vector<uint8_t> bgra1080(static_cast<size_t>(jw) * jh * 4);
    for (int y = 0; y < jh; ++y) {
        for (int x = 0; x < jw; ++x) {
            const size_t i = (static_cast<size_t>(y) * jw + x) * 4;
            const bool star = ((x * 73 + y * 137) % 997) == 0;
            const bool grid = (x % 120 == 0) || (y % 120 == 0);
            bgra1080[i + 0] = star ? 255 : static_cast<uint8_t>(12 + (y * 40) / jh);
            bgra1080[i + 1] = star ? 240 : (grid ? 180 : static_cast<uint8_t>(8 + (x * 30) / jw));
            bgra1080[i + 2] = star ? 220 : (grid ? 255 : 10);
            bgra1080[i + 3] = 255;
        }
    }
    std::vector<uint8_t> jpgOut;
    // Préchauffage COM/WIC + mesure d'une trame 1080p
    check(enc.encodeJpegBgra(bgra1080.data(), jw, jh, 90, jpgOut), "WIC JPEG 1920x1080 prechauffage");
    const auto t0 = std::chrono::steady_clock::now();
    check(enc.encodeJpegBgra(bgra1080.data(), jw, jh, 90, jpgOut), "WIC JPEG 4:4:4 1920x1080");
    const double jpgMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    check(jpgOut.size() > 4096, "WIC JPEG 1080p taille > 4 Ko");
    check(jpgOut.size() >= 4 && jpgOut[0] == 0xFFu && jpgOut[1] == 0xD8u, "WIC JPEG en-tete FF D8");
    check(jpgOut.size() >= 4 && jpgOut[jpgOut.size() - 2] == 0xFFu && jpgOut[jpgOut.size() - 1] == 0xD9u, "WIC JPEG fin FF D9");
    std::printf("  WIC JPEG 4:4:4 1920x1080 q=90 : %.2f ms, %zu octets\n", jpgMs, jpgOut.size());

    // 2. PNG sans perte BGRA (kTypePng = 3) sur mire 1280x720
    const int pw = 1280, ph = 720;
    std::vector<uint8_t> bgra720(static_cast<size_t>(pw) * ph * 4);
    for (int y = 0; y < ph; ++y) {
        for (int x = 0; x < pw; ++x) {
            const size_t i = (static_cast<size_t>(y) * pw + x) * 4;
            bgra720[i + 0] = static_cast<uint8_t>((x ^ y) & 0x3F);
            bgra720[i + 1] = static_cast<uint8_t>((y * 120) / ph);
            bgra720[i + 2] = static_cast<uint8_t>((x * 160) / pw);
            bgra720[i + 3] = 255;
        }
    }
    std::vector<uint8_t> pngOut;
    const auto t1 = std::chrono::steady_clock::now();
    check(enc.encodePngBgra(bgra720.data(), pw, ph, pngOut), "WIC PNG sans perte 1280x720");
    const double pngMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count();
    static const uint8_t kPngSig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    check(pngOut.size() > 1024 && std::memcmp(pngOut.data(), kPngSig, 8) == 0, "WIC PNG signature 89 50 4E 47 0D 0A 1A 0A");
    std::printf("  WIC PNG sans perte 1280x720 : %.2f ms, %zu octets (kTypePng=%u)\n", pngMs, pngOut.size(), static_cast<unsigned>(kTypePng));

    // Vérification cadrage binaire type 3 (PNG)
    std::vector<uint8_t> framed;
    packFrame(kTypePng, pngOut.data(), pngOut.size(), framed);
    check(framed.size() == 5 + pngOut.size() && readLe32(framed.data()) == pngOut.size() && framed[4] == kTypePng, "cadrage binaire kTypePng=3");
}

void testConcurrentLoopback() {
    Server srv;
    int port = 0;
    for (int p = 54860; p < 54910; ++p) {
        if (srv.start(p)) { port = p; break; }
    }
    check(port > 0 && srv.isListening(), "demarrage serveur concurrent 127.0.0.1");
    if (port == 0) return;

    SOCKET cli = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(cli != INVALID_SOCKET, "socket client concurrent");
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    check(::connect(cli, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0, "connexion client concurrent");

    std::vector<WebCmd> cmds;
    for (int i = 0; i < 40 && !srv.hasClient(); ++i) {
        srv.poll(cmds);
        if (!srv.hasClient()) Sleep(5);
    }
    check(srv.hasClient(), "client concurrent accepte");

    constexpr int kJpegs = 12;
    const std::vector<uint8_t> fakeJpeg = {0xFFu, 0xD8u, 0x01u, 0x02u, 0x03u, 0xFFu, 0xD9u};
    const std::vector<uint8_t> fakePng = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au, 0x42u};
    std::atomic<bool> senderDone{false};

    // Fil d'encodage concurrent : envoie kJpegs JPEG puis 1 PNG sans perte pendant que le fil principal appelle poll() + sendState().
    std::thread sender([&]() {
        for (int i = 0; i < kJpegs; ++i) {
            srv.sendFrame(kTypeJpeg, fakeJpeg.data(), fakeJpeg.size());
            Sleep(1);
        }
        srv.sendFrame(kTypePng, fakePng.data(), fakePng.size());
        senderDone.store(true, std::memory_order_release);
    });

    // Fil client : envoie 6 commandes et relit toutes les trames cadrées jusqu'à voir le PNG final.
    int rxJpeg = 0, rxPng = 0, rxState = 0;
    std::thread reader([&]() {
        for (int i = 0; i < 6; ++i) {
            const char* cmd = "{\"t\":\"orbit\",\"dx\":1.5,\"dy\":-0.5}\n";
            ::send(cli, cmd, static_cast<int>(std::strlen(cmd)), 0);
        }
        while (rxPng < 1) {
            uint8_t hdr[5] = {};
            if (!recvExact(cli, hdr, 5)) break;
            const uint32_t sz = readLe32(hdr);
            std::vector<uint8_t> buf(sz);
            if (sz > 0 && !recvExact(cli, buf.data(), sz)) break;
            if (hdr[4] == kTypeJpeg) ++rxJpeg;
            else if (hdr[4] == kTypePng && buf == fakePng) ++rxPng;
            else if (hdr[4] == kTypeState) ++rxState;
        }
    });

    while (!senderDone.load(std::memory_order_acquire) || cmds.size() < 6) {
        srv.poll(cmds);
        srv.sendState(buildStateJson("Soleil", "1 UA", "2 décembre 2026", 60.0, false, true, true));
        Sleep(2);
    }
    sender.join();
    reader.join();

    check(cmds.size() == 6, "6 commandes recues en concurrence");
    check(rxJpeg == kJpegs, "toutes les trames JPEG recues intactes en concurrence");
    check(rxPng == 1, "trame PNG sans perte recue intacte en concurrence");
    check(rxState >= 1, "au moins 1 etat JSON recu en concurrence");

    ::closesocket(cli);
    srv.stop();
}
#endif

}  // namespace

int main() {
    testParser();
    testFramingAndState();
    testJpegEncoding();
#ifdef _WIN32
    testLoopbackSocket();
    testWicEncoders();
    testConcurrentLoopback();
#endif
    if (gFail > 0) {
        std::fprintf(stderr, "essai_flux_web : %d ECHEC(S)\n", gFail);
        return 1;
    }
    std::printf("essai_flux_web : PASSE (parseur JSON, cadrage binaire, JPEG 4:4:4 WIC, PNG sans perte, loopback concurrent 127.0.0.1)\n");
    return 0;
}
