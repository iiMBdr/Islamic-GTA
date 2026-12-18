// ============================================================================
// Islamic GTA v1.0.0 — Modest Leonida (Full-World Native MetaPed Dresser)
// Target: game_scarlett_master.exe (Xbox Series 1.0.2.1) via ViceHook / VISE
// ============================================================================
// Automatically dresses revealing NPCs (bikinis, swimsuits, bras, lingerie,
// underwear, short skirts/shorts, beach mesh wraps, tank tops, and shirtless
// peds — both women and men) across the ENTIRE loaded world CPedPool
// (~150-300m spawn range) in full-length, gender-matched retail clothing
// BEFORE they even come into close view.
//
// Features:
//   * Full-World CPedPool Scanner (*0x0ABB6918): dresses NPCs at spawn range
//     (150-300m) instead of a 30m nearby bubble — no visible bikinis on beaches!
//   * Strict Gender Separation via IsPedMale (0x02144BF0):
//       - Women ONLY wear full-length retail Women's sweatshirts/hoodies +
//         high-waist joggers/jeans (48 varied modest combinations, zero clipping
//         and zero cropped-waist gaps).
//       - Men   ONLY wear long-sleeve retail Men's shirts/sweatshirts +
//         full-length chinos/linen/jeans/joggers (30 varied modest combinations).
//   * Zero-Stutter Performance Architecture:
//       - 48-slot heap Regions cache (eliminates VirtualQuery syscall storms).
//       - Budget-paced 1-ped-per-16ms tick (~60 peds/sec, zero FPS spikes).
//       - One-time asset pre-warming into RAM (stops permanently once resident).
//       - Late-spawn verification pass (1.2s) removes leftover beach wraps &
//         swimwear layers underneath.
//   * Lucia Executive Bank-Employee Modest Outfit + Player Shower Protection:
//       - Monitors the player character (Lucia / Jason) every 100ms; in any
//         revealing scene (shower, safehouse, beach, swimsuit, tank/crop top,
//         short skirt/shorts, or cutscene), Lucia is automatically dressed in a
//         neat, classy formal Bank-Employee outfit (White Long-Sleeve Satin
//         Blouse + Black Single-Breasted Blazer + Black Wide Creased Suit Pants)
//         and Jason in neat long-sleeve modest attire, without blocking normal
//         modest wardrobe outfits or shower controls.
//   * 100% Read-Only on Game Files — zero RPF edits, zero network access.
//
// Controls:
//   * Active automatically on game launch.
//   * F3 : Toggle Islamic GTA ON / OFF
//
// Credits: MetaPed 1.0.2.1 offsets, Regions cache & SEH guards informed by
// MIT-licensed ACDevkit/Kerosene research.
// ============================================================================

#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <vector>
#include <unordered_map>

// ---- ViceHook ABI imports --------------------------------------------------
extern "C" {
    __declspec(dllimport) void      scriptRegister(HMODULE module, void(*LP_SCRIPT_MAIN)());
    __declspec(dllimport) void      scriptUnregister(HMODULE module);
    __declspec(dllimport) void      scriptWait(DWORD time);
    __declspec(dllimport) void      nativeInit(uint64_t hash);
    __declspec(dllimport) void      nativePush64(uint64_t val);
    __declspec(dllimport) uint64_t* nativeCall();
    __declspec(dllimport) int       nativeExists(uint64_t hash);
    __declspec(dllimport) void*     getGameBase();
    __declspec(dllimport) void      logLine(const char* text);
    __declspec(dllimport) void      showNotification(const char* text);
}

namespace {

struct Entity {
    uint64_t a = 0;
    uint64_t b = 0;
    bool valid() const { return a != 0 || b != 0; }
};

static inline uint64_t splitmix64(uint64_t x) noexcept {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

struct PieceKey {
    uint64_t lo = 0;
    uint32_t hi = 0;
    uint32_t item = 0;
    bool resident = false;
};

// ---- Verified GTA VI 1.0.2.1 Native Hashes ---------------------------------
constexpr uint64_t N_PLAYER_PED_ID     = 0x6471F11FF69D8A77ull;
constexpr uint64_t N_DOES_ENTITY_EXIST = 0xD1F0E9882BD42914ull;

// ---- Verified GTA VI 1.0.2.1 Engine RVAs & Signatures ----------------------
constexpr uint32_t kBuildStamp     = 0x6AF783D4u;
constexpr uint32_t kImageSize      = 0x0B06D000u;
constexpr uint64_t kPedPoolRva     = 0x0ABB6918ull;
constexpr uint64_t kResolveRva     = 0x0526E340ull;
constexpr uint64_t kMetaRva        = 0x00FE83B0ull;
constexpr uint64_t kRemoveRva      = 0x027AB720ull;
constexpr uint64_t kKeyRva         = 0x01A67930ull;
constexpr uint64_t kResidentRva    = 0x019E4DD0ull;
constexpr uint64_t kRequestRva     = 0x007A0E80ull;
constexpr uint64_t kDirectEquipRva = 0x019E4E60ull;
constexpr uint64_t kIsPedMaleRva   = 0x02144BF0ull;

constexpr uint32_t kModelInfoOff   = 0x20u;
constexpr uint32_t kEcsOff         = 0x9Cu;
constexpr uint32_t kHumanTagOff    = 0x264u;
constexpr uint32_t kHumanTagHash   = 0xF6A70676u;
constexpr uint32_t kCountOff       = 0x160u;
constexpr uint32_t kBlocksOff      = 0x168u;
constexpr uint32_t kEntrySize      = 0x28u;
constexpr uint32_t kCatOff         = 0x54u;
constexpr uint32_t kMaxComps       = 512u;
constexpr uint8_t  kRemoveFlags    = 0x1Du;

const uint8_t kResolveSig[]     = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8};
const uint8_t kMetaSig[]        = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00};
const uint8_t kRemoveSig[]      = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x85, 0xC9,
                                   0x74, 0x48, 0x83, 0x7A, 0x08, 0x00, 0x48, 0x89, 0xD7, 0x74, 0x3F, 0x8B, 0xA9, 0x9C, 0x00, 0x00, 0x00};
const uint8_t kKeySig[]         = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC0, 0x44, 0x89, 0xC5,
                                   0x89, 0x11, 0x44, 0x89, 0x49, 0x04, 0x66, 0xC7, 0x41, 0x09};
const uint8_t kResidentSig[]    = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8D, 0x7C, 0x24, 0x20,
                                   0x48, 0x89, 0xF9, 0x48, 0x89, 0xF2, 0xE8};
const uint8_t kRequestSig[]     = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x4C, 0x89, 0xC8, 0x4C, 0x8B, 0x8C, 0x24, 0xB8, 0x00,
                                   0x00, 0x00, 0x48, 0x89, 0xCF, 0x48, 0x8B, 0x8C, 0x24, 0xB0, 0x00, 0x00, 0x00};
const uint8_t kDirectEquipSig[] = {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xB4, 0x24, 0xD8, 0x00, 0x00, 0x00};
const uint8_t kIsPedMaleSig[]   = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x85, 0xC9, 0x74, 0x18, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE8};

struct Slice { const uint32_t* categories; uint32_t count; uint32_t reserved; };
struct alignas(32) Delegate { const void* ctx; uint64_t invoke, copy, destroy; };

using ResolveFn     = uint64_t(__fastcall*)(const void*);
using MetaFn        = uint64_t(__fastcall*)(uint32_t);
using RemoveFn      = void(__fastcall*)(uint64_t, const Slice*, void*, uint8_t);
using KeyFn         = uint8_t*(__fastcall*)(uint8_t*, uint32_t, uint32_t, uint32_t);
using ResidentFn    = uint8_t(__fastcall*)(const uint8_t*);
using RequestFn     = void*(__fastcall*)(uint8_t*, const uint8_t*, uint32_t, const float*, const Delegate*, const Delegate*);
using DirectEquipFn = uint8_t(__fastcall*)(uint64_t, const uint8_t*, uint8_t, uint64_t, const Delegate*, const Delegate*);
using IsPedMaleFn   = uint8_t(__fastcall*)(uint64_t);

// ---- STRICTLY GENDER-MATCHED RETAIL MODEST CATALOG (flags == 0) ------------
// Women's ONLY (catalog_sp gender == 2) — 100% FULL-LENGTH sweatshirts & pullover hoodies
constexpr uint32_t kWomenTops[] = {
    0x1CFC20F7u, // Key Lento Sunset Sweatshirt - Burgundy
    0x6897B24Du, // Key Lento Sunset Sweatshirt - Classic Blue
    0xD6E9C994u, // Eris Elite Sweatshirt - Black Neoprene
    0xCAE9BF6Au, // Onguard Fleece Sweatshirt - Almond
    0x212DA37Au, // Onguard Fleece Sweatshirt - Baby Blue
    0xE277629Au, // Key Lento Sunset Hoodie - Cream
    0xB4468639u, // Key Lento Sunset Hoodie - Burgundy
    0x0E328364u, // Hotring Sabre Sweatshirt - Cream
};

constexpr uint32_t kWomenBottoms[] = {
    0x0527B547u, // Cuffed Joggers - Black
    0x81B80FB2u, // Cuffed Joggers - Midnight Blue
    0xF1C856BDu, // Broker Joggers - Light Gray Heather Melange
    0xE4176A57u, // Drip Drops Track Pants - Black Heather Melange
    0x7D92B7E0u, // Loose Fit Cuffed Jeans - Medium Bleach Wash
    0xA0367D27u, // Loose Fit Cuffed Jeans - Medium Faded Indigo
};

// Men's ONLY (catalog_sp gender == 1) — long-sleeve modest shirts/sweatshirts & full pants
constexpr uint32_t kMenTops[] = {
    0x1476347Cu, // Linen Long Sleeve Shirt - Black Embroidered
    0x6874DC78u, // Linen Long Sleeve Shirt - White Embroidered
    0x20FDC5FFu, // Long Sleeve Cuban Shirt - Black
    0x8130866Bu, // Long Sleeve Cuban Shirt - Burgundy
    0x3001EE8Cu, // Rib Knit Buttoned Shirt - Ivory
    0xDD0039B9u, // Crew Neck Sweatshirt - Faded Navy
};

constexpr uint32_t kMenBottoms[] = {
    0xA39C3BEAu, // Drawstring Chinos - Black
    0x2BDB9191u, // Loose Linen Pants - Black
    0xC6D127E8u, // Loose Linen Pants - Cream & Brown Pinstripe
    0x74C337F0u, // Loose Fit Jeans - Dark Faded Indigo
    0x918988BBu, // Cuffed Joggers - Black
};

// Lucia / Female Story Character Executive Bank-Employee Outfit (gender == 2, flags == 0)
constexpr uint32_t kLuciaBankShirt  = 0xF92F9309u; // Long Sleeve Satin Blouse - White
constexpr uint32_t kLuciaBankBlazer = 0xD2F83DFFu; // Single Breasted Blazer - Black
constexpr uint32_t kLuciaBankPants  = 0x6E3733F4u; // Wide Creased Suit Pants - Black

// ---- MetaPed Category Hashes (verified from settings.zmt) ------------------
bool isSwimOrUnderwear(uint32_t c) {
    switch (c) {
        case 0x1FA32872u: case 0x12E116B2u: case 0xDBF778A1u: // swimsuit
        case 0xA997270Cu: case 0x05028601u: case 0xF8B760F6u: // bras
        case 0xB26E035Du: case 0x156C4292u: case 0x8BE5B104u: // lingerie
        case 0x768BC00Au: case 0x3E3E663Eu: case 0xC78A7E1Bu: // undies
            return true;
        default: return false;
    }
}

bool isBeachWrap(uint32_t c) {
    return c == 0xBF718B3Au || c == 0xD2F55047u || c == 0x398A31B5u; // wraps / beach sarongs & mesh cover-ups
}

bool isTankTop(uint32_t c) {
    return c == 0x3F50F104u || c == 0xCDC8E407u || c == 0xC18815D6u; // tanktops
}

bool isShortOrSkirt(uint32_t c) {
    switch (c) {
        case 0x917311A8u: case 0x49C12CE0u: case 0xF5D208E9u: // shorts
        case 0xA0E3AB7Fu: case 0xDAB87ACEu: case 0xFC364CF7u: // skirts
            return true;
        default: return false;
    }
}

bool isUpperModestCover(uint32_t c) {
    switch (c) {
        case 0x1B3E549Cu: case 0xD0C4E8D3u: case 0xC4F25EB5u: // shirts
        case 0xB7174333u: case 0x2530336Du: case 0x1D36A415u: // tshirts
        case 0x690FFEE0u: case 0x2CAA4535u: case 0x332E92D8u: // sweatshirts
        case 0x70D4BE6Au: case 0x0818A780u: case 0x7C3C43E7u: // hoodies
        case 0xB82D0DBAu: case 0xAD664D61u: case 0x53D302D9u: // jackets
        case 0xE06D30CEu: case 0xECE2D351u: case 0x9DEBFCC2u: // coats
        case 0xE067789Fu: case 0xF6DA9DB6u: case 0x98647411u: // dress
        case 0x485EE834u: case 0x52B16A2Eu: case 0x995B4F19u: // vests
        case 0xAC641C9Au: case 0x69BE105Fu: case 0x58FED40Cu: // gilets
        case 0x596DBAB8u:                                     // costume
        case 0xF8BB65BEu: case 0xD61925EEu: case 0x67C09EC8u: // armortorso
            return true;
        default: return false;
    }
}

bool isLowerModestCover(uint32_t c) {
    switch (c) {
        case 0x1D4C528Au: case 0xC9A23663u: case 0xAED56539u: // pants
        case 0xE067789Fu: case 0xF6DA9DB6u: case 0x98647411u: // dress
        case 0x596DBAB8u:                                     // costume
            return true;
        default: return false;
    }
}

bool isStoryBody(uint32_t c) {
    return c == 0x3817131Du || c == 0xCFDFF07Du || c == 0x71D870ADu || // bodyuppers
           c == 0x44925BFDu || c == 0x4B894C48u || c == 0xA684DF51u;   // bodylowers
}

bool isBaseTop(uint32_t c) {
    return c == 0x34596CE1u || c == 0xB094E700u || c == 0x05DCC7A8u || // basetops
           c == 0x3817131Du || c == 0xCFDFF07Du || c == 0x71D870ADu;   // bodyuppers
}
bool isBaseBot(uint32_t c) {
    return c == 0x4E347DC1u || c == 0x6EDE472Eu || c == 0x121D2B2Bu || // basebottoms
           c == 0x44925BFDu || c == 0x4B894C48u || c == 0xA684DF51u;   // bodylowers
}

// ---- 48-Slot Heap Regions Cache (Eliminates VirtualQuery Syscall Storm!) ---
struct Regions {
    uint64_t lo[48];
    uint64_t hi[48];
    int n;
};
Regions g_known{};
uint64_t g_base = 0;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    }
    return true;
}

bool readableIn(Regions& r, uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        bool known = false;
        for (int i = 0; i < r.n && !known; ++i) {
            if (q >= r.lo[i] && q < r.hi[i]) known = true;
        }
        if (known) continue;
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
        const uint64_t lo = reinterpret_cast<uint64_t>(mi.BaseAddress);
        const uint64_t hi = lo + mi.RegionSize;
        const int slot = r.n < 48 ? r.n++ : int((q >> 12) % 48);
        r.lo[slot] = lo;
        r.hi[slot] = hi;
    }
    return true;
}

int forgetRegions() {
    g_known.n = 0;
    return -1;
}

bool sameBytes(uint64_t rva, const uint8_t* sig, size_t n) {
    return readable(g_base + rva, n) && memcmp(reinterpret_cast<const void*>(g_base + rva), sig, n) == 0;
}

bool sameOrDetoured(uint64_t rva, const uint8_t* sig, size_t n, size_t prefix) {
    if (sameBytes(rva, sig, n)) return true;
    if (prefix >= 5 && prefix < n && readable(g_base + rva, n)) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(g_base + rva);
        bool nops = true;
        for (size_t i = 5; i < prefix; ++i) nops = nops && (p[i] == 0x90);
        if (p[0] == 0xE9 && nops && memcmp(p + prefix, sig + prefix, n - prefix) == 0)
            return true;
    }
    return false;
}

// ---- Global State ----------------------------------------------------------
HMODULE g_module = nullptr;
int g_engineState = 0;
bool g_faulted = false;
bool g_enabled = true;
bool g_prevF3 = false;
FILE* g_logFile = nullptr;

std::vector<PieceKey> g_tops[2];
std::vector<PieceKey> g_bottoms[2];
PieceKey g_luciaBankShirt{};
PieceKey g_luciaBankBlazer{};
PieceKey g_luciaBankPants{};
bool g_catalogInit = false;
bool g_allStreamed = false;
int g_streamAttempts = 0;
bool g_loggedPoolInfo = false;
int g_totalDressed = 0;
int g_womenDressed = 0;
int g_menDressed = 0;

struct PoolSlot {
    uint64_t uid;
    uint64_t pedObj;
};

struct PedTrack {
    uint8_t state = 0; // 0=new, 1=verify_pass, 2=done (re-checked periodically every 2.5s)
    DWORD nextTick = 0;
};
std::unordered_map<uint64_t, PedTrack> g_tracked;
std::vector<PoolSlot> g_pending;
DWORD g_lastPlayerEquip = 0;
uint32_t g_playerDressCount = 0;

void modLog(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    char line[560];
    snprintf(line, sizeof(line), "[IslamicGTA] %s", buf);
    logLine(line);
    if (g_logFile) {
        fprintf(g_logFile, "[%lu] %s\n", (unsigned long)GetTickCount(), line);
        fflush(g_logFile);
    }
}

void openLogFile() {
    wchar_t path[MAX_PATH] = {};
    if (GetModuleFileNameW(g_module, path, MAX_PATH) == 0) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (slash) wcscpy_s(slash + 1, MAX_PATH - (size_t)(slash + 1 - path), L"IslamicGTA.log");
    else wcscpy_s(path, MAX_PATH, L"IslamicGTA.log");
    g_logFile = _wfopen(path, L"w");
}

Entity nativePlayerPedId() {
    nativeInit(N_PLAYER_PED_ID);
    uint64_t* r = nativeCall();
    return r ? Entity{r[0], r[1]} : Entity{};
}

bool nativeDoesExist(const Entity& e) {
    nativeInit(N_DOES_ENTITY_EXIST);
    nativePush64(e.a);
    nativePush64(e.b);
    uint64_t* r = nativeCall();
    return r && (*(int*)r != 0);
}

// ---- SEH-Guarded Engine Calls ----------------------------------------------
bool checkEngine() {
    if (g_faulted) return false;
    if (g_engineState != 0) return g_engineState > 0;
    g_engineState = -1;

    g_base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_base || !readable(g_base, 0x400)) {
        modLog("game base unavailable");
        return false;
    }
    uint32_t pe = 0, stamp = 0, imgSize = 0;
    memcpy(&pe, reinterpret_cast<const void*>(g_base + 0x3C), 4);
    if (pe < 0x40 || pe > 0x1000 || !readable(g_base + pe, 0x60)) return false;
    memcpy(&stamp, reinterpret_cast<const void*>(g_base + pe + 8), 4);
    memcpy(&imgSize, reinterpret_cast<const void*>(g_base + pe + 0x18 + 0x38), 4);
    if (stamp != kBuildStamp || imgSize != kImageSize) {
        modLog("unsupported build stamp=0x%08X size=0x%08X", stamp, imgSize);
        return false;
    }

    bool ok = sameBytes(kResolveRva, kResolveSig, sizeof(kResolveSig)) &&
              sameBytes(kMetaRva, kMetaSig, sizeof(kMetaSig)) &&
              sameOrDetoured(kRemoveRva, kRemoveSig, sizeof(kRemoveSig), 10) &&
              sameBytes(kKeyRva, kKeySig, sizeof(kKeySig)) &&
              sameBytes(kResidentRva, kResidentSig, sizeof(kResidentSig)) &&
              sameBytes(kRequestRva, kRequestSig, sizeof(kRequestSig)) &&
              sameBytes(kDirectEquipRva, kDirectEquipSig, sizeof(kDirectEquipSig)) &&
              sameBytes(kIsPedMaleRva, kIsPedMaleSig, sizeof(kIsPedMaleSig));

    if (!ok) {
        modLog("Engine 1.0.2.1 signature verification failed");
        return false;
    }
    g_engineState = 1;
    modLog("Engine 1.0.2.1 verified OK (base=0x%llX, Full-World CPedPool + DirectEquipItem)", (unsigned long long)g_base);
    return true;
}

uint64_t guardedResolve(uint64_t a, uint64_t b) {
    alignas(16) uint64_t ref[2] = {a, b};
    __try {
        return reinterpret_cast<ResolveFn>(g_base + kResolveRva)(ref);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}

uint64_t guardedMeta(uint32_t ecs) {
    __try {
        return reinterpret_cast<MetaFn>(g_base + kMetaRva)(ecs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}

int guardedReadCategories(uint64_t meta, uint32_t* outCats, uint32_t maxCats) {
    Regions& seen = g_known;
    __try {
        if (!readableIn(seen, meta + kCountOff, 8)) return forgetRegions();
        uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxComps || count > maxCats) return forgetRegions();
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t blockAt = meta + kBlocksOff + uint64_t(i / 3) * 8;
            if (!readableIn(seen, blockAt, 8)) return forgetRegions();
            uint64_t blockPtr = *reinterpret_cast<const uint64_t*>(blockAt);
            if (!blockPtr) { outCats[i] = 0; continue; }
            uint64_t entry = blockPtr + uint64_t(i % 3) * kEntrySize;
            if (!readableIn(seen, entry, 8)) return forgetRegions();
            uint64_t def = *reinterpret_cast<const uint64_t*>(entry);
            if (!def || !readableIn(seen, def + kCatOff, 4)) { outCats[i] = 0; continue; }
            outCats[i] = *reinterpret_cast<const uint32_t*>(def + kCatOff);
        }
        return (int)count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return forgetRegions();
    }
}

int guardedIsHuman(uint64_t pedObj) {
    __try {
        if (!readableIn(g_known, pedObj + kModelInfoOff, 8)) return 0;
        uint64_t mi = *reinterpret_cast<const uint64_t*>(pedObj + kModelInfoOff);
        if (!mi || !readableIn(g_known, mi + kHumanTagOff, 4)) return 0;
        uint32_t h = *reinterpret_cast<const uint32_t*>(mi + kHumanTagOff);
        return (h == 0u || h == kHumanTagHash) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

int guardedIsMale(uint64_t pedObj) {
    __try {
        return reinterpret_cast<IsPedMaleFn>(g_base + kIsPedMaleRva)(pedObj) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int guardedDirectEquip(uint64_t pedObj, const PieceKey& k) {
    if (!k.lo) return 0;
    alignas(16) uint8_t key[16] = {};
    memcpy(key, &k.lo, 8);
    memcpy(key + 8, &k.hi, 4);
    alignas(32) Delegate none[2] = {};
    __try {
        return reinterpret_cast<DirectEquipFn>(g_base + kDirectEquipRva)(
            pedObj, key, 1, 0ull, &none[0], &none[1]) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

int guardedBuildKey(uint32_t item, uint32_t keyGender, uint8_t* keyOut) {
    __try {
        memset(keyOut, 0, 16);
        reinterpret_cast<KeyFn>(g_base + kKeyRva)(keyOut, item, keyGender, 0);
        keyOut[10] = 0x0F;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

int guardedResident(const uint8_t* key) {
    __try {
        return reinterpret_cast<ResidentFn>(g_base + kResidentRva)(key) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

int guardedRequest(const uint8_t* key) {
    alignas(16) uint8_t out[16] = {};
    alignas(16) float pos[4] = {};
    alignas(32) Delegate none[2] = {};
    __try {
        reinterpret_cast<RequestFn>(g_base + kRequestRva)(out, key, 0, pos, &none[0], &none[1]);
        return memcmp(out, key, 12) == 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

bool guardedRemoveCategories(uint64_t pedObj, const uint32_t* cats, uint32_t count) {
    if (!count) return true;
    Slice s{cats, count, 0};
    __try {
        reinterpret_cast<RemoveFn>(g_base + kRemoveRva)(pedObj, &s, nullptr, kRemoveFlags);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}

struct PoolSnapshot {
    uint64_t base = 0;
    uint32_t elemSize = 0;
    uint32_t capacity = 0;
    uint64_t flagsPtr = 0;
    uint32_t mask = 0;
};

bool guardedReadPoolHeader(PoolSnapshot* out) {
    __try {
        if (!readableIn(g_known, g_base + kPedPoolRva, 8)) return false;
        uint64_t pool = *reinterpret_cast<const uint64_t*>(g_base + kPedPoolRva);
        if (!pool || !readableIn(g_known, pool, 0x38)) return false;
        out->base     = *reinterpret_cast<const uint64_t*>(pool + 0x00);
        out->elemSize = *reinterpret_cast<const uint32_t*>(pool + 0x08);
        out->capacity = *reinterpret_cast<const uint32_t*>(pool + 0x0C);
        out->flagsPtr = *reinterpret_cast<const uint64_t*>(pool + 0x28);
        out->mask     = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (!out->base || out->elemSize < 0x100 || out->elemSize > 0x20000 ||
            out->capacity == 0 || out->capacity > 8192 || !out->flagsPtr || !out->mask)
            return false;
        if (!readableIn(g_known, out->flagsPtr, (size_t)out->capacity * 4)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        forgetRegions();
        return false;
    }
}

bool guardedStillOccupied(const PoolSnapshot& snap, uint64_t uid) {
    uint32_t idx = (uint32_t)(uid & 0xFFFFFFFFull);
    uint32_t wantFlag = (uint32_t)(uid >> 32);
    if (idx >= snap.capacity) return false;
    __try {
        const uint32_t* fl = reinterpret_cast<const uint32_t*>(snap.flagsPtr);
        return fl[idx] == wantFlag && (wantFlag & snap.mask) == snap.mask;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int guardedCollectPoolSlots(const PoolSnapshot& snap, uint64_t selfObj, PoolSlot* outBuf, int maxOut) {
    int count = 0;
    __try {
        const uint32_t* fl = reinterpret_cast<const uint32_t*>(snap.flagsPtr);
        for (uint32_t i = 0; i < snap.capacity && count < maxOut; ++i) {
            uint32_t f = fl[i];
            if ((f & snap.mask) != snap.mask) continue;
            uint64_t pedObj = snap.base + uint64_t(i) * snap.elemSize;
            if (pedObj == selfObj) continue;
            outBuf[count++] = PoolSlot{(uint64_t(f) << 32) | uint64_t(i), pedObj};
        }
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        forgetRegions();
        return -1;
    }
}

// ---- Modest Catalog Initialization & One-Time Pre-Streaming ----------------
void addCatalogList(const uint32_t* items, size_t count, std::vector<PieceKey>& dst) {
    dst.clear();
    for (size_t i = 0; i < count; ++i) {
        alignas(16) uint8_t key[16] = {};
        bool built = false;
        for (uint32_t kg = 0; kg < 2 && !built; ++kg) {
            if (guardedBuildKey(items[i], kg, key) > 0) {
                uint32_t got = 0;
                memcpy(&got, key, 4);
                if (got == items[i]) {
                    PieceKey pk{};
                    memcpy(&pk.lo, key, 8);
                    memcpy(&pk.hi, key + 8, 4);
                    pk.item = items[i];
                    dst.push_back(pk);
                    built = true;
                }
            }
        }
    }
}

void buildSinglePiece(uint32_t item, PieceKey& dst) {
    dst = PieceKey{};
    alignas(16) uint8_t key[16] = {};
    for (uint32_t kg = 0; kg < 2; ++kg) {
        if (guardedBuildKey(item, kg, key) > 0) {
            uint32_t got = 0;
            memcpy(&got, key, 4);
            if (got == item) {
                memcpy(&dst.lo, key, 8);
                memcpy(&dst.hi, key + 8, 4);
                dst.item = item;
                return;
            }
        }
    }
}

void initModestCatalog() {
    if (g_catalogInit || !checkEngine()) return;
    g_catalogInit = true;

    addCatalogList(kWomenTops,    sizeof(kWomenTops)    / sizeof(kWomenTops[0]),    g_tops[0]);
    addCatalogList(kWomenBottoms, sizeof(kWomenBottoms) / sizeof(kWomenBottoms[0]), g_bottoms[0]);
    addCatalogList(kMenTops,      sizeof(kMenTops)      / sizeof(kMenTops[0]),      g_tops[1]);
    addCatalogList(kMenBottoms,   sizeof(kMenBottoms)   / sizeof(kMenBottoms[0]),   g_bottoms[1]);
    buildSinglePiece(kLuciaBankShirt,  g_luciaBankShirt);
    buildSinglePiece(kLuciaBankBlazer, g_luciaBankBlazer);
    buildSinglePiece(kLuciaBankPants,  g_luciaBankPants);

    modLog("Catalog built: women(tops=%zu, pants=%zu) men(tops=%zu, pants=%zu) + Lucia Bank-Employee suit",
           g_tops[0].size(), g_bottoms[0].size(), g_tops[1].size(), g_bottoms[1].size());
}

void pumpStreaming() {
    if (g_allStreamed || g_streamAttempts >= 15) return;
    g_streamAttempts++;

    int total = 0, loaded = 0;
    auto pumpOne = [&](PieceKey& pk) {
        if (!pk.lo) return;
        total++;
        if (pk.resident) { loaded++; return; }
        alignas(16) uint8_t key[16] = {};
        memcpy(key, &pk.lo, 8);
        memcpy(key + 8, &pk.hi, 4);
        if (guardedResident(key) == 1) {
            pk.resident = true;
            loaded++;
        } else {
            guardedRequest(key);
        }
    };
    auto pumpVec = [&](std::vector<PieceKey>& vec) {
        for (auto& pk : vec) pumpOne(pk);
    };
    pumpVec(g_tops[0]);
    pumpVec(g_bottoms[0]);
    pumpVec(g_tops[1]);
    pumpVec(g_bottoms[1]);
    pumpOne(g_luciaBankShirt);
    pumpOne(g_luciaBankBlazer);
    pumpOne(g_luciaBankPants);

    if (loaded == total && total > 0) {
        g_allStreamed = true;
        modLog("All %d modest clothing assets resident in RAM (attempt %d) — zero streaming overhead.", loaded, g_streamAttempts);
    } else if (g_streamAttempts == 15) {
        modLog("Streaming complete: %d/%d modest assets resident.", loaded, total);
    }
}

const PieceKey* pickResident(const std::vector<PieceKey>& vec, uint64_t seed) {
    if (vec.empty()) return nullptr;
    size_t start = (size_t)(seed % vec.size());
    for (size_t i = 0; i < vec.size(); ++i) {
        const PieceKey& pk = vec[(start + i) % vec.size()];
        if (pk.resident) return &pk;
    }
    return nullptr;
}

void scanWorldPedPool(uint64_t selfObj, DWORD nowTick) {
    g_pending.clear();
    PoolSnapshot snap{};
    if (!guardedReadPoolHeader(&snap)) return;

    PoolSlot raw[2048];
    int activeCount = guardedCollectPoolSlots(snap, selfObj, raw, 2048);
    if (activeCount <= 0) return;

    for (int i = 0; i < activeCount; ++i) {
        uint64_t uid = raw[i].uid;
        auto it = g_tracked.find(uid);
        if (it != g_tracked.end()) {
            if (nowTick < it->second.nextTick) continue;
        }
        g_pending.push_back(raw[i]);
    }

    if (!g_loggedPoolInfo && activeCount > 0) {
        g_loggedPoolInfo = true;
        modLog("Full-world CPedPool active: capacity=%u, elemSize=0x%X, livePeds=%d (150-300m range)",
               snap.capacity, snap.elemSize, activeCount);
    }
}

bool processOnePoolPed(const PoolSnapshot& snap, const PoolSlot& slot, DWORD nowTick) {
    auto& tr = g_tracked[slot.uid];
    if (nowTick < tr.nextTick) return false;
    if (!guardedStillOccupied(snap, slot.uid)) {
        tr.state = 2;
        return false;
    }

    uint64_t pedObj = slot.pedObj;
    if (!guardedIsHuman(pedObj)) {
        tr.state = 2;
        return false;
    }

    uint32_t ecs = 0;
    if (!readableIn(g_known, pedObj + kEcsOff, 4)) return false;
    memcpy(&ecs, reinterpret_cast<const void*>(pedObj + kEcsOff), 4);
    if (!ecs) return false;

    uint64_t meta = guardedMeta(ecs);
    if (!meta) return false;

    uint32_t cats[kMaxComps];
    int n = guardedReadCategories(meta, cats, kMaxComps);
    if (n <= 0) {
        tr.nextTick = nowTick + 150;
        return false;
    }

    bool hasSwim = false, hasTank = false, hasShort = false, hasWrap = false;
    bool hasUpper = false, hasLower = false;
    bool hasBaseT = false, hasBaseB = false, hasStory = false;
    uint32_t revealCats[24];
    uint32_t nReveal = 0;

    auto addReveal = [&](uint32_t c) {
        for (uint32_t k = 0; k < nReveal; ++k) if (revealCats[k] == c) return;
        if (nReveal < 24) revealCats[nReveal++] = c;
    };

    for (int i = 0; i < n; ++i) {
        uint32_t c = cats[i];
        if (!c) continue;
        if (isSwimOrUnderwear(c))  { hasSwim  = true; addReveal(c); }
        if (isTankTop(c))          { hasTank  = true; addReveal(c); }
        if (isShortOrSkirt(c))     { hasShort = true; addReveal(c); }
        if (isBeachWrap(c))        { hasWrap  = true; addReveal(c); }
        if (isUpperModestCover(c))   hasUpper = true;
        if (isLowerModestCover(c))   hasLower = true;
        if (isBaseTop(c))            hasBaseT = true;
        if (isBaseBot(c))            hasBaseB = true;
        if (isStoryBody(c))          hasStory = true;
    }

    bool needsTop    = hasSwim || hasTank || hasWrap || !hasUpper;
    bool needsBottom = hasSwim || hasShort || hasWrap || !hasLower;

    if (tr.state == 1) {
        tr.state = 2;
        tr.nextTick = nowTick + 2500;
        if (hasUpper && hasLower && hasBaseT && hasBaseB && nReveal > 0) {
            guardedRemoveCategories(pedObj, revealCats, nReveal);
            return true;
        }
        if (!needsTop && !needsBottom) return false;
    }

    if (!needsTop && !needsBottom) {
        tr.state = 2;
        tr.nextTick = nowTick + 2500;
        return false;
    }

    int male = guardedIsMale(pedObj);
    if (male < 0) return false;
    const int gIdx = (male != 0) ? 1 : 0;

    bool woreAny = false;
    uint32_t logTop = 0, logBot = 0;

    // Female story/cutscene characters (e.g. Lucia as companion): classy Bank-Employee suit!
    if (gIdx == 0 && hasStory && g_luciaBankShirt.resident && g_luciaBankBlazer.resident && g_luciaBankPants.resident) {
        if (needsTop) {
            if (guardedDirectEquip(pedObj, g_luciaBankShirt)  == 1) woreAny = true;
            if (guardedDirectEquip(pedObj, g_luciaBankBlazer) == 1) woreAny = true;
            logTop = g_luciaBankBlazer.item;
        }
        if (needsBottom) {
            if (guardedDirectEquip(pedObj, g_luciaBankPants) == 1) woreAny = true;
            logBot = g_luciaBankPants.item;
        }
    } else {
        uint64_t s = splitmix64(slot.uid);
        const PieceKey* topKey = needsTop    ? pickResident(g_tops[gIdx],    s) : nullptr;
        const PieceKey* botKey = needsBottom ? pickResident(g_bottoms[gIdx], splitmix64(s ^ 0xA5A55A5AF0F00F0Full)) : nullptr;

        if ((needsTop && !topKey) || (needsBottom && !botKey)) {
            tr.nextTick = nowTick + 300;
            return false;
        }

        if (topKey && guardedDirectEquip(pedObj, *topKey) == 1) { woreAny = true; logTop = topKey->item; }
        if (botKey && guardedDirectEquip(pedObj, *botKey) == 1) { woreAny = true; logBot = botKey->item; }
    }

    if (woreAny && tr.state != 1) {
        g_totalDressed++;
        if (gIdx == 1) g_menDressed++; else g_womenDressed++;
        if (g_totalDressed <= 5) {
            modLog("Sample #%d (%s) -> top=0x%08X bot=0x%08X",
                   g_totalDressed, (gIdx == 1) ? "male" : "female", logTop, logBot);
        } else if ((g_totalDressed % 25) == 0) {
            modLog("Progress: %d peds modestly dressed (women=%d, men=%d)",
                   g_totalDressed, g_womenDressed, g_menDressed);
        }
    }

    tr.state = 1;
    tr.nextTick = nowTick + 1200;
    return woreAny;
}

// ---- Player Shower / Cutscene / Modesty Guard ------------------------------
// Keeps Lucia in a classy Bank-Employee formal outfit (White Satin Blouse +
// Black Single-Breasted Blazer + Black Wide Creased Suit Pants) in any shower
// or revealing scene, and keeps Jason modestly clothed when bare/showering —
// while never interfering with normal modest outfits in free roam!
void guardPlayerModesty(uint64_t selfObj, DWORD nowTick) {
    if (!selfObj || (nowTick - g_lastPlayerEquip) < 350) return;

    uint32_t ecs = 0;
    if (!readableIn(g_known, selfObj + kEcsOff, 4)) return;
    memcpy(&ecs, reinterpret_cast<const void*>(selfObj + kEcsOff), 4);
    if (!ecs) return;

    uint64_t meta = guardedMeta(ecs);
    if (!meta) return;

    uint32_t cats[kMaxComps];
    int n = guardedReadCategories(meta, cats, kMaxComps);
    if (n <= 0) return;

    bool hasSwim = false, hasTank = false, hasShort = false, hasWrap = false;
    bool hasUpper = false, hasLower = false;
    bool hasBaseT = false, hasBaseB = false;
    uint32_t revealCats[24];
    uint32_t nReveal = 0;

    auto addReveal = [&](uint32_t c) {
        for (uint32_t k = 0; k < nReveal; ++k) if (revealCats[k] == c) return;
        if (nReveal < 24) revealCats[nReveal++] = c;
    };

    for (int i = 0; i < n; ++i) {
        uint32_t c = cats[i];
        if (!c) continue;
        if (isSwimOrUnderwear(c))  { hasSwim  = true; addReveal(c); }
        if (isTankTop(c))          { hasTank  = true; addReveal(c); }
        if (isShortOrSkirt(c))     { hasShort = true; addReveal(c); }
        if (isBeachWrap(c))        { hasWrap  = true; addReveal(c); }
        if (isUpperModestCover(c))   hasUpper = true;
        if (isLowerModestCover(c))   hasLower = true;
        if (isBaseTop(c))            hasBaseT = true;
        if (isBaseBot(c))            hasBaseB = true;
    }

    int male = guardedIsMale(selfObj);
    if (male < 0) return;
    const int gIdx = (male != 0) ? 1 : 0;

    bool needsTop = (gIdx == 0) ? (hasSwim || hasTank  || hasWrap || !hasUpper) : (hasSwim || !hasUpper);
    bool needsBot = (gIdx == 0) ? (hasSwim || hasShort || hasWrap || !hasLower) : (hasSwim || !hasLower);

    if (!needsTop && !needsBot) return;

    // If Lucia already has modest cover on top of leftover revealing layers, strip only the revealing layers
    if (hasUpper && hasLower && hasBaseT && hasBaseB && nReveal > 0) {
        guardedRemoveCategories(selfObj, revealCats, nReveal);
        g_lastPlayerEquip = nowTick;
        return;
    }

    bool wore = false;
    if (gIdx == 0) {
        // Lucia -> Classy Executive Bank-Employee Outfit (White Satin Blouse + Black Blazer + Black Suit Pants)
        if (!g_luciaBankShirt.resident || !g_luciaBankBlazer.resident || !g_luciaBankPants.resident) return;
        if (needsTop) {
            if (guardedDirectEquip(selfObj, g_luciaBankShirt)  == 1) wore = true;
            if (guardedDirectEquip(selfObj, g_luciaBankBlazer) == 1) wore = true;
        }
        if (needsBot) {
            if (guardedDirectEquip(selfObj, g_luciaBankPants) == 1) wore = true;
        }
    } else {
        // Jason -> Clean long-sleeve modest outfit
        const PieceKey* topKey = needsTop ? pickResident(g_tops[1],    5ull) : nullptr;
        const PieceKey* botKey = needsBot ? pickResident(g_bottoms[1], 4ull) : nullptr;
        if ((needsTop && !topKey) || (needsBot && !botKey)) return;
        if (topKey && guardedDirectEquip(selfObj, *topKey) == 1) wore = true;
        if (botKey && guardedDirectEquip(selfObj, *botKey) == 1) wore = true;
    }

    if (wore) {
        g_lastPlayerEquip = nowTick;
        g_playerDressCount++;
        if (g_playerDressCount <= 3) {
            modLog("Player modesty guard active (%s -> %s)",
                   gIdx ? "Jason" : "Lucia",
                   gIdx ? "modest outfit" : "Bank-Employee formal suit");
        }
    }
}

void pruneTracked() {
    if (g_tracked.size() < 600) return;
    PoolSnapshot snap{};
    if (!guardedReadPoolHeader(&snap)) return;
    for (auto it = g_tracked.begin(); it != g_tracked.end(); ) {
        if (!guardedStillOccupied(snap, it->first)) it = g_tracked.erase(it);
        else ++it;
    }
}

void scriptMain() {
    openLogFile();
    modLog("Islamic GTA v1.0.0 started. Press F3 to toggle ON/OFF.");

    DWORD lastStreamPump = 0;
    DWORD lastScan = 0;
    DWORD lastPrune = 0;
    size_t qCursor = 0;

    while (true) {
        DWORD now = GetTickCount();

        bool f3 = (GetAsyncKeyState(VK_F3) & 0x8000) != 0;
        if (f3 && !g_prevF3) {
            g_enabled = !g_enabled;
            modLog("Toggled -> %s (total=%d, women=%d, men=%d)",
                   g_enabled ? "ON" : "OFF", g_totalDressed, g_womenDressed, g_menDressed);
            showNotification(g_enabled ? "Islamic GTA v1.0.0: ON" : "Islamic GTA v1.0.0: OFF");
            if (g_enabled) {
                g_tracked.clear();
                g_pending.clear();
                qCursor = 0;
            }
        }
        g_prevF3 = f3;

        if (g_enabled && !g_faulted) {
            Entity self = nativePlayerPedId();
            if (self.valid() && nativeDoesExist(self)) {
                if (!g_catalogInit) {
                    initModestCatalog();
                }
                if (g_engineState > 0) {
                    if (!g_allStreamed && (now - lastStreamPump >= 500)) {
                        lastStreamPump = now;
                        pumpStreaming();
                    }

                    uint64_t selfObj = guardedResolve(self.a, self.b);

                    if (selfObj && (now - lastScan >= 100)) {
                        lastScan = now;
                        guardPlayerModesty(selfObj, now);
                        scanWorldPedPool(selfObj, now);
                        qCursor = 0;
                    }

                    if (qCursor < g_pending.size()) {
                        PoolSnapshot snap{};
                        if (guardedReadPoolHeader(&snap)) {
                            while (qCursor < g_pending.size() && !g_faulted) {
                                const PoolSlot slot = g_pending[qCursor++];
                                if (processOnePoolPed(snap, slot, now)) {
                                    break;
                                }
                            }
                        }
                    }

                    if (now - lastPrune >= 10000) {
                        lastPrune = now;
                        pruneTracked();
                    }
                }
            }
        }

        scriptWait(16);
    }
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hModule;
        DisableThreadLibraryCalls(hModule);
        scriptRegister(hModule, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(hModule);
        if (g_logFile) { fclose(g_logFile); g_logFile = nullptr; }
    }
    return TRUE;
}
