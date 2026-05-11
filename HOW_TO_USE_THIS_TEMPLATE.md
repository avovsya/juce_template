# How to Use This Template

Step-by-step guide for bootstrapping a new JUCE 8.x audio plugin or app from this template.

---

## Quick Start

```bash
# 1. Copy the template
cp -r ~/src/juce_template ~/src/MyPlugin
cd ~/src/MyPlugin

# 2. Set up JUCE (see options below)

# 3. Build
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug
cmake --build . --parallel $(sysctl -n hw.ncpu)
```

---

## 1. Set Up JUCE

The template ships with a local JUCE copy at `./JUCE/` that is **gitignored** (too large to commit). Pick one option:

### Option A — Symlink (fastest, local development only)
```bash
# Point to an existing JUCE checkout on your machine
ln -s /path/to/your/JUCE ./JUCE
# e.g. ln -s ~/src/Morph/JUCE ./JUCE
```

### Option B — Git Submodule (recommended for new repos)
```bash
git submodule add https://github.com/juce-framework/JUCE.git JUCE
git submodule update --init --depth 1
```
Cloning takes ~2 min on the first run (shallow fetch ~80 MB). After that: `git submodule update --init`.

### Option C — Copy from another JUCE project
```bash
cp -r /path/to/other/JUCE ./JUCE
rm JUCE/.git   # remove the submodule pointer so git doesn't get confused
```

---

## 2. Rename the Project

Replace `JuceTemplate` / `jucetemplate` with your app name everywhere:

```bash
# 1. Rename the directory
mv ~/src/juce_template ~/src/MyPlugin
cd ~/src/MyPlugin

# 2. In CMakeLists.txt, change:
#    project(JuceTemplate ...)       → project(MyPlugin ...)
#    juce_add_plugin(JuceTemplate …) → juce_add_plugin(MyPlugin …)
#    PRODUCT_NAME "JuceTemplate"     → PRODUCT_NAME "My Plugin"
#    BUNDLE_ID com.freefallstudio.jucetemplate → com.yourcompany.myplugin

# 3. In Source files, search-replace:
#    "JuceTemplate" → "MyPlugin" (class names in PluginProcessor/Editor)
#    "jucetemplate" → "myplugin" (lowercase references)
```

---

## 3. Apple Developer Configuration (iOS / macOS distribution)

### Team ID
Your Team ID links code signing to your Apple Developer account.

**Where to find it:**
1. Open **Xcode → Settings → Accounts**
2. Select your Apple ID → click your team name
3. Team ID is shown at the bottom (10-character alphanumeric, e.g. `459NG4GM5R`)

**As a solo developer:** Use your Personal Team ID — it's free for device testing but requires a paid membership ($99/year) for App Store distribution.

Set it in `CMakeLists.txt`:
```cmake
set(DEVELOPMENT_TEAM_ID "YOUR10CHARID" CACHE STRING "Apple Developer Team ID")
```

Or pass it at configure time:
```bash
cmake .. -DDEVELOPMENT_TEAM_ID=YOUR10CHARID
```

### Bundle ID
A reverse-DNS string that uniquely identifies your app across Apple's ecosystem.

**Format:** `com.yourcompany.yourappname`  
**Rules:** lowercase, no spaces, dots as separators  
**Examples:** `com.freefallstudio.morph`, `io.github.yourusername.myplugin`

**As a solo developer:** Use your domain reversed (`com.freefallstudio.*`) or GitHub-style (`io.github.username.*`). You don't need a registered company — just pick something unique.

Register it in **Apple Developer Portal** (developer.apple.com → Identifiers) if you plan to use App Groups, iCloud, or distribute on the App Store.

Set it in `CMakeLists.txt`:
```cmake
BUNDLE_ID com.yourcompany.yourplugin
```

---

## 4. JUCE Plugin Codes

Two 4-character codes identify your plugin in DAWs:

| Code | What it is | Example |
|------|-----------|---------|
| `PLUGIN_MANUFACTURER_CODE` | Your company (4 ASCII chars, at least one uppercase) | `FFST` (Freefall Studio) |
| `PLUGIN_CODE` | This specific plugin (4 ASCII chars) | `Morp` (Morph) |

**How to choose:**
- Manufacturer code: abbreviation of your name/company. Must be unique to avoid conflicts with other plugins in the same DAW.
- Plugin code: abbreviation of your plugin name. Must be unique per manufacturer.
- Register VST3 manufacturer codes at: https://www.steinberg.net/developers/ (free)
- Apple AU codes: no formal registry, but collisions cause silent failures — pick something distinctive.

**Reserved codes:** All-lowercase 4-char codes (`abcd`) are reserved by Apple/Steinberg. Use at least one uppercase letter.

Set them in `CMakeLists.txt`:
```cmake
PLUGIN_MANUFACTURER_CODE FFST
PLUGIN_CODE              Morp
```

---

## 5. Company Name

Used in DAW menus and plugin metadata. For Apple signing, it's the name on your certificate.

**As a solo developer:**
- DAW display: use your studio name (`Freefall Studio`) or your own name
- Apple certificate: use your legal name (`Artem Vovsia`) — this is what appears on your Apple Developer account

Set in `CMakeLists.txt`:
```cmake
COMPANY_NAME "Freefall Studio"
```

---

## 6. Build for macOS

```bash
# Debug
./Scripts/build.sh

# Release
./Scripts/build_release.sh

# Deploy VST3 to ~/Library/Audio/Plug-Ins/VST3/ and app to /Applications/
./Scripts/deploy.sh
```

Artifacts: `build/JuceTemplate_artefacts/Debug/` (or `Release/`)

---

## 7. Build for iOS

```bash
# Generate Xcode project
./Scripts/build_ios.sh

# Open in Xcode
open build_ios/JuceTemplate.xcodeproj
```

Then in Xcode:
1. Select the `JuceTemplate_Standalone` or `JuceTemplate_AUv3` scheme
2. Set your signing team under **Signing & Capabilities**
3. Connect a device or use the simulator

**First-time iOS setup checklist:**
- [ ] Set `DEVELOPMENT_TEAM_ID` in CMakeLists.txt (or pass via cmake flag)
- [ ] Set `BUNDLE_ID` to something registered with your Team ID
- [ ] Ensure your device is added to your provisioning profile
- [ ] For AUv3: host it in AUM, GarageBand, or Logic to test

---

## 8. Versioning

Version is in `CMakeLists.txt`:
```cmake
set(JUCETEMPLATE_VERSION_MAJOR 0)
set(JUCETEMPLATE_VERSION_MINOR 1)
set(JUCETEMPLATE_VERSION_PATCH 0)
```

Build number auto-increments from `git rev-list --count HEAD` — every commit bumps it.

**When to bump:**
- `PATCH`: bug fixes, small tweaks
- `MINOR`: new features
- `MAJOR`: breaking changes to saved state / preset format

---

## 9. What to Replace with Your Own Code

| Template piece | Your replacement |
|---------------|-----------------|
| `ExampleSynth` (sine osc) | Your actual synthesis engine |
| `InitPreset.preset` | Your factory presets |
| `PluginEditor` (basic slider) | Your full UI |
| `StateManager` example properties (`masterVolume`, etc.) | Your app-specific state |
| `ParameterBehaviorRegistry` example entries | Your parameter metadata |

Keep the infrastructure as-is — it's the part that took the most work to get right.

---

## Further Reading

- `docs/ARCHITECTURE.md` — Threading model, state system, device hierarchy
- `docs/DEVELOPER_GUIDE.md` — Step-by-step guides for common tasks
- `docs/ANTI_PATTERNS.md` — What NOT to do (27 patterns from production bugs)
- `docs/WORKFLOWS.md` — Build commands, adding devices, adapting the template
- `CLAUDE.md` — AI assistant instructions (critical rules summary)
