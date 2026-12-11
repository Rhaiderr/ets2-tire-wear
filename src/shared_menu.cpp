// SPDX-License-Identifier: GPL-3.0-or-later
#include "shared_menu.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <mutex>
#include <vector>

#include "i18n.h"
#include "localization.h"
#include "shared_host.h"
#include "utf8_copy.h"

namespace shared_menu {
namespace {

using bf::shared::Field;
using bf::shared::Kind;
using bf::shared::Snapshot;

// One setting of the INI. `scale`: the menu shows INI value * scale (fractions as percent).
struct Item {
    const char* id;
    const wchar_t* section;
    const wchar_t* key;
    Kind kind;
    unsigned page;
    const char* en;
    const char* pt;
    float def, lo, hi, scale;
};

constexpr const char* kPagesEn[] = {BF_TR("Blowouts"), BF_TR("Effect on the truck"), BF_TR("Force feedback")};
constexpr const char* kPagesPt[] = {"Estouros", "Efeito no caminh\xC3\xA3o", "Force feedback"};

// Defaults mirror the structs in blowout.h / effect.h and plugin.cpp's State.
constexpr Item kItems[] = {
    {"blowout_enabled", L"blowout", L"enabled", Kind::Toggle, 0, BF_TR("Tire blowouts"), "Estouro de pneus", 1, 0, 1, 1},
    {"blowout_start_wear", L"blowout", L"start_wear", Kind::Slider, 0, BF_TR("Blowouts start at wear (%)"),
     "Estouros a partir do desgaste (%)", 60, 0, 99, 100},
    {"blowout_km_at_100", L"blowout", L"km_at_100", Kind::Number, 0, BF_TR("Mean km to a blowout at full wear (100%)"),
     "Km m\xC3\xA9" "dios at\xC3\xA9 estourar com desgaste total (100%)", 300, 1, 100000, 1},
    {"blowout_curve", L"blowout", L"curve", Kind::Number, 0, BF_TR("Risk curve (higher = later, sharper)"),
     "Curva de risco (maior = mais tarde e mais brusco)", 3, 0.1f, 10, 1},

    {"effect_enabled", L"effect", L"enabled", Kind::Toggle, 1, BF_TR("A blowout affects driving"),
     "O estouro afeta a dire\xC3\xA7\xC3\xA3o", 1, 0, 1, 1},
    {"effect_pull", L"effect", L"pull", Kind::Slider, 1, BF_TR("Pull to the blown side (%)"),
     "Puxada para o lado do pneu (%)", 12, 0, 100, 100},
    {"effect_throttle_cut", L"effect", L"throttle_cut", Kind::Slider, 1, BF_TR("Throttle taken away, truck tire (%)"),
     "Acelerador retirado, pneu do caminh\xC3\xA3o (%)", 20, 0, 100, 100},
    {"effect_limit_truck_kmh", L"effect", L"limit_truck_kmh", Kind::Number, 1, BF_TR("Speed limit, truck tire (km/h)"),
     "Limite de velocidade, pneu do caminh\xC3\xA3o (km/h)", 60, 10, 200, 1},
    {"effect_limit_trailer_kmh", L"effect", L"limit_trailer_kmh", Kind::Number, 1, BF_TR("Speed limit, trailer tire (km/h)"),
     "Limite de velocidade, pneu da carreta (km/h)", 70, 10, 200, 1},
    {"effect_sound", L"effect", L"sound", Kind::Toggle, 1, BF_TR("Blowout sounds"), "Sons do estouro", 1, 0, 1, 1},
    {"effect_sound_volume", L"effect", L"sound_volume", Kind::Slider, 1, BF_TR("Blowout volume (%)"),
     "Volume do estouro (%)", 80, 0, 100, 100},
    {"effect_flap_volume", L"effect", L"flap_volume", Kind::Slider, 1, BF_TR("Flapping tire volume (%)"),
     "Volume do pneu batendo (%)", 60, 0, 100, 100},
    {"effect_visual", L"effect", L"visual", Kind::Toggle, 1, BF_TR("Shredded wheel (visual)"),
     "Roda estourada (visual)", 1, 0, 1, 1},

    {"effect_ffb", L"effect", L"ffb", Kind::Toggle, 2, BF_TR("Force on the wheel (applies after restart)"),
     "For\xC3\xA7" "a no volante (vale ap\xC3\xB3s reiniciar)", 1, 0, 1, 1},
    {"effect_ffb_invert", L"effect", L"ffb_invert", Kind::Toggle, 2, BF_TR("Invert the force direction (applies after restart)"),
     "Inverter o sentido da for\xC3\xA7" "a (vale ap\xC3\xB3s reiniciar)", 0, 0, 1, 1},
    {"effect_ffb_pull", L"effect", L"ffb_pull", Kind::Slider, 2, BF_TR("Steady pull force (%)"),
     "For\xC3\xA7" "a constante da puxada (%)", 25, 0, 100, 100},
    {"effect_ffb_kick", L"effect", L"ffb_kick", Kind::Slider, 2, BF_TR("Force at the blowout (%)"),
     "For\xC3\xA7" "a no estouro (%)", 60, 0, 100, 100},
    {"effect_ffb_wobble", L"effect", L"ffb_wobble", Kind::Slider, 2, BF_TR("Shake of the flapping tire (%)"),
     "Tremida do pneu batendo (%)", 8, 0, 50, 100},
};
constexpr size_t kItemCount = std::size(kItems);
constexpr const wchar_t kDeviceSection[] = L"effect", kDeviceKey[] = L"ffb_device";
// The plugin's own version, read by the Mod Hub tab (hidden in this page). Keep in step with the release.
constexpr char kVersion[] = "0.3.4";
constexpr unsigned kFieldCount = static_cast<unsigned>(kItemCount) + 2;  // + the device text and the version
static_assert(kFieldCount <= bf::shared::kMaxFields);
constexpr double kNoticeFadeIn = 0.25, kNoticeFadeOut = 0.4;

std::mutex g_mutex;
Hooks g_hooks;
uint64_t g_revision = 1;
bool g_started = false;

// The notice, for the UI thread to read.
std::string g_title, g_body;
uint64_t g_notice_start_us = 0, g_notice_until_us = 0;
bool g_paused = false;
bool g_f12_down = false;

uint64_t NowUs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

std::wstring Widen(const char* s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    w.resize(static_cast<size_t>(n) - 1);
    return w;
}

std::string Narrow(const wchar_t* s) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string r(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, r.data(), n, nullptr, nullptr);
    r.resize(static_cast<size_t>(n) - 1);
    return r;
}

// Menu text: the shared catalogs first, else this plugin's own Portuguese, else English.
const char* Text(const char* en, const char* pt, const std::string& code) {
    const char* t = bf::l10n::tr(en, code);
    if (std::strcmp(t, en) == 0 && code.compare(0, 2, "pt") == 0) return pt;
    return t;
}

float ReadValue(const Item& it) {
    wchar_t b[32] = {};
    GetPrivateProfileStringW(it.section, it.key, L"", b, 32, g_hooks.ini.c_str());
    if (!b[0]) return it.def;
    const float v = wcstof(b, nullptr) * it.scale;
    return std::isfinite(v) ? std::clamp(v, it.lo, it.hi) : it.def;
}

bool Describe(const char* locale, Snapshot* out, bool defaults) {
    *out = Snapshot{};
    const std::string code = locale ? locale : "en_gb";
    bf::copy_utf8(out->name, "Tire Wear");
    out->page_count = static_cast<unsigned>(std::size(kPagesEn));
    for (unsigned i = 0; i < out->page_count; ++i) bf::copy_utf8(out->pages[i], Text(kPagesEn[i], kPagesPt[i], code));
    std::lock_guard<std::mutex> lock(g_mutex);
    out->revision = g_revision;
    for (const Item& it : kItems) {
        Field& f = out->fields[out->field_count++];
        bf::copy_utf8(f.id, it.id);
        const char* label = Text(it.en, it.pt, code);
        bf::copy_utf8(f.label, label);
        if (std::strlen(label) >= sizeof(f.label)) bf::copy_utf8(f.options, label);  // long label: shown in full
        f.kind = it.kind;
        f.page = it.page;
        f.minimum = it.lo;
        f.maximum = it.hi;
        f.value = defaults ? it.def : ReadValue(it);
    }
    Field& d = out->fields[out->field_count++];
    bf::copy_utf8(d.id, "effect_ffb_device");
    bf::copy_utf8(d.label, Text("Wheel name filter (applies after restart)",
                                "Filtro do nome do volante (vale ap\xC3\xB3s reiniciar)", code));
    d.kind = Kind::Text;
    d.page = 2;
    if (!defaults) {
        wchar_t b[128] = {};
        GetPrivateProfileStringW(kDeviceSection, kDeviceKey, L"", b, 128, g_hooks.ini.c_str());
        bf::copy_utf8(d.text, Narrow(b).c_str());
    }
    Field& v = out->fields[out->field_count++];
    bf::copy_utf8(v.id, "plugin_version");
    bf::copy_utf8(v.label, "Version");
    bf::copy_utf8(v.text, kVersion);
    v.kind = Kind::ReadOnly;
    return true;
}

bool Read(const char* locale, Snapshot* out) { return Describe(locale, out, false); }
bool Defaults(const char* locale, Snapshot* out) { return Describe(locale, out, true); }

struct Change {
    const wchar_t* section;
    const wchar_t* key;
    std::wstring value;
};

// 0 = applied, 1 = the draft is older than the INI the menu last showed, 2 = invalid or not writable.
int Apply(const Snapshot* draft) {
    if (!draft || draft->field_count != kFieldCount) return 2;
    std::vector<Change> changes;
    for (size_t i = 0; i < kItemCount; ++i) {
        const Item& it = kItems[i];
        const Field& f = draft->fields[i];
        if (std::strcmp(f.id, it.id) != 0 || f.kind != it.kind) return 2;
        if (!std::isfinite(f.value) || f.value < it.lo || f.value > it.hi) return 2;
        wchar_t b[32];
        if (it.kind == Kind::Toggle) swprintf(b, 32, L"%d", f.value >= 0.5f ? 1 : 0);
        else swprintf(b, 32, L"%.6g", static_cast<double>(f.value) / it.scale);
        changes.push_back({it.section, it.key, b});
    }
    const Field& d = draft->fields[kItemCount];
    if (std::strcmp(d.id, "effect_ffb_device") != 0 || d.kind != Kind::Text) return 2;
    const std::string device = d.text;
    for (const unsigned char c : device)
        if (c < 0x20) return 2;
    changes.push_back({kDeviceSection, kDeviceKey, Widen(device.c_str())});

    std::lock_guard<std::mutex> lock(g_mutex);
    if (draft->revision != g_revision) return 1;
    const wchar_t* ini = g_hooks.ini.c_str();
    // Write everything or put everything back: a half-saved INI would run a mix of two settings.
    struct Old {
        std::wstring text;
        bool had;
    };
    std::vector<Old> old;
    for (const Change& c : changes) {
        wchar_t b[256] = {};
        const wchar_t* sentinel = L"\x01";
        GetPrivateProfileStringW(c.section, c.key, sentinel, b, 256, ini);
        old.push_back({b, std::wcscmp(b, sentinel) != 0});
    }
    for (size_t i = 0; i < changes.size(); ++i) {
        if (!WritePrivateProfileStringW(changes[i].section, changes[i].key, changes[i].value.c_str(), ini)) {
            for (size_t j = 0; j < i; ++j)
                WritePrivateProfileStringW(changes[j].section, changes[j].key, old[j].had ? old[j].text.c_str() : nullptr, ini);
            return 2;
        }
    }
    ++g_revision;
    if (g_hooks.reload) g_hooks.reload();
    return 0;
}

bool ReadHud(const char*, bf::shared::Hud* out) {
    *out = bf::shared::Hud{};
    std::lock_guard<std::mutex> lock(g_mutex);
    const uint64_t now = NowUs();
    if (g_paused || g_title.empty() || now >= g_notice_until_us) return true;
    bf::copy_utf8(out->title, g_title.c_str());
    bf::copy_utf8(out->body, g_body.c_str());
    out->notice = true;
    out->timestamp = g_notice_start_us;
    const double age = (now - g_notice_start_us) / 1e6, remaining = (g_notice_until_us - now) / 1e6;
    out->opacity = static_cast<float>(std::clamp(std::min(age / kNoticeFadeIn, remaining / kNoticeFadeOut), 0.0, 1.0));
    return true;
}

bf::shared_host::Settings HostSettings() {
    bf::shared_host::Settings s;
    s.menu_hotkey = VK_F12;
    s.menu_hotkey_shift = true;
    s.overlay_hotkey = 0;
    return s;
}

// The SDK's window may belong to another plugin in this process.
bool GameHasFocus() {
    DWORD pid = 0;
    const HWND w = GetForegroundWindow();
    if (!w || !GetWindowThreadProcessId(w, &pid) || pid != GetCurrentProcessId()) return false;
    wchar_t cls[80] = {};
    GetClassNameW(w, cls, 80);
    constexpr wchar_t kShared[] = L"RhaiderrModUIv2";
    return std::wcsncmp(cls, kShared, std::size(kShared) - 1) != 0;
}

}  // namespace

void Start(const Hooks& hooks) {
    if (g_started) return;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_hooks = hooks;
    }
    bf::shared_host::Callbacks ui;
    static_assert(bf::shared::kAbi == 2);
    bf::copy_utf8(ui.module.id, "ets2_tire_wear");
    bf::copy_utf8(ui.module.name, "Tire Wear");
    ui.module.read = &Read;
    ui.module.defaults = &Defaults;
    ui.module.apply = &Apply;
    ui.module.hud = &ReadHud;
    ui.settings = &HostSettings;
    bf::i18n::initialize(hooks.ats ? "ats" : "eut2");
    ui.locale = [](char* out, unsigned capacity) { strncpy_s(out, capacity, bf::i18n::locale().c_str(), _TRUNCATE); };
    ui.poll = bf::i18n::refresh;
    ui.log = hooks.log;
    g_started = true;
    bf::shared_host::start(ui);
}

void Stop() {
    if (!g_started) return;
    g_started = false;
    bf::shared_host::stop();
}

void Poll(bool paused) {
    if (!g_started) return;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_paused = paused;
    }
    const bool down = GameHasFocus() && (GetAsyncKeyState(VK_F12) & 0x8000) && (GetAsyncKeyState(VK_SHIFT) & 0x8000) &&
                      !(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000);
    if (down && !g_f12_down) bf::shared_host::request_menu();
    g_f12_down = down;
}

void ShowNotice(const std::string& title, const std::string& body, double seconds) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_title = title;
    g_body = body;
    g_notice_start_us = NowUs();
    g_notice_until_us = g_notice_start_us + static_cast<uint64_t>(std::max(1.0, seconds) * 1e6);
}

}  // namespace shared_menu
