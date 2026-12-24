<p align="center">
  <img src="assets/cover.jpg" alt="Islamic GTA Cover" width="380" />
</p>

# Islamic GTA (Modest Leonida) for GTA VI PC — `v1.2.0`

A lightweight, zero-stutter, open-source native C++ (`.asi`) mod for **GTA VI PC** (`1.0.2.1`) that automatically dresses revealing women (bikinis, swimsuits, bras, lingerie, underwear, short skirts/shorts, beach wraps, tank tops, open-front jackets/cardigans/hoodies, and revealing club/bar tops) in **varied, full-length, 100%-closed, location-aware retail outfits** at full spawn range (`150–300m`) — while leaving normal men's outfits untouched unless a man is completely naked!

---

## What's New in `v1.2.0` (vs `v1.0.0`)

- **Fixed uniform black blazer bug:** In `v1.0.0`, ambient women also matched `isStoryBody()`, forcing every woman into the same black blazer. Lucia is now detected precisely via `GET_ENTITY_MODEL` (`player_story000_00`).
- **Women-only modesty + naked-men-only guard:** Normal men's outfits (shorts, tank tops, swim trunks) are now left untouched. Men are only dressed if they are **completely naked** (base body layers present with zero outer clothing).
- **Fixed save-reload nudity glitch (Safe Equip-First):** Never removes revealing layers before confirming the replacement outfit is live on the ped. Automatically detects save reloads, player entity swaps, and pool drops to re-stream assets cleanly, plus adds a 3-try backoff to stop equip loops.
- **Zero see-through/missing arms & zero open fronts/crops:** Removed all open beach/Cuban shirts (which culled NPC arms), biker/bomber jackets, cardigans, zipped hoodies, off-shoulder `San Fierro` sweatshirt, and cropped `SHODI` hoodie. Replaced with **37 verified 100%-closed, full-length crewneck sweatshirts & pullover hoodies**.
- **Location-aware Women's wardrobes (4 contexts):**
  - **`BEACH`:** Light, coastal linen & pastel sweatshirts/hoodies + linen, drawstring & jogger pants.
  - **`CLUB` / Interiors:** Sleek dark & rich evening sweatshirts/hoodies + dark fitted jeans, black linen dress pants & satin cargos. Inside any club, bar, or interior (`interior != 0`), unverified shirts/tees/open hoodies (deep-V, cutout, bare-chest) are replaced automatically.
  - **`CITY`:** Everyday modest streetwear sweatshirts/hoodies + cuffed/straight/skinny jeans, joggers & zip cargos.
  - **`RURAL`:** Muted outdoor sweatshirts/hoodies + utility cargos & straight jeans.
- **Upgraded Lucia outfit:** Replaced the boxy 3-piece blazer/wide-pants suit with **fitted, clean 2-piece modest outfits** matched to her current location.

---

## Screenshots (Before & After)

| Vice Beach — Before | Vice Beach — After (`Islamic GTA`) |
|---|---|
| ![Beach Before](assets/beach-before.jpg) | ![Beach After](assets/beach-after.jpg) |

| Club — Before | Club — After (`Islamic GTA`) |
|---|---|
| ![Club Before](assets/club-before.jpg) | ![Club After](assets/club-after.jpg) |

| Lucia Shower Scene — After (`Islamic GTA`) |
|---|
| ![Lucia Shower After](assets/shower-after.jpg) |

---

## Features

- **Full-World Spawn-Range Coverage (`150–300m`):** Scans the live `CPedPool` directly, dressing revealing women as soon as they spawn into the world.
- **Safe Equip-First Engine:** Verifies live asset residency (`IsMetaPedAssetResident`) and equips modest clothing *before* stripping any leftover revealing layers — impossible to leave characters naked after a save reload.
- **Zero-Stutter Performance:**
  - 48-slot heap `Regions` cache eliminates `VirtualQuery` syscall stalls.
  - Budget-paced (`1` ped per `16ms` tick) for smooth frame times.
  - Pre-streams the shared catalog once on load and automatically re-streams if a save reload evicts assets.
- **Safe & Transparent:**
  - 100% open-source C++, zero network/telemetry imports (imports only `ViceHook.dll`, `KERNEL32.dll`, and `USER32.dll`).
  - Never modifies game files (`.exe` / `.rpf`).
  - Works on **VODKA**, **Larp / LarpCity**, and **VIctory** (via **VISE** or **ViceHook**).

---

## Installation

> Close the game completely before installing.

### Option 1 — Using **VISE** (e.g., VODKA + VISE)
1. Download `IslamicGTA.asi` (or extract `Islamic-GTA-v1.2.0.zip`) from [Releases](../../releases).
2. Copy `IslamicGTA.asi` into:
   ```text
   <GameOrRunnerFolder>\plugins\IslamicGTA.asi
   ```
3. Launch the game — **Islamic GTA** activates automatically.

### Option 2 — Using **ViceHook** (without VISE)
1. Copy `IslamicGTA.asi` into:
   ```text
   <GameOrRunnerFolder>\mods\IslamicGTA.asi
   ```
2. Launch the game — activates automatically.

---

## Controls & Verification

- **Auto-ON:** Starts automatically when entering the world.
- **`F3`:** Toggle **Islamic GTA** ON / OFF at any time in-game.
- **Log file:** Creates `IslamicGTA.log` next to `IslamicGTA.asi` showing engine verification, location context (`BEACH`/`CLUB`/`CITY`/`RURAL`), asset residency, and dressed ped counts.

---

## Building from Source

Requires Windows x64 and **Visual Studio 2022 Build Tools** (Desktop development with C++):

```cmd
build.cmd
```

Output: `build\IslamicGTA.asi` (statically linked `/MT`, zero external VC++ runtime DLLs required).

---

## Credits & License

- Released under the [MIT License](LICENSE).
- GTA VI `1.0.2.1` MetaPed structure offsets, `Regions` caching, and SEH guard design informed by the MIT-licensed [ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) research.

---

## نبذة بالعربي — الجديد في `v1.2.0`

مود **Islamic GTA** (سَتْر) هو مود **C++ أصلي (`.asi`)** مفتوح المصدر وخفيف بدون تقطيع للعبة **GTA VI PC** (`1.0.2.1`):
- **إلغاء اللبس الموحد:** تم إصلاح مشكلة لبس كل البنات لنفس البليزر الأسود؛ الآن لوسيا تنعرف بدقة، وكل بنت تاخذ طقم مختلف ومنوع حسب المكان (**4 بيئات:** الشاطئ `BEACH`، النادي/الداخل `CLUB`، المدينة `CITY`، الريف `RURAL`).
- **تستير البنات فقط + الرجل العريان كامل فقط:** ملابس الرجال العادية والشورتات والتيشيرتات ما عاد يلمسها المود إلا إذا كان الرجل عريان بالكامل.
- **إصلاح قلتش التعري بعد لود السيف (`Safe Equip-First`):** المود صار يتأكد من تحميل القطعة وتركيبها **قبل** إزالة أي طبقة كاشفة، ويعيد تحميل الملابس تلقائياً بعد لود السيف.
- **إزالة كل الملابس اللي تسبب اختفاء الذراعين أو الصدر/البطن الطالع:** تمت إزالة القمصان المفتوحة، الجاكيتات، الكارديقان، الهوديز بسحّاب، بلوزة `San Fierro` الكتف الطايح، وهودي `SHODI` القصير — واستبدالها بـ **37 بلوزة وهودي طويل مسكّر 100%**.
- **تطوير لبس لوسيا:** أطقم قطعتين مرتّبة ومحتشمة ومناسبة للمكان بدون بليزر وسيع.
- **التركيب:** حط `IslamicGTA.asi` في مجلد `plugins\` (مع VISE) أو `mods\` (مع ViceHook فقط).
- **التحكم:** يشتغل تلقائياً، وزر **`F3`** يشغّله أو يطفيه.
