// ============================================================================
// Islamic GTA v1.2.0 — Modest Leonida (Location-Aware MetaPed Dresser)
// Target: game_scarlett_master.exe (Xbox Series 1.0.2.1) via ViceHook / VISE
// ============================================================================
// Critical fixes in v1.2.0-beta (from screenshots + IslamicGTA.log audit):
//   1. FIXED save-load naked glitch ("كل البنات مفاصيخ بعد لود السيف"):
//      - Previously v1.1.1-beta called RemoveCategories() BEFORE DirectEquipItem()
//        while trusting a cached pk.resident bool. After a save reload evicted
//        assets, RemoveCategories() stripped every woman's bikini/clothes while
//        DirectEquipItem() failed -> 1,150 infinite strip loops & naked beach!
//      - NOW: NEVER PRE-STRIP! Always verify live IsMetaPedAssetResident() and
//        call DirectEquipItem() FIRST. Revealing layers are ONLY removed AFTER
//        a verified modest top (isOurTop) + modest pants (isLowerModestCover)
//        are CONFIRMED live on the ped's MetaPed component list!
//      - Detects save reloads / player switches / pool drops and resets cache +
//        re-streams automatically.
//      - Per-ped retry cap (3 tries + 15s backoff) stops infinite equip loops.
//   2. FIXED open-hoodie bartender & cutout-belly bar patron (Screenshots 1 & 2):
//      - Removed San Fierro Football Sweatshirt (0xB96F5915, off-the-shoulder!).
//      - Tracks exact verified item hashes via def + 0x50 (isOurTop).
//      - Inside ANY interior (bars, clubs, lounges, venues) OR CTX_CLUB, any
//        woman NOT wearing one of our 100%-closed crewneck sweatshirts / closed
//        pullover hoodies (e.g. open-front hoodies, deep-V shirts, keyhole/belly
//        cutout tops) is safely covered with a verified closed modest top!
//      - Outdoors, women in revealing swim/undie/tank/wrap/shorts/skirts or
//        open jackets/cardigans with no inner shirt are covered cleanly.
//   3. Men remain completely untouched UNLESS genuinely naked (body layers
//      present AND zero outer clothing).
//   4. Lucia wears fitted, 100%-closed 2-piece Sweatshirt + straight/skinny jeans.
//   5. Logs exact (x, y, interior, hour) on context changes for easy debugging.
//
// Controls:
//   * Active automatically on game launch.
//   * F3 : Toggle Islamic GTA ON / OFF
// ============================================================================

#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <unordered_set>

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

struct Vec3 { float x = 0.f, y = 0.f, z = 0.f, w = 0.f; };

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
constexpr uint64_t N_PLAYER_PED_ID            = 0x6471F11FF69D8A77ull;
constexpr uint64_t N_DOES_ENTITY_EXIST        = 0xD1F0E9882BD42914ull;
constexpr uint64_t N_GET_ENTITY_COORDS        = 0x6C660BB25792A0F9ull;
constexpr uint64_t N_GET_ENTITY_MODEL         = 0x6DEF2C9A2589560Cull;
constexpr uint64_t N_GET_INTERIOR_FROM_ENTITY = 0xA89B909E4BE89767ull;
constexpr uint64_t N_GET_CLOCK_HOURS          = 0x3D4E6E6637D30DF7ull;

constexpr uint32_t kModelLuciaPlayer = 0xE472B687u; // player_story000_00
constexpr uint32_t kModelLuciaCS     = 0x95F1E309u; // cs_lucia
constexpr uint32_t kModelLuciaIG     = 0xA2C85EB7u; // ig_lucia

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
constexpr uint32_t kItemOff        = 0x50u;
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

// ---- Scene Contexts --------------------------------------------------------
enum Context : int {
    CTX_BEACH = 0,
    CTX_CLUB  = 1,
    CTX_CITY  = 2,
    CTX_RURAL = 3,
    CTX_COUNT = 4
};

const char* contextName(int c) {
    switch (c) {
        case CTX_BEACH: return "BEACH";
        case CTX_CLUB:  return "CLUB";
        case CTX_CITY:  return "CITY";
        case CTX_RURAL: return "RURAL";
        default:        return "CITY";
    }
}

// ---- 100% VERIFIED CLOSED CREWNECK SWEATSHIRTS & PULLOVER HOODIES ----------
// ZERO open fronts, ZERO zipped hoodies, ZERO off-shoulder (removed San Fierro!),
// ZERO missing-arm shirts, ZERO belly gaps!

// 1) BEACH / RESORT / KEYS — light coastal colors
constexpr uint32_t kBeachTops[] = {
    0xCAE9BF6Au, // Onguard Fleece Sweatshirt - Almond
    0x212DA37Au, // Onguard Fleece Sweatshirt - Baby Blue
    0x70F18A4Eu, // Onguard Fleece Sweatshirt - White Heather Melange
    0x1DBA9C94u, // Onguard Fleece Sweatshirt - Muted Sage
    0x797659DAu, // Key Lento Sunset Sweatshirt - Light Yellow
    0x7AED56F8u, // Key Lento Sunset Sweatshirt - Pale Blue
    0x11D90AA1u, // Key Lento Sunset Sweatshirt - White Heather Melange
    0x4F088647u, // Ocean Beach Graphic Sweatshirt - Light Gray Heather Melange
    0xE277629Au, // Key Lento Sunset Hoodie - Cream
    0xE153BE25u, // Key Lento Sunset Hoodie - Light Blue
    0x0A75B296u, // Key Lento Sunset Hoodie - Pale Blue
    0xDC3AD621u, // Key Lento Sunset Hoodie - White Heather Melange
};

constexpr uint32_t kBeachBottoms[] = {
    0x7B5294E5u, // Linen Dress Pants - Ivory
    0x47CBC3C0u, // Linen Dress Pants - Camel
    0x10B0D58Bu, // Linen Dress Pants - Olive
    0xF5231E70u, // Linen Dress Pants - Gray & White Striped
    0x5EB87151u, // Drawstring Pants - Ivory
    0x1B12EA0Bu, // Drawstring Pants - Baby Blue
    0x3D35A9E8u, // Drawstring Pants - Sandstone
    0xED590E98u, // Drawstring Pants - Rich Olive
    0x9A8CA226u, // Cuffed Joggers - Pale Gray
};

// 2) CLUB / NIGHTLIFE / LOUNGE — sleek dark & rich colors (100% closed!)
constexpr uint32_t kClubTops[] = {
    0xD6E9C994u, // Eris Elite Sweatshirt - Black Neoprene
    0x1CFC20F7u, // Key Lento Sunset Sweatshirt - Burgundy
    0x6897B24Du, // Key Lento Sunset Sweatshirt - Classic Blue
    0xC370F539u, // Eris Origins Sweatshirt - Gray Space Dye & White Stripe
    0x60DAA9EBu, // Eris Basics Sweatshirt - Aqua & Fuchsia Colorblock
    0xA996BAFAu, // Vice City Graphic Sweatshirt - Gray Heather Melange
    0xB4468639u, // Key Lento Sunset Hoodie - Burgundy
    0x2165E156u, // Overthot Pullover Hoodie - Black
    0x2F393D64u, // Key Lento Sunset Sweatshirt - Light Gray Heather Melange
};

constexpr uint32_t kClubBottoms[] = {
    0xE4FF680Du, // Linen Dress Pants - Black
    0x8C4CB965u, // Slinger Skinny Jeans - Dark Faded Black
    0x8E22BEB8u, // Slinger Straight Cuffed Jeans - Dark Faded Black
    0x7AAF97D6u, // Slinger Straight Cuffed Jeans - Black Overdye
    0x9D8DDCD1u, // High Waisted Zip Cargos - Black Satin & Silver
    0x56CECF54u, // High Waisted Zip Cargos - Gold Satin
    0x8B373824u, // High Waisted Zip Cargos - White Satin
    0x0527B547u, // Cuffed Joggers - Black
};

// 3) CITY / DOWNTOWN / STREETS — varied everyday streetwear (100% closed!)
constexpr uint32_t kCityTops[] = {
    0x0E328364u, // Hotring Sabre Sweatshirt - Cream
    0x2F393D64u, // Key Lento Sunset Sweatshirt - Light Gray Heather Melange
    0x4427EEBDu, // Quarters Sweatshirt - Light Gray Melange & Red
    0xD6309C52u, // Quarters Sweatshirt - White Heather Melange
    0x05AAF38Du, // Retro Flash FM Sweatshirt - Gray Heather Melange
    0xBB515E6Fu, // Vice City Graphic Sweatshirt - Light Gray Heather Melange
    0x11BD0BADu, // Vice City Graphic Sweatshirt - White
    0x7C74AF36u, // Orson Keele Pullover Hoodie - White
    0x371C0CC2u, // Overthot Pullover Hoodie - Light Blue
};

constexpr uint32_t kCityBottoms[] = {
    0xA0367D27u, // Loose Fit Cuffed Jeans - Medium Faded Indigo
    0x7D92B7E0u, // Loose Fit Cuffed Jeans - Medium Bleach Wash
    0x6A51115Du, // Loose Fit Cuffed Jeans - Raw Indigo
    0xBF692144u, // Slinger Straight Cuffed Jeans - Medium Faded Indigo
    0xD2D5481Cu, // Slinger Straight Cuffed Jeans - Ecru
    0xEDBD3931u, // Slinger Skinny Jeans - Dark Faded Indigo
    0x0527B547u, // Cuffed Joggers - Black
    0x81B80FB2u, // Cuffed Joggers - Midnight Blue
    0xD2E1C774u, // High Waisted Zip Cargos - Ivory
    0x448A2ACBu, // High Waisted Zip Cargos - Rich Olive
};

// 4) RURAL / COUNTRYSIDE / SWAMPS — muted outdoor (San Fierro REMOVED!)
constexpr uint32_t kRuralTops[] = {
    0x97F597B8u, // The FIB Did It Sweatshirt - Cool Gray
    0x72314C98u, // Vintage Taco Bomb Sweatshirt - Dark Gray Heather Melange
    0xEA7FCAD7u, // Old Flying Bravo Sweatshirt - Blue
    0x54DB90A5u, // Trickster Sweatshirt - Sun Bleached Yellow
    0xFDDA0E89u, // Onguard Fleece Sweatshirt - Light Gray Heather Melange
    0x2F617C6Du, // Key Lento Sunset Hoodie - Light Gray Heather Melange
    0x6C5AF73Fu, // Overthot Pullover Hoodie - Light Gray Heather Melange
    0x565E666Du, // Vintage Ripley Hoodie - Light Gray Heather Melange
};

constexpr uint32_t kRuralBottoms[] = {
    0x6CC7F38Bu, // Utility Cargos - Earthy Green
    0x9BBD5171u, // Utility Cargos - Gray Olive
    0x5463C2BFu, // Utility Cargos - Midnight Blue
    0x3AFFCCC4u, // Loose Fit Utility Cargos - Earthy Green
    0x386026F6u, // Large Pocket Cargos - Gray Moss
    0x91A745C1u, // Slinger Straight Cuffed Jeans - Raw Indigo
    0xBF692144u, // Slinger Straight Cuffed Jeans - Medium Faded Indigo
    0x8E22BEB8u, // Slinger Straight Cuffed Jeans - Dark Faded Black
};

// Men's ONLY (catalog_sp gender == 1) — used ONLY when a man is COMPLETELY NAKED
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

// Lucia signature fitted, clean, 100% closed 2-piece outfits
struct PairHashes { uint32_t top; uint32_t bot; };
constexpr PairHashes kLuciaOutfits[CTX_COUNT] = {
    { 0xCAE9BF6Au, 0xD2D5481Cu }, // BEACH: Almond Fleece Sweatshirt + Ecru Straight Jeans
    { 0xD6E9C994u, 0x8C4CB965u }, // CLUB : Black Neoprene Sweatshirt + Dark Faded Black Skinny Jeans
    { 0x0E328364u, 0x8C4CB965u }, // CITY : Cream Sweatshirt + Dark Faded Black Skinny Jeans
    { 0x1CFC20F7u, 0x8E22BEB8u }, // RURAL: Burgundy Sweatshirt + Dark Faded Black Straight Jeans
};

// Known Nightlife / Club Coordinates
struct ClubSpot { float x, y, r; };
constexpr ClubSpot kClubs[] = {
    {  -679.5f,   482.7f, 180.f }, // NINE1NINE (Downtown)
    {  -390.0f,  1066.8f, 140.f }, // The Shore Club (Bayside)
    {  1985.1f,  1361.3f, 140.f }, // Crystal Beach Club (Washington Beach)
    {  1685.4f,   402.2f, 120.f }, // Elements Bar & Lounge (Ocean Beach)
    {  1626.8f,  1367.8f, 120.f }, // Laurie's Cocktail Lounge (Ocean Beach)
    {  2093.2f,  1153.5f, 120.f }, // The Atoll Bar & Grill (Ocean Beach)
    { -1182.4f,  1121.5f, 100.f }, // Hookah Lounge (Rockridge)
    { -1248.6f,  1003.8f, 100.f }, // Cornerback Sports Bar (Rockridge)
};

// ---- MetaPed Category Hashes (verified from settings.zmt) ------------------
bool isSwimwear(uint32_t c) { return c == 0x1FA32872u || c == 0x12E116B2u || c == 0xDBF778A1u; }
bool isUndies(uint32_t c) {
    switch (c) {
        case 0xA997270Cu: case 0x05028601u: case 0xF8B760F6u: // bras
        case 0xB26E035Du: case 0x156C4292u: case 0x8BE5B104u: // lingerie
        case 0x768BC00Au: case 0x3E3E663Eu: case 0xC78A7E1Bu: // undies
            return true;
        default: return false;
    }
}
bool isBeachWrap(uint32_t c) { return c == 0xBF718B3Au || c == 0xD2F55047u || c == 0x398A31B5u; }
bool isTankTop(uint32_t c)   { return c == 0x3F50F104u || c == 0xCDC8E407u || c == 0xC18815D6u; }
bool isShortOrSkirt(uint32_t c) {
    switch (c) {
        case 0x917311A8u: case 0x49C12CE0u: case 0xF5D208E9u: // shorts
        case 0xA0E3AB7Fu: case 0xDAB87ACEu: case 0xFC364CF7u: // skirts
            return true;
        default: return false;
    }
}
bool isClosedCat(uint32_t c) {
    switch (c) {
        case 0x690FFEE0u: case 0x2CAA4535u: case 0x332E92D8u: // sweatshirts
        case 0x70D4BE6Au: case 0x0818A780u: case 0x7C3C43E7u: // hoodies
        case 0x596DBAB8u:                                     // costume
        case 0xF8BB65BEu: case 0xD61925EEu: case 0x67C09EC8u: // armortorso
            return true;
        default: return false;
    }
}
bool isHoodieCat(uint32_t c) { return c == 0x70D4BE6Au || c == 0x0818A780u || c == 0x7C3C43E7u; }
bool isShirtOrTee(uint32_t c) {
    switch (c) {
        case 0x1B3E549Cu: case 0xD0C4E8D3u: case 0xC4F25EB5u: // shirts
        case 0xB7174333u: case 0x2530336Du: case 0x1D36A415u: // tshirts
            return true;
        default: return false;
    }
}
bool isOuterLayer(uint32_t c) {
    switch (c) {
        case 0xB82D0DBAu: case 0xAD664D61u: case 0x53D302D9u: // jackets
        case 0xE06D30CEu: case 0xECE2D351u: case 0x9DEBFCC2u: // coats
        case 0x485EE834u: case 0x52B16A2Eu: case 0x995B4F19u: // vests
        case 0xAC641C9Au: case 0x69BE105Fu: case 0x58FED40Cu: // gilets
            return true;
        default: return false;
    }
}
bool isDress(uint32_t c) { return c == 0xE067789Fu || c == 0xF6DA9DB6u || c == 0x98647411u; }
bool isLowerModestCover(uint32_t c) {
    switch (c) {
        case 0x1D4C528Au: case 0xC9A23663u: case 0xAED56539u: // pants
        case 0xE067789Fu: case 0xF6DA9DB6u: case 0x98647411u: // dress
        case 0x596DBAB8u:                                     // costume
            return true;
        default: return false;
    }
}
bool isBaseTop(uint32_t c) {
    return c == 0x34596CE1u || c == 0xB094E700u || c == 0x05DCC7A8u ||
           c == 0x3817131Du || c == 0xCFDFF07Du || c == 0x71D870ADu;
}
bool isBaseBot(uint32_t c) {
    return c == 0x4E347DC1u || c == 0x6EDE472Eu || c == 0x121D2B2Bu ||
           c == 0x44925BFDu || c == 0x4B894C48u || c == 0xA684DF51u;
}

// ---- 48-Slot Heap Regions Cache --------------------------------------------
struct Regions { uint64_t lo[48]; uint64_t hi[48]; int n; };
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
        r.lo[slot] = lo; r.hi[slot] = hi;
    }
    return true;
}

int forgetRegions() { g_known.n = 0; return -1; }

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

std::vector<PieceKey> g_womenTops[CTX_COUNT];
std::vector<PieceKey> g_womenBots[CTX_COUNT];
std::vector<PieceKey> g_menTops;
std::vector<PieceKey> g_menBots;
PieceKey g_luciaTop[CTX_COUNT];
PieceKey g_luciaBot[CTX_COUNT];
std::unordered_set<uint32_t> g_verifiedTopItems; // EXACT closed tops we own!
std::unordered_set<uint32_t> g_verifiedBotItems;

bool g_catalogInit = false;
bool g_allStreamed = false;
int g_streamAttempts = 0;
bool g_loggedPoolInfo = false;
int g_totalDressed = 0;
int g_womenDressed = 0;
int g_menDressed = 0;

int g_currentCtx = CTX_CITY;
bool g_currentIndoor = false;
int g_lastLoggedCtx = -1;
bool g_lastLoggedIndoor = false;
DWORD g_lastCtxUpdate = 0;
DWORD g_lastResCheck = 0;
int g_prevLiveCount = 0;
uint64_t g_lastSelfA = 0, g_lastSelfB = 0;

bool g_haveCoordsNative = false;
bool g_haveModelNative = false;
bool g_haveInteriorNative = false;
bool g_haveClockNative = false;

struct PoolSlot { uint64_t uid; uint64_t pedObj; };
struct PedTrack {
    uint8_t state = 0; // 0=new, 1=equip_sent_verify, 2=done/backoff
    uint8_t tries = 0;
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
    nativePush64(e.a); nativePush64(e.b);
    uint64_t* r = nativeCall();
    return r && (*(int*)r != 0);
}

Vec3 nativeEntityCoords(const Entity& e) {
    Vec3 v{};
    if (!g_haveCoordsNative) return v;
    nativeInit(N_GET_ENTITY_COORDS);
    nativePush64(e.a); nativePush64(e.b); nativePush64(0);
    uint64_t* r = nativeCall();
    if (r) memcpy(&v, r, sizeof(Vec3));
    return v;
}

uint32_t nativeEntityModel(const Entity& e) {
    if (!g_haveModelNative) return 0;
    nativeInit(N_GET_ENTITY_MODEL);
    nativePush64(e.a); nativePush64(e.b);
    uint64_t* r = nativeCall();
    return r ? (uint32_t)(r[0] & 0xFFFFFFFFull) : 0;
}

int nativeInteriorFromEntity(const Entity& e) {
    if (!g_haveInteriorNative) return 0;
    nativeInit(N_GET_INTERIOR_FROM_ENTITY);
    nativePush64(e.a); nativePush64(e.b);
    uint64_t* r = nativeCall();
    return r ? *(int*)r : 0;
}

int nativeClockHours() {
    if (!g_haveClockNative) return 12;
    nativeInit(N_GET_CLOCK_HOURS);
    uint64_t* r = nativeCall();
    return r ? *(int*)r : 12;
}

int detectContext(const Entity& self, bool& outIndoor, Vec3& outPos, int& outHour) {
    outIndoor = false;
    outPos = Vec3{};
    outHour = 12;
    if (!g_haveCoordsNative) return CTX_CITY;
    outPos = nativeEntityCoords(self);
    if (!std::isfinite(outPos.x) || !std::isfinite(outPos.y)) return CTX_CITY;

    int interior = nativeInteriorFromEntity(self);
    outIndoor = (interior != 0);
    outHour = nativeClockHours();

    for (const auto& c : kClubs) {
        float dx = outPos.x - c.x;
        float dy = outPos.y - c.y;
        if (dx * dx + dy * dy <= c.r * c.r) return CTX_CLUB;
    }

    if (outIndoor && (outHour >= 19 || outHour <= 6)) return CTX_CLUB;
    if (outPos.x >= 1100.f && outPos.y >= -500.f && outPos.y <= 3000.f) return CTX_BEACH;
    if (outPos.y <= -4800.f) return CTX_BEACH;
    if (outPos.x <= -1900.f || outPos.y >= 3200.f) return CTX_RURAL;
    return CTX_CITY;
}

// ---- SEH-Guarded Engine Calls ----------------------------------------------
bool checkEngine() {
    if (g_faulted) return false;
    if (g_engineState != 0) return g_engineState > 0;
    g_engineState = -1;

    g_base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_base || !readable(g_base, 0x400)) { modLog("game base unavailable"); return false; }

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
    if (!ok) { modLog("Engine 1.0.2.1 signature verification failed"); return false; }

    g_haveCoordsNative   = nativeExists(N_GET_ENTITY_COORDS) != 0;
    g_haveModelNative    = nativeExists(N_GET_ENTITY_MODEL) != 0;
    g_haveInteriorNative = nativeExists(N_GET_INTERIOR_FROM_ENTITY) != 0;
    g_haveClockNative    = nativeExists(N_GET_CLOCK_HOURS) != 0;

    g_engineState = 1;
    modLog("Engine 1.0.2.1 OK (coords=%d model=%d interior=%d clock=%d)",
           g_haveCoordsNative, g_haveModelNative, g_haveInteriorNative, g_haveClockNative);
    return true;
}

uint64_t guardedResolve(uint64_t a, uint64_t b) {
    alignas(16) uint64_t ref[2] = {a, b};
    __try { return reinterpret_cast<ResolveFn>(g_base + kResolveRva)(ref); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return 0; }
}

uint64_t guardedMeta(uint32_t ecs) {
    __try { return reinterpret_cast<MetaFn>(g_base + kMetaRva)(ecs); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return 0; }
}

// Reads BOTH item hash (def + 0x50) and category hash (def + 0x54)
int guardedReadPieces(uint64_t meta, uint32_t* outItems, uint32_t* outCats, uint32_t maxCount) {
    Regions& seen = g_known;
    __try {
        if (!readableIn(seen, meta + kCountOff, 8)) return forgetRegions();
        uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxComps || count > maxCount) return forgetRegions();
        for (uint32_t i = 0; i < count; ++i) {
            uint64_t blockAt = meta + kBlocksOff + uint64_t(i / 3) * 8;
            if (!readableIn(seen, blockAt, 8)) return forgetRegions();
            uint64_t blockPtr = *reinterpret_cast<const uint64_t*>(blockAt);
            if (!blockPtr) { outItems[i] = 0; outCats[i] = 0; continue; }
            uint64_t entry = blockPtr + uint64_t(i % 3) * kEntrySize;
            if (!readableIn(seen, entry, 8)) return forgetRegions();
            uint64_t def = *reinterpret_cast<const uint64_t*>(entry);
            if (!def || !readableIn(seen, def + kItemOff, 8)) { outItems[i] = 0; outCats[i] = 0; continue; }
            outItems[i] = *reinterpret_cast<const uint32_t*>(def + kItemOff);
            outCats[i]  = *reinterpret_cast<const uint32_t*>(def + kCatOff);
        }
        return (int)count;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return forgetRegions(); }
}

int guardedIsHuman(uint64_t pedObj) {
    __try {
        if (!readableIn(g_known, pedObj + kModelInfoOff, 8)) return 0;
        uint64_t mi = *reinterpret_cast<const uint64_t*>(pedObj + kModelInfoOff);
        if (!mi || !readableIn(g_known, mi + kHumanTagOff, 4)) return 0;
        uint32_t h = *reinterpret_cast<const uint32_t*>(mi + kHumanTagOff);
        return (h == 0u || h == kHumanTagHash) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

int guardedIsMale(uint64_t pedObj) {
    __try { return reinterpret_cast<IsPedMaleFn>(g_base + kIsPedMaleRva)(pedObj) ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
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
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return -1; }
}

int guardedBuildKey(uint32_t item, uint32_t keyGender, uint8_t* keyOut) {
    __try {
        memset(keyOut, 0, 16);
        reinterpret_cast<KeyFn>(g_base + kKeyRva)(keyOut, item, keyGender, 0);
        keyOut[10] = 0x0F;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return -1; }
}

int guardedResident(const uint8_t* key) {
    __try { return reinterpret_cast<ResidentFn>(g_base + kResidentRva)(key) ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return -1; }
}

bool isPieceLiveResident(const PieceKey& pk) {
    if (!pk.lo) return false;
    alignas(16) uint8_t key[16] = {};
    memcpy(key, &pk.lo, 8);
    memcpy(key + 8, &pk.hi, 4);
    return guardedResident(key) == 1;
}

int guardedRequest(const uint8_t* key) {
    alignas(16) uint8_t out[16] = {};
    alignas(16) float pos[4] = {};
    alignas(32) Delegate none[2] = {};
    __try {
        reinterpret_cast<RequestFn>(g_base + kRequestRva)(out, key, 0, pos, &none[0], &none[1]);
        return memcmp(out, key, 12) == 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return -1; }
}

bool guardedRemoveCategories(uint64_t pedObj, const uint32_t* cats, uint32_t count) {
    if (!count) return true;
    Slice s{cats, count, 0};
    __try {
        reinterpret_cast<RemoveFn>(g_base + kRemoveRva)(pedObj, &s, nullptr, kRemoveFlags);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_faulted = true; return false; }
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
        return readableIn(g_known, out->flagsPtr, (size_t)out->capacity * 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) { forgetRegions(); return false; }
}

bool guardedStillOccupied(const PoolSnapshot& snap, uint64_t uid) {
    uint32_t idx = (uint32_t)(uid & 0xFFFFFFFFull);
    uint32_t wantFlag = (uint32_t)(uid >> 32);
    if (idx >= snap.capacity) return false;
    __try {
        const uint32_t* fl = reinterpret_cast<const uint32_t*>(snap.flagsPtr);
        return fl[idx] == wantFlag && (wantFlag & snap.mask) == snap.mask;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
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
    } __except (EXCEPTION_EXECUTE_HANDLER) { forgetRegions(); return -1; }
}

// ---- Modest Catalog Initialization & Streaming -----------------------------
void buildPiece(uint32_t item, uint32_t preferGender, PieceKey& dst) {
    dst = PieceKey{};
    alignas(16) uint8_t key[16] = {};
    uint32_t order[2] = { preferGender, preferGender ^ 1u };
    for (uint32_t kg : order) {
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

void addCatalogList(const uint32_t* items, size_t count, uint32_t preferGender,
                    std::vector<PieceKey>& dst, std::unordered_set<uint32_t>* verifySet) {
    dst.clear();
    for (size_t i = 0; i < count; ++i) {
        PieceKey pk{};
        buildPiece(items[i], preferGender, pk);
        if (pk.lo) {
            dst.push_back(pk);
            if (verifySet) verifySet->insert(pk.item);
        }
    }
}

void initModestCatalog() {
    if (g_catalogInit || !checkEngine()) return;
    g_catalogInit = true;

    addCatalogList(kBeachTops,    sizeof(kBeachTops)/sizeof(kBeachTops[0]),       0, g_womenTops[CTX_BEACH], &g_verifiedTopItems);
    addCatalogList(kBeachBottoms, sizeof(kBeachBottoms)/sizeof(kBeachBottoms[0]), 0, g_womenBots[CTX_BEACH], &g_verifiedBotItems);
    addCatalogList(kClubTops,     sizeof(kClubTops)/sizeof(kClubTops[0]),         0, g_womenTops[CTX_CLUB],  &g_verifiedTopItems);
    addCatalogList(kClubBottoms,  sizeof(kClubBottoms)/sizeof(kClubBottoms[0]),   0, g_womenBots[CTX_CLUB],  &g_verifiedBotItems);
    addCatalogList(kCityTops,     sizeof(kCityTops)/sizeof(kCityTops[0]),         0, g_womenTops[CTX_CITY],  &g_verifiedTopItems);
    addCatalogList(kCityBottoms,  sizeof(kCityBottoms)/sizeof(kCityBottoms[0]),   0, g_womenBots[CTX_CITY],  &g_verifiedBotItems);
    addCatalogList(kRuralTops,    sizeof(kRuralTops)/sizeof(kRuralTops[0]),       0, g_womenTops[CTX_RURAL], &g_verifiedTopItems);
    addCatalogList(kRuralBottoms, sizeof(kRuralBottoms)/sizeof(kRuralBottoms[0]), 0, g_womenBots[CTX_RURAL], &g_verifiedBotItems);

    addCatalogList(kMenTops,    sizeof(kMenTops)/sizeof(kMenTops[0]),       1, g_menTops, nullptr);
    addCatalogList(kMenBottoms, sizeof(kMenBottoms)/sizeof(kMenBottoms[0]), 1, g_menBots, nullptr);

    for (int c = 0; c < CTX_COUNT; ++c) {
        buildPiece(kLuciaOutfits[c].top, 0, g_luciaTop[c]);
        buildPiece(kLuciaOutfits[c].bot, 0, g_luciaBot[c]);
        if (g_luciaTop[c].lo) g_verifiedTopItems.insert(g_luciaTop[c].item);
        if (g_luciaBot[c].lo) g_verifiedBotItems.insert(g_luciaBot[c].item);
    }

    modLog("Catalog ready (safe equip-first): BEACH(%zu/%zu) CLUB(%zu/%zu) CITY(%zu/%zu) RURAL(%zu/%zu) MEN_NUDE(%zu/%zu)",
           g_womenTops[0].size(), g_womenBots[0].size(),
           g_womenTops[1].size(), g_womenBots[1].size(),
           g_womenTops[2].size(), g_womenBots[2].size(),
           g_womenTops[3].size(), g_womenBots[3].size(),
           g_menTops.size(), g_menBots.size());
}

void resetTrackingAndRestream(const char* reason) {
    modLog("State reset (%s) — re-streaming & re-checking world.", reason);
    g_allStreamed = false;
    g_streamAttempts = 0;
    g_tracked.clear();
    g_pending.clear();
    g_known.n = 0;
    auto clearFlag = [](std::vector<PieceKey>& v) { for (auto& p : v) p.resident = false; };
    for (int c = 0; c < CTX_COUNT; ++c) {
        clearFlag(g_womenTops[c]);
        clearFlag(g_womenBots[c]);
        g_luciaTop[c].resident = false;
        g_luciaBot[c].resident = false;
    }
    clearFlag(g_menTops);
    clearFlag(g_menBots);
}

void pumpStreaming() {
    if (g_allStreamed || g_streamAttempts >= 25) return;
    g_streamAttempts++;

    int total = 0, loaded = 0;
    auto pumpOne = [&](PieceKey& pk) {
        if (!pk.lo) return;
        total++;
        if (pk.resident) { loaded++; return; }
        alignas(16) uint8_t key[16] = {};
        memcpy(key, &pk.lo, 8);
        memcpy(key + 8, &pk.hi, 4);
        if (guardedResident(key) == 1) { pk.resident = true; loaded++; }
        else { guardedRequest(key); }
    };
    auto pumpVec = [&](std::vector<PieceKey>& v) { for (auto& p : v) pumpOne(p); };

    for (int c = 0; c < CTX_COUNT; ++c) {
        pumpVec(g_womenTops[c]);
        pumpVec(g_womenBots[c]);
        pumpOne(g_luciaTop[c]);
        pumpOne(g_luciaBot[c]);
    }
    pumpVec(g_menTops);
    pumpVec(g_menBots);

    if (loaded == total && total > 0) {
        g_allStreamed = true;
        modLog("All %d closed modest assets resident in RAM (attempt %d).", loaded, g_streamAttempts);
    } else if (g_streamAttempts == 25) {
        modLog("Streaming finished: %d/%d assets resident.", loaded, total);
    }
}

// Re-verify cached residency every 2s so a save reload immediately triggers re-streaming
void verifyStreamingAlive() {
    if (!g_allStreamed) return;
    if (!g_luciaTop[CTX_CITY].resident || !isPieceLiveResident(g_luciaTop[CTX_CITY]) ||
        !isPieceLiveResident(g_womenTops[CTX_BEACH][0])) {
        resetTrackingAndRestream("assets evicted / save reloaded");
    }
}

const PieceKey* pickLiveResident(const std::vector<PieceKey>& vec, uint64_t seed) {
    if (vec.empty()) return nullptr;
    size_t start = (size_t)(seed % vec.size());
    for (size_t i = 0; i < vec.size(); ++i) {
        const PieceKey& pk = vec[(start + i) % vec.size()];
        if (pk.resident && isPieceLiveResident(pk)) return &pk;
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

    // Detect sudden pool drop (save load / mission teleport)
    if (g_prevLiveCount >= 30 && activeCount < g_prevLiveCount / 3) {
        resetTrackingAndRestream("CPedPool dropped sharply (save load / scene reload)");
    }
    g_prevLiveCount = activeCount;

    for (int i = 0; i < activeCount; ++i) {
        uint64_t uid = raw[i].uid;
        auto it = g_tracked.find(uid);
        if (it != g_tracked.end() && nowTick < it->second.nextTick) continue;
        g_pending.push_back(raw[i]);
    }

    if (!g_loggedPoolInfo && activeCount > 0) {
        g_loggedPoolInfo = true;
        modLog("CPedPool active: capacity=%u, elemSize=0x%X, livePeds=%d",
               snap.capacity, snap.elemSize, activeCount);
    }
}

// ---- Core Evaluation Helper (Shared by NPCs & Player) ----------------------
struct ModestyScan {
    bool hasSwim = false, hasUndie = false, hasTank = false, hasShort = false, hasWrap = false;
    bool hasClosedCat = false, hasOurTop = false, hasOurBot = false, hasHoodie = false;
    bool hasShirtOrTee = false, hasOuter = false, hasDress = false;
    bool hasLower = false, hasBaseT = false, hasBaseB = false;

    uint32_t revealCats[32]; uint32_t nReveal = 0;
    uint32_t outerCats[16];  uint32_t nOuter = 0;
    uint32_t shirtCats[16];  uint32_t nShirt = 0;
    uint32_t hoodieCats[8];  uint32_t nHoodie = 0;

    void addUnique(uint32_t* arr, uint32_t& cnt, uint32_t cap, uint32_t c) {
        for (uint32_t k = 0; k < cnt; ++k) if (arr[k] == c) return;
        if (cnt < cap) arr[cnt++] = c;
    }

    void scan(const uint32_t* items, const uint32_t* cats, int n) {
        for (int i = 0; i < n; ++i) {
            uint32_t c = cats[i];
            uint32_t it = items[i];
            if (!c) continue;
            if (it && g_verifiedTopItems.count(it)) hasOurTop = true;
            if (it && g_verifiedBotItems.count(it)) hasOurBot = true;
            if (isSwimwear(c))         { hasSwim = true;  addUnique(revealCats, nReveal, 32, c); }
            if (isUndies(c))           { hasUndie = true; addUnique(revealCats, nReveal, 32, c); }
            if (isTankTop(c))          { hasTank = true;  addUnique(revealCats, nReveal, 32, c); }
            if (isShortOrSkirt(c))     { hasShort = true; addUnique(revealCats, nReveal, 32, c); }
            if (isBeachWrap(c))        { hasWrap = true;  addUnique(revealCats, nReveal, 32, c); }
            if (isClosedCat(c))          hasClosedCat = true;
            if (isHoodieCat(c))        { hasHoodie = true;     addUnique(hoodieCats, nHoodie, 8, c); }
            if (isShirtOrTee(c))       { hasShirtOrTee = true; addUnique(shirtCats, nShirt, 16, c); }
            if (isOuterLayer(c))       { hasOuter = true;      addUnique(outerCats, nOuter, 16, c); }
            if (isDress(c))              hasDress = true;
            if (isLowerModestCover(c))   hasLower = true;
            if (isBaseTop(c))            hasBaseT = true;
            if (isBaseBot(c))            hasBaseB = true;
        }
    }
};

// Safely remove ONLY conflicting layers AFTER verifying closed cover is ACTUALLY equipped!
void stripAfterConfirmed(uint64_t pedObj, const ModestyScan& ms, bool stripOuter, bool stripShirts, bool stripHoodies) {
    if (!(ms.hasBaseT && ms.hasBaseB)) return;
    uint32_t toStrip[48];
    uint32_t nStrip = 0;
    auto push = [&](uint32_t c) {
        for (uint32_t k = 0; k < nStrip; ++k) if (toStrip[k] == c) return;
        if (nStrip < 48) toStrip[nStrip++] = c;
    };
    for (uint32_t i = 0; i < ms.nReveal; ++i) push(ms.revealCats[i]);
    if (stripOuter)   for (uint32_t i = 0; i < ms.nOuter; ++i)  push(ms.outerCats[i]);
    if (stripShirts)  for (uint32_t i = 0; i < ms.nShirt; ++i)  push(ms.shirtCats[i]);
    if (stripHoodies) for (uint32_t i = 0; i < ms.nHoodie; ++i) push(ms.hoodieCats[i]);
    if (nStrip > 0) guardedRemoveCategories(pedObj, toStrip, nStrip);
}

bool processOnePoolPed(const PoolSnapshot& snap, const PoolSlot& slot, DWORD nowTick) {
    auto& tr = g_tracked[slot.uid];
    if (nowTick < tr.nextTick) return false;
    if (!guardedStillOccupied(snap, slot.uid)) { tr.state = 2; tr.nextTick = nowTick + 5000; return false; }

    uint64_t pedObj = slot.pedObj;
    if (!guardedIsHuman(pedObj)) { tr.state = 2; tr.nextTick = nowTick + 10000; return false; }

    uint32_t ecs = 0;
    if (!readableIn(g_known, pedObj + kEcsOff, 4)) return false;
    memcpy(&ecs, reinterpret_cast<const void*>(pedObj + kEcsOff), 4);
    if (!ecs) return false;

    uint64_t meta = guardedMeta(ecs);
    if (!meta) return false;

    uint32_t items[kMaxComps];
    uint32_t cats[kMaxComps];
    int n = guardedReadPieces(meta, items, cats, kMaxComps);
    if (n <= 0) { tr.nextTick = nowTick + 200; return false; }

    ModestyScan ms;
    ms.scan(items, cats, n);

    int male = guardedIsMale(pedObj);
    if (male < 0) return false;

    const int ctx = g_currentCtx;
    const bool strictIndoor = (ctx == CTX_CLUB) || g_currentIndoor;

    bool needsTop = false;
    bool needsBot = false;
    bool stripOuter = false;
    bool stripShirts = false;
    bool stripHoodies = false;

    if (male == 0) {
        // Already wearing our verified closed modest outfit -> just clean leftover revealing layers safely!
        if (ms.hasOurTop && ms.hasLower) {
            if (ms.nReveal > 0) {
                stripAfterConfirmed(pedObj, ms, false, false, false);
            }
            tr.state = 2;
            tr.tries = 0;
            tr.nextTick = nowTick + 4000;
            return ms.nReveal > 0;
        }

        // Open outer layer (jacket/cardigan/vest/gilet) with NO inner shirt -> bare chest!
        bool openOuterBare = ms.hasOuter && !ms.hasOurTop && !ms.hasClosedCat && !ms.hasShirtOrTee && !ms.hasDress;
        // Inside ANY bar/club/interior, any unverified shirt/tee/hoodie can be open-front or cutout belly!
        bool indoorUnverifiedTop = strictIndoor && !ms.hasOurTop && !ms.hasDress && (ms.hasShirtOrTee || ms.hasHoodie);
        // Missing top completely
        bool noUpper = !ms.hasOurTop && !ms.hasClosedCat && !ms.hasShirtOrTee && !ms.hasDress;

        needsTop = !ms.hasOurTop && (ms.hasSwim || ms.hasUndie || ms.hasTank || ms.hasWrap || openOuterBare || indoorUnverifiedTop || noUpper);
        needsBot = !ms.hasOurBot && (ms.hasSwim || ms.hasUndie || ms.hasShort || ms.hasWrap || !ms.hasLower);

        // Remember what outer/shirt layers to clean ONLY AFTER our verified top is CONFIRMED on!
        if (ms.hasOurTop && ms.hasOuter && !ms.hasDress) stripOuter = true;
        if (ms.hasOurTop && strictIndoor && ms.hasShirtOrTee) stripShirts = true;
        if (ms.hasOurTop && strictIndoor && ms.hasHoodie && !ms.hasClosedCat) stripHoodies = true;
    } else {
        // MEN: ONLY dress if separate body layers exist AND completely naked
        bool isCompletelyNaked = ms.hasBaseT && ms.hasBaseB &&
                                   !ms.hasClosedCat && !ms.hasShirtOrTee && !ms.hasOuter &&
                                   !ms.hasLower && !ms.hasShort && !ms.hasSwim;
        if (!isCompletelyNaked) {
            tr.state = 2;
            tr.nextTick = nowTick + 4000;
            return false;
        }
        needsTop = true;
        needsBot = true;
    }

    // Verification pass (state == 1): NEVER strip unless modest top & lower are CONFIRMED live!
    if (tr.state == 1) {
        bool topConfirmed = (male == 0) ? (ms.hasOurTop || (!needsTop && (ms.hasClosedCat || ms.hasDress || ms.hasShirtOrTee)))
                                        : (ms.hasClosedCat || ms.hasShirtOrTee);
        bool botConfirmed = ms.hasLower;

        if (topConfirmed && botConfirmed) {
            stripAfterConfirmed(pedObj, ms, stripOuter, stripShirts, stripHoodies);
            tr.state = 2;
            tr.tries = 0;
            tr.nextTick = nowTick + 4000;
            return true;
        }
        // Not applied yet — back off cleanly after 3 tries (NEVER strip!)
        if (tr.tries >= 3) {
            tr.state = 2;
            tr.nextTick = nowTick + 15000;
            return false;
        }
    }

    if (!needsTop && !needsBot) {
        // Only strip leftover revealing layers if modest cover is already CONFIRMED present!
        if (male == 0 && ms.hasOurTop && ms.hasLower && (ms.nReveal > 0 || stripOuter || stripShirts)) {
            stripAfterConfirmed(pedObj, ms, stripOuter, stripShirts, stripHoodies);
        }
        tr.state = 2;
        tr.tries = 0;
        tr.nextTick = nowTick + 4000;
        return false;
    }

    uint64_t s1 = splitmix64(slot.uid ^ 0xD6E8FEB86659FD93ull);
    uint64_t s2 = splitmix64(s1 ^ 0xA5A55A5AF0F00F0Full);

    const PieceKey* topKey = nullptr;
    const PieceKey* botKey = nullptr;

    if (male == 0) {
        if (needsTop) topKey = pickLiveResident(g_womenTops[ctx], s1);
        if (needsBot) botKey = pickLiveResident(g_womenBots[ctx], s2);
    } else {
        if (needsTop) topKey = pickLiveResident(g_menTops, s1);
        if (needsBot) botKey = pickLiveResident(g_menBots, s2);
    }

    if ((needsTop && !topKey) || (needsBot && !botKey)) {
        tr.nextTick = nowTick + 600;
        return false;
    }

    // SAFE EQUIP-FIRST: NEVER call RemoveCategories before equipping!
    bool woreAny = false;
    uint32_t logTop = 0, logBot = 0;
    if (topKey && guardedDirectEquip(pedObj, *topKey) == 1) { woreAny = true; logTop = topKey->item; }
    if (botKey && guardedDirectEquip(pedObj, *botKey) == 1) { woreAny = true; logBot = botKey->item; }

    tr.tries++;
    if (woreAny && tr.tries == 1) {
        g_totalDressed++;
        if (male == 1) g_menDressed++; else g_womenDressed++;
        if (g_totalDressed <= 10) {
            modLog("Sample #%d (%s, %s%s) -> top=0x%08X bot=0x%08X",
                   g_totalDressed, male ? "naked-male" : "female",
                   contextName(ctx), g_currentIndoor ? "+IN" : "", logTop, logBot);
        } else if ((g_totalDressed % 25) == 0) {
            modLog("Progress: %d dressed (women=%d, naked-men=%d, ctx=%s%s)",
                   g_totalDressed, g_womenDressed, g_menDressed,
                   contextName(ctx), g_currentIndoor ? "+IN" : "");
        }
    }

    tr.state = 1;
    tr.nextTick = nowTick + 1200;
    return woreAny;
}

// ---- Player Modesty Guard (SAFE EQUIP-FIRST, NO PRE-STRIP!) ----------------
void guardPlayerModesty(const Entity& self, uint64_t selfObj, DWORD nowTick) {
    if (!selfObj || (nowTick - g_lastPlayerEquip) < 400) return;

    uint32_t ecs = 0;
    if (!readableIn(g_known, selfObj + kEcsOff, 4)) return;
    memcpy(&ecs, reinterpret_cast<const void*>(selfObj + kEcsOff), 4);
    if (!ecs) return;

    uint64_t meta = guardedMeta(ecs);
    if (!meta) return;

    uint32_t items[kMaxComps];
    uint32_t cats[kMaxComps];
    int n = guardedReadPieces(meta, items, cats, kMaxComps);
    if (n <= 0) return;

    ModestyScan ms;
    ms.scan(items, cats, n);

    int male = guardedIsMale(selfObj);
    if (male < 0) return;

    const int ctx = g_currentCtx;
    bool needsTop = false;
    bool needsBot = false;

    if (male == 0) {
        // Lucia already wearing our verified closed top + pants? Clean only leftover revealing layers!
        if (ms.hasOurTop && ms.hasLower) {
            if (ms.nReveal > 0) {
                stripAfterConfirmed(selfObj, ms, ms.hasOuter, false, false);
                g_lastPlayerEquip = nowTick;
            }
            return;
        }
        bool openOuterBare = ms.hasOuter && !ms.hasOurTop && !ms.hasClosedCat && !ms.hasShirtOrTee && !ms.hasDress;
        bool noUpper = !ms.hasOurTop && !ms.hasClosedCat && !ms.hasShirtOrTee && !ms.hasDress;
        needsTop = !ms.hasOurTop && (ms.hasSwim || ms.hasUndie || ms.hasTank || ms.hasWrap || openOuterBare || noUpper);
        needsBot = !ms.hasOurBot && (ms.hasSwim || ms.hasUndie || ms.hasShort || ms.hasWrap || !ms.hasLower);
    } else {
        // Jason: ONLY dress when completely naked (e.g., shower)
        if (ms.hasClosedCat || ms.hasShirtOrTee || ms.hasOuter || ms.hasLower || ms.hasShort || ms.hasSwim) return;
        needsTop = true;
        needsBot = true;
    }

    if (!needsTop && !needsBot) return;

    // SAFE EQUIP-FIRST: never strip player before modest piece is confirmed live!
    bool wore = false;
    if (male == 0) {
        uint32_t model = nativeEntityModel(self);
        bool isLucia = (!g_haveModelNative) || model == kModelLuciaPlayer || model == kModelLuciaCS || model == kModelLuciaIG;
        if (isLucia && isPieceLiveResident(g_luciaTop[ctx]) && isPieceLiveResident(g_luciaBot[ctx])) {
            if (needsTop && guardedDirectEquip(selfObj, g_luciaTop[ctx]) == 1) wore = true;
            if (needsBot && guardedDirectEquip(selfObj, g_luciaBot[ctx]) == 1) wore = true;
        } else {
            const PieceKey* topKey = needsTop ? pickLiveResident(g_womenTops[ctx], 0x11ull) : nullptr;
            const PieceKey* botKey = needsBot ? pickLiveResident(g_womenBots[ctx], 0x22ull) : nullptr;
            if (topKey && guardedDirectEquip(selfObj, *topKey) == 1) wore = true;
            if (botKey && guardedDirectEquip(selfObj, *botKey) == 1) wore = true;
        }
    } else {
        const PieceKey* topKey = pickLiveResident(g_menTops, 5ull);
        const PieceKey* botKey = pickLiveResident(g_menBots, 4ull);
        if (!topKey || !botKey) return;
        if (guardedDirectEquip(selfObj, *topKey) == 1) wore = true;
        if (guardedDirectEquip(selfObj, *botKey) == 1) wore = true;
    }

    if (wore) {
        g_lastPlayerEquip = nowTick;
        g_playerDressCount++;
        if (g_playerDressCount <= 5) {
            modLog("Player guard (%s, %s) equipped closed modest outfit",
                   male ? "Jason" : "Lucia", contextName(ctx));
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
    modLog("Islamic GTA v1.2.0 started (safe equip-first). Press F3 to toggle ON/OFF.");

    DWORD lastStreamPump = 0;
    DWORD lastScan = 0;
    DWORD lastPrune = 0;
    size_t qCursor = 0;

    while (true) {
        DWORD now = GetTickCount();

        bool f3 = (GetAsyncKeyState(VK_F3) & 0x8000) != 0;
        if (f3 && !g_prevF3) {
            g_enabled = !g_enabled;
            modLog("Toggled -> %s (total=%d, women=%d, naked-men=%d, ctx=%s%s)",
                   g_enabled ? "ON" : "OFF", g_totalDressed, g_womenDressed, g_menDressed,
                   contextName(g_currentCtx), g_currentIndoor ? "+IN" : "");
            showNotification(g_enabled ? "Islamic GTA v1.2.0: ON" : "Islamic GTA v1.2.0: OFF");
            if (g_enabled) resetTrackingAndRestream("F3 toggled ON");
        }
        g_prevF3 = f3;

        if (g_enabled && !g_faulted) {
            Entity self = nativePlayerPedId();
            if (self.valid() && nativeDoesExist(self)) {
                // Detect player switch / save reload!
                if (g_lastSelfA != 0 && (self.a != g_lastSelfA || self.b != g_lastSelfB)) {
                    resetTrackingAndRestream("player entity changed");
                }
                g_lastSelfA = self.a;
                g_lastSelfB = self.b;

                if (!g_catalogInit) initModestCatalog();
                if (g_engineState > 0) {
                    if (!g_allStreamed && (now - lastStreamPump >= 500)) {
                        lastStreamPump = now;
                        pumpStreaming();
                    }
                    if (g_allStreamed && (now - g_lastResCheck >= 2000)) {
                        g_lastResCheck = now;
                        verifyStreamingAlive();
                    }

                    if (now - g_lastCtxUpdate >= 500) {
                        g_lastCtxUpdate = now;
                        bool indoor = false; Vec3 pos{}; int hour = 12;
                        g_currentCtx = detectContext(self, indoor, pos, hour);
                        g_currentIndoor = indoor;
                        if (g_currentCtx != g_lastLoggedCtx || g_currentIndoor != g_lastLoggedIndoor) {
                            g_lastLoggedCtx = g_currentCtx;
                            g_lastLoggedIndoor = g_currentIndoor;
                            modLog("Context -> %s (indoor=%d, hr=%d, pos=%.0f,%.0f)",
                                   contextName(g_currentCtx), indoor ? 1 : 0, hour, pos.x, pos.y);
                        }
                    }

                    uint64_t selfObj = guardedResolve(self.a, self.b);
                    if (selfObj && (now - lastScan >= 100)) {
                        lastScan = now;
                        guardPlayerModesty(self, selfObj, now);
                        scanWorldPedPool(selfObj, now);
                        qCursor = 0;
                    }

                    if (qCursor < g_pending.size()) {
                        PoolSnapshot snap{};
                        if (guardedReadPoolHeader(&snap)) {
                            while (qCursor < g_pending.size() && !g_faulted) {
                                const PoolSlot slot = g_pending[qCursor++];
                                if (processOnePoolPed(snap, slot, now)) break;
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
