<p align="center">
  <img src="assets/cover.jpg" alt="Islamic GTA Cover" width="380" />
</p>

# Islamic GTA (Modest Leonida) for GTA VI PC

A lightweight, zero-stutter, open-source native C++ (`.asi`) mod for **GTA VI PC** (`1.0.2.1`) that automatically dresses revealing NPCs (bikinis, swimsuits, bras, lingerie, underwear, short skirts/shorts, beach mesh wraps, tank tops, and shirtless peds — both women and men) in full-length, gender-matched retail clothing **at full spawn range (`150–300m`)** — so beaches, clubs, and streets stay modest from the very start!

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

- **Full-World Spawn-Range Coverage (`150–300m`):** Scans the live `CPedPool` directly rather than a 30m nearby radius, dressing NPCs as soon as they spawn into the world — before you walk near them.
- **Strict Gender Matching (Zero Mesh Clipping):**
  - **Women (`48` varied outfits):** 8 full-length closed retail sweatshirts & pullover hoodies + 6 high-waist joggers, track pants, and loose jeans (zero cropped-waist gaps).
  - **Men (`30` varied outfits):** 6 long-sleeve retail linen/Cuban shirts & sweatshirts + 5 full-length chinos, linen pants, jeans, and joggers.
- **Lucia Executive Bank-Employee Outfit & Shower Protection:** Monitors Lucia & Jason every `100ms` (plus story companions every `2.5s`) — in any revealing scene (shower, safehouse, swimsuit, tank/crop top, shorts, skirt, or cutscene), Lucia is automatically dressed in a classy formal **Bank-Employee outfit** (*White Long-Sleeve Satin Blouse + Black Single-Breasted Blazer + Black Wide Creased Suit Pants*) and Jason in neat long-sleeve modest attire, without breaking shower controls or overwriting normal modest wardrobe outfits!
- **Automatic Beach Cover-Up Cleanup:** Cleanly removes leftover bikinis, swimwear, shorts, skirts, and beach mesh wraps (`wraps`) under the new modest outfit.
- **Zero-Stutter Performance:**
  - 48-slot heap `Regions` cache eliminates `VirtualQuery` syscall stalls.
  - Budget-paced (`1` ped per `16ms` tick, ~60 peds/sec) for smooth frame times.
  - Pre-streams the shared clothing catalog once on load (~30–50 MB VRAM) and stops background requests permanently once resident.
- **Safe & Transparent:**
  - 100% open-source C++, zero network/telemetry imports (imports only `ViceHook.dll`, `KERNEL32.dll`, and `USER32.dll`).
  - Never modifies game files (`.exe` / `.rpf`) and leaves normal modest player outfits untouched.
  - Works on **VODKA**, **Larp / LarpCity**, and **VIctory** (via **VISE** or **ViceHook**).

---

## Installation

> Close the game completely before installing.

### Option 1 — Using **VISE** (e.g., VODKA + VISE)
1. Download `IslamicGTA.asi` (or extract `Islamic-GTA-v1.0.0.zip`) from [Releases](../../releases).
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
- **Log file:** Creates `IslamicGTA.log` next to `IslamicGTA.asi` showing engine verification, asset residency, and dressed ped counts.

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

## نبذة بالعربي

مود **Islamic GTA** (سَتْر) هو مود **C++ أصلي (`.asi`)** مفتوح المصدر وخفيف بدون تقطيع للعبة **GTA VI PC** (`1.0.2.1`):
- يلبّس الشخصيات (الرجال والنساء) على الشواطئ والنوادي والشوارع ملابس ساترة طويلة ومتنوعة (**78 تنسيق مختلف**: 48 للنساء + 30 للرجال) **من مسافة الرسبون الكاملة (`150–300 متر`)** قبل ما تقرب منهم، وفي أي مشهد أو شاور تكون فيه **لوسيا** غير محتشمة يلبّسها **طقم موظفة بنك رسمي أنيق ومحتشم** (بلوزة بيضاء كم طويل + بليزر أسود رسمي + بنطلون بدلة أسود) ويبقي جيسون محتشماً بدون تخريب أزرار الاستحمام.
- **التركيب:** حط `IslamicGTA.asi` في مجلد `plugins\` (لو عندك VISE) أو `mods\` (لو عندك ViceHook فقط).
- **التحكم:** يشتغل تلقائياً أول ما تدخل العالم، وزر **`F3`** يشغّله أو يطفيه بأي وقت.
