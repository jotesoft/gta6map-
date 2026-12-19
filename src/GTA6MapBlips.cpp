// GTA6MapBlips - Vodka / modsdk plugin
// Target: GTA VI 1.0.2.1 (build 1794606036), loaded by modsdk 1.7.1 under Vodka.
// K = toggle POI blips; L = reload poi.txt.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "modsdk/modsdk.h"

namespace {

constexpr uint64_t HASH_BLIP_ADD_FOR_COORDS = 0x09692FFDAAB262ACull;
constexpr uint64_t HASH_SET_BLIP_SPRITE     = 0xF812ADA38B08B2CDull;
constexpr uint64_t HASH_REMOVE_BLIP         = 0xB8555AB50D3C3625ull;

constexpr size_t MAX_POINTS = 8000;
constexpr int BLIPS_PER_TICK = 8;

const modsdk_api* g_api = nullptr;
modsdk_mod* g_self = nullptr;
std::string g_modDir;
std::atomic<bool> g_toggleRequested{false};
std::atomic<bool> g_reloadRequested{false};
bool g_enabled = true;             // Game script thread only.
bool g_initialLoadDone = false;    // Game script thread only.
bool g_reloading = false;          // Game script thread only.
size_t g_syncIndex = 0;
size_t g_removeIndex = 0;

struct Poi {
    std::string name;
    std::string category;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    std::string icon;
    int blip = 0;
};

std::vector<Poi> g_points;

void logMessage(modsdk_log_level level, const std::string& message) {
    if (g_api && g_api->log && g_self)
        g_api->log(g_self, level, message.c_str());
}

uint32_t joaat(const std::string& input) {
    uint32_t hash = 0;
    for (unsigned char raw : input) {
        const unsigned char c = static_cast<unsigned char>(std::tolower(raw));
        hash += c;
        hash += (hash << 10);
        hash ^= (hash >> 6);
    }
    hash += (hash << 3);
    hash ^= (hash >> 11);
    hash += (hash << 15);
    return hash;
}

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string trim(const std::string& value) {
    const size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::vector<std::string> splitPipe(const std::string& line) {
    std::vector<std::string> fields;
    size_t start = 0;
    for (;;) {
        const size_t pos = line.find('|', start);
        if (pos == std::string::npos) {
            fields.push_back(trim(line.substr(start)));
            break;
        }
        fields.push_back(trim(line.substr(start, pos - start)));
        start = pos + 1;
    }
    return fields;
}

bool parseFloat(const std::string& value, float& out) {
    if (value.empty()) return false;
    char* end = nullptr;
    const float parsed = std::strtof(value.c_str(), &end);
    if (end == value.c_str() || *end != '\0' || !std::isfinite(parsed)) return false;
    out = parsed;
    return true;
}

uint32_t chooseIcon(const std::string& category, const std::string& name, const std::string& customIcon) {
    if (!customIcon.empty()) return joaat(customIcon);

    const std::string key = lower(category + " " + name);
    if (key.find("safe") != std::string::npos || key.find("lock") != std::string::npos)
        return joaat("blip_lock");
    if (key.find("atm") != std::string::npos || key.find("bank") != std::string::npos ||
        key.find("cash") != std::string::npos || key.find("payday") != std::string::npos)
        return joaat("blip_cash");
    if (key.find("weapon") != std::string::npos || key.find("shoot") != std::string::npos)
        return joaat("blip_weapon_pistol");
    if (key.find("vehicle") != std::string::npos || key.find("car") != std::string::npos ||
        key.find("garage") != std::string::npos || key.find("race") != std::string::npos)
        return joaat("blip_car");
    if (key.find("taxi") != std::string::npos || key.find("bus") != std::string::npos)
        return joaat("blip_taxi");
    return joaat("blip_objective");
}

uint64_t floatCell(float value) {
    uint32_t bits = 0;
    static_assert(sizeof(bits) == sizeof(value), "float cell must be 32-bit");
    std::memcpy(&bits, &value, sizeof(bits));
    return static_cast<uint64_t>(bits);
}

bool callNative(uint64_t hash, const uint64_t* args, uint32_t argCount,
                uint64_t* result = nullptr, uint32_t resultCount = 0) {
    if (!g_api || !g_api->native_call || !g_self || hash == 0) return false;
    const int status = g_api->native_call(g_self, hash, args, argCount, result, resultCount);
    return status == MODSDK_OK;
}

void removeBlip(int handle) {
    if (handle == 0) return;
    // GTA VI REMOVE_BLIP takes a pointer to a 16-byte cell, not the integer handle.
    alignas(16) uint64_t cell[2] = { static_cast<uint32_t>(handle), 0ull };
    const uint64_t args[1] = { static_cast<uint64_t>(reinterpret_cast<uintptr_t>(cell)) };
    if (!callNative(HASH_REMOVE_BLIP, args, 1))
        logMessage(MODSDK_LOG_WARN, "REMOVE_BLIP failed for a POI marker.");
}


int addBlip(const Poi& poi) {
    const uint32_t style = joaat("blip_style_objective");
    const uint64_t addArgs[4] = {
        static_cast<uint64_t>(style),
        floatCell(poi.x),
        floatCell(poi.y),
        floatCell(poi.z)
    };
    uint64_t result[1] = {};
    if (!callNative(HASH_BLIP_ADD_FOR_COORDS, addArgs, 4, result, 1))
        return 0;

    const int handle = static_cast<int>(static_cast<uint32_t>(result[0]));
    if (handle != 0) {
        const uint32_t sprite = chooseIcon(poi.category, poi.name, poi.icon);
        const uint64_t spriteArgs[3] = {
            static_cast<uint64_t>(static_cast<uint32_t>(handle)),
            static_cast<uint64_t>(sprite),
            0ull
        };
        if (!callNative(HASH_SET_BLIP_SPRITE, spriteArgs, 3)) {
            removeBlip(handle);
            return 0;
        }
    }
    return handle;
}

bool parsePoiLine(const std::string& line, Poi& poi) {
    const std::string clean = trim(line);
    if (clean.empty() || clean[0] == '#') return false;
    const auto fields = splitPipe(clean);
    if (fields.size() < 5) return false;

    poi.name = fields[0];
    poi.category = fields[1];
    if (!parseFloat(fields[2], poi.x) || !parseFloat(fields[3], poi.y) || !parseFloat(fields[4], poi.z))
        return false;
    poi.icon = fields.size() >= 6 ? fields[5] : std::string();
    poi.blip = 0;
    return !poi.name.empty();
}

bool loadPoiFile() {
    const std::string path = g_modDir + "\\poi.txt";
    std::ifstream file(path, std::ios::in);
    if (!file.is_open()) {
        logMessage(MODSDK_LOG_WARN, "poi.txt not found beside GTA6MapBlips.dll; no custom POIs loaded.");
        return false;
    }

    g_points.clear();
    std::string line;
    size_t invalid = 0;
    while (std::getline(file, line) && g_points.size() < MAX_POINTS) {
        Poi poi;
        if (parsePoiLine(line, poi)) g_points.push_back(std::move(poi));
        else if (!trim(line).empty() && trim(line)[0] != '#') ++invalid;
    }

    g_syncIndex = 0;
    g_removeIndex = 0;
    logMessage(MODSDK_LOG_INFO, "Loaded " + std::to_string(g_points.size()) +
        " POIs from poi.txt; rejected rows: " + std::to_string(invalid));
    return !g_points.empty();
}

void onKeyPress(void* user, uint32_t vk, uint32_t) {
    (void)user;
    if (vk == 'K') g_toggleRequested.store(true, std::memory_order_relaxed);
    else if (vk == 'L') g_reloadRequested.store(true, std::memory_order_relaxed);
}

void onMenuAction(void* user, const char*, const char* key, double) {
    (void)user;
    if (!key) return;
    if (std::strcmp(key, "toggle") == 0) g_toggleRequested.store(true, std::memory_order_relaxed);
    else if (std::strcmp(key, "reload") == 0) g_reloadRequested.store(true, std::memory_order_relaxed);
}

void onTick(void*) {
    if (!g_initialLoadDone) {
        g_initialLoadDone = true;
        loadPoiFile();
    }

    if (g_reloadRequested.exchange(false, std::memory_order_relaxed) && !g_reloading) {
        g_reloading = true;
        g_removeIndex = g_points.size();
        logMessage(MODSDK_LOG_INFO, "Reload requested; removing existing markers in batches.");
    }

    if (g_toggleRequested.exchange(false, std::memory_order_relaxed) && !g_reloading) {
        g_enabled = !g_enabled;
        if (g_enabled) {
            g_syncIndex = 0; // Re-add only missing handles; existing ones are skipped.
            logMessage(MODSDK_LOG_INFO, "POI markers enabled (K).");
        } else {
            g_removeIndex = g_points.size();
            logMessage(MODSDK_LOG_INFO, "POI markers hidden (K).");
        }
    }

    int budget = BLIPS_PER_TICK;
    if (g_reloading || !g_enabled) {
        while (budget-- > 0 && g_removeIndex > 0) {
            Poi& poi = g_points[--g_removeIndex];
            if (poi.blip != 0) {
                removeBlip(poi.blip);
                poi.blip = 0;
            }
        }

        if (g_reloading && g_removeIndex == 0) {
            g_points.clear();
            loadPoiFile();
            g_enabled = true;
            g_reloading = false;
            g_syncIndex = 0;
            logMessage(MODSDK_LOG_INFO, "POI reload finished (L).");
        }
        return;
    }

    while (budget-- > 0 && g_syncIndex < g_points.size()) {
        Poi& poi = g_points[g_syncIndex++];
        if (poi.blip == 0) poi.blip = addBlip(poi);
    }
}

} // namespace

MODSDK_DEFINE_API_EXPORT()

MODSDK_EXPORT int modsdk_mod_load(const modsdk_api* api, modsdk_mod* self) {
    if (!api || !self || api->major != MODSDK_API_MAJOR || api->minor < 3 ||
        !api->game || !api->mod_dir || !api->key_claim || !api->tick_add || !api->native_call) {
        return 1;
    }

    const modsdk_game* game = api->game();
    if (!game || !game->host || std::strcmp(game->host, "vodka") != 0) {
        if (api->log) api->log(self, MODSDK_LOG_ERROR, "This build is Vodka-only; refusing to load under a different host.");
        return 1;
    }
    if (!game->build || std::strcmp(game->build, "1794606036") != 0) {
        if (api->log) api->log(self, MODSDK_LOG_ERROR, "Unsupported GTA VI build; this mod targets build 1794606036 (1.0.2.1).");
        return 1;
    }

    g_api = api;
    g_self = self;
    const char* dir = api->mod_dir(self);
    if (!dir || !*dir) {
        logMessage(MODSDK_LOG_ERROR, "Could not resolve the mod folder.");
        return 1;
    }
    g_modDir = dir;
    while (!g_modDir.empty() && (g_modDir.back() == '\\' || g_modDir.back() == '/'))
        g_modDir.pop_back();

    // Register these through modsdk so the host can reserve its own keys safely.
    const int keyK = api->key_claim(self, 'K', 0, onKeyPress, nullptr);
    const int keyL = api->key_claim(self, 'L', 0, onKeyPress, nullptr);
    if (keyK != MODSDK_OK)
        logMessage(MODSDK_LOG_WARN, "Could not claim K; another mod may already use it.");
    if (keyL != MODSDK_OK)
        logMessage(MODSDK_LOG_WARN, "Could not claim L; another mod may already use it.");

    if (api->menu_page && api->menu_action) {
        api->menu_page(self, "", "GTA6MapBlips");
        api->menu_action(self, "", "toggle", "Toggle POI markers (K)", onMenuAction, nullptr);
        api->menu_action(self, "", "reload", "Reload poi.txt (L)", onMenuAction, nullptr);
    }

    const int tickResult = api->tick_add(self, onTick, nullptr);
    if (tickResult != MODSDK_OK) {
        logMessage(MODSDK_LOG_ERROR, "Could not register the GTA VI script tick.");
        return 1;
    }

    logMessage(MODSDK_LOG_INFO, "GTA6MapBlips loaded for Vodka. K toggles markers; L reloads poi.txt.");
    return 0;
}

// Cleanup is deliberately not exported as modsdk_mod_unload: marker removal requires
// the game's script thread. Disable/re-enable this mod from the Mods menu only after
// the game exits; use K to hide the markers during a session.
