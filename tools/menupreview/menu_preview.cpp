// Renders the Tire Wear pages of the Shared Mod UI v2 menu (and a blown tire notice) to PNG files,
// off the game. Windows only; cross-built by scripts/build-menu-preview-on-mac.sh.
//   menu_preview.exe [out_dir] [locale]      default: current dir, pt_br
// Includes shared_menu.cpp itself to reach its module callbacks; the INI path does not exist, so the
// menu shows the defaults.
#include "../../src/shared_menu.cpp"

#include <wincodec.h>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "hub_state.h"
#include "menu_draw.h"
#include "panel_surface.h"

namespace {

IWICImagingFactory* g_wic = nullptr;

bool SavePng(const std::wstring& path, std::vector<unsigned char>& bgra, UINT w, UINT h) {
    // The renderer leaves the background translucent: flatten it on a dark base so the PNG reads anywhere.
    for (size_t i = 0; i < bgra.size(); i += 4) {
        const unsigned a = bgra[i + 3];
        for (int c = 0; c < 3; ++c) bgra[i + c] = static_cast<unsigned char>(bgra[i + c] + 20 * (255 - a) / 255);
        bgra[i + 3] = 255;
    }
    IWICStream* st = nullptr;
    IWICBitmapEncoder* enc = nullptr;
    IWICBitmapFrameEncode* fr = nullptr;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    const UINT pitch = w * 4;
    const bool ok = SUCCEEDED(g_wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
                    SUCCEEDED(g_wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
                    SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
                    SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) &&
                    SUCCEEDED(fr->SetSize(w, h)) && SUCCEEDED(fr->SetPixelFormat(&fmt)) &&
                    SUCCEEDED(fr->WritePixels(h, pitch, pitch * h, bgra.data())) && SUCCEEDED(fr->Commit()) &&
                    SUCCEEDED(enc->Commit());
    if (fr) fr->Release();
    if (enc) enc->Release();
    if (st) st->Release();
    return ok;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : L".";
    std::string locale = "pt_br";
    if (argc > 2) {
        for (const wchar_t* p = argv[2]; *p; ++p) locale += static_cast<char>(*p);
        locale = locale.substr(5);
    }
    std::filesystem::create_directories(out);
    shared_menu::g_hooks.ini = L"preview-does-not-exist.ini";

    bf::shared::Module module;
    bf::copy_utf8(module.id, "ets2_tire_wear");
    bf::copy_utf8(module.name, "Tire Wear");
    module.read = &shared_menu::Read;
    module.defaults = &shared_menu::Defaults;
    module.apply = &shared_menu::Apply;
    module.hud = &shared_menu::ReadHud;
    bf::shared::Registry registry;
    if (!registry.join(module)) return 3;
    // Optional second participant: the real Brake Fade DLL next to the exe, as the game would load it.
    SetEnvironmentVariableA("BF_TEST_MODE", "1");
    bf::shared::Registry brake_registry;
    if (HMODULE brake = LoadLibraryW((out / L"brake_fade_br.dll").c_str())) {
        using Get = bool (*)(bf::shared::Module*);
        auto get = reinterpret_cast<Get>(GetProcAddress(brake, "bf_ui_module_v2"));
        bf::shared::Module bm;
        if (get && get(&bm)) brake_registry.join(bm);
    }

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic)))) return 4;
    int rc = 0;
    {
        bf::ui::PanelSurface surface;
        if (!surface.initialize()) return 5;
        std::printf("GPU: %s\n", surface.hardware() ? "hardware" : "WARP");
        bf::ui::Menu menu;
        std::vector<unsigned char> pixels;
        bool open = true;
        surface.render_menu(menu, registry, locale, 1200, 900, .85f, pixels, open);  // warm-up
        for (int page = 0; page < 3 && !rc; ++page) {
            menu.preview_page(page);
            if (!surface.render_menu(menu, registry, locale, 1200, 900, .85f, pixels, open)) { rc = 6; break; }
            const auto path = out / (L"tirewear_page" + std::to_wstring(page + 1) + L".png");
            if (!SavePng(path.wstring(), pixels, 1200, 900)) { rc = 7; break; }
            std::printf("%ls OK\n", path.c_str());
        }
        if (!rc) {
            // The blown tire notice, as the shared frontend draws it.
            shared_menu::ShowNotice("Pneu estourado!", "Caminh\xC3\xA3o: eixo 2, lado esquerdo.\nTroque o pneu na oficina.", 30);
            bf::shared::Hud hud;
            if (!shared_menu::ReadHud(locale.c_str(), &hud) || !hud.notice) rc = 8;
            int w = 0, h = 0;
            surface.set_locale(locale);
            if (!rc && !surface.render(hud.title, hud.body, 1080, 1.f, pixels, w, h)) rc = 9;
            if (!rc && !SavePng((out / L"tirewear_notice.png").wstring(), pixels, w, h)) rc = 10;
            if (!rc) std::printf("notice OK\n");
        }
        if (!rc) {
            // A Brake Fade-style fixed HUD (two bars and the shortcut hint), as the shared frontend draws it.
            bf::shared::Hud hud;
            bf::copy_utf8(hud.title, "Freios");
            bf::copy_utf8(hud.body, "Normal\nShift+F12 menu  \xC2\xB7  Shift+F9 ocultar");
            hud.fixed = true;
            hud.bar_count = 2;
            const char* labels[] = {"Caminh\xC3\xA3o", "Carreta"};
            for (int i = 0; i < 2; ++i) {
                bf::copy_utf8(hud.bars[i].label, labels[i]);
                bf::copy_utf8(hud.bars[i].efficiency_label, "Efici\xC3\xAAncia");
                hud.bars[i].temperature = i ? 180.f : 320.f;
                hud.bars[i].efficiency = i ? 1.f : .93f;
                hud.bars[i].progress = i ? .1f : .35f;
            }
            int w = 0, h = 0;
            if (!surface.render_fixed({hud}, 1080, pixels, w, h, .8f)) rc = 11;
            if (!rc && !SavePng((out / L"brake_hud.png").wstring(), pixels, w, h)) rc = 12;
            if (!rc) std::printf("fixed HUD OK %dx%d\n", w, h);
        }
    }
    if (!rc) {
        // Mod Hub tab with the real catalog (mod-hub web/catalog.json next to the PNGs), as an ETS2 1.62.3.3 session.
        std::ifstream f(out / L"catalog.json");
        std::stringstream text;
        text << f.rdbuf();
        bf::hub::Catalog catalog;
        if (bf::hub::parse_catalog(text.str(), catalog)) {
            bf::hub::preview(catalog, bf::hub::Status::Online, static_cast<uint64_t>(std::time(nullptr)), "ets2", "1.62.3.3");
            bf::ui::PanelSurface surface;
            if (!surface.initialize()) return 11;
            bf::ui::Menu menu;
            std::vector<unsigned char> pixels;
            bool open = true;
            const char* expanded[] = {"", "ets2-tire-wear", "ets2-truck-dirt"};
            const wchar_t* names[] = {L"tirewear_hub.png", L"tirewear_hub_expanded.png", L"tirewear_hub_dirt.png"};
            surface.render_menu(menu, registry, locale, 1200, 900, .85f, pixels, open);
            for (int i = 0; i < 3 && !rc; ++i) {
                menu.preview_hub(expanded[i]);
                if (!surface.render_menu(menu, registry, locale, 1200, 900, .85f, pixels, open)) { rc = 12; break; }
                if (!SavePng((out / names[i]).wstring(), pixels, 1200, 900)) { rc = 13; break; }
                std::printf("%ls OK\n", names[i]);
            }
        } else std::printf("catalog.json missing or invalid: hub preview skipped\n");
    }
    brake_registry.leave();
    registry.leave();
    g_wic->Release();
    CoUninitialize();
    return rc;
}
