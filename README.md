# OneStep

Minecraft Fabric için Windows x64 üzerinde çalışan **C++20** istemci. OpenGL/ImGui (**GrimUI**) arayüzü, **65 modül**, HUD editörü ve **7 tam Fabric sürümü** (`1.21.1`, `1.21.4`, `1.21.8`, `1.21.11`, `26.1`, `26.1.1`, `26.1.2`) için sürüme özel Java köprüleri içerir.

Ayrıntılı teknik belgeler için [Dokümantasyon Merkezi](docs/README.md) ve [Yol Haritası](ROADMAP.md) dosyalarına bak.

## Kaynakları alma

Geliştirmeler `main` dalında birleştirilir:

```sh
git clone https://github.com/Zpensatvo3/Wolf-Client-main.git
cd Wolf-Client-main
```

Mevcut kopyayı güncellemek için:

```sh
git switch main
git pull --ff-only origin main
```

ZIP ile güncellerken arşivi temiz bir klasöre aç; eski dosyaların üzerine yazmak kaldırılan modül/test kalıntılarını bırakabilir. Hazır DLL çıktıları [GitHub Actions](https://github.com/Zpensatvo3/Wolf-Client-main/actions) artifact'lerindedir.

## Derleme

Gereksinimler: Windows x64, Visual Studio C++ Build Tools / MSBuild, Windows SDK, PowerShell, Python 3.9+ ve JDK 17+ (`26.1.x` oyun ortamı Java 25 gerektirir).

Etkileşimli sürüm ve mod seçimi için kök dizindeki **`Build.cmd`** dosyasına çift tıklayabilirsin veya PowerShell'den doğrudan çalıştırabilirsin:

```powershell
./scripts/Build-Dev.ps1
./scripts/Build-Release.ps1 -MinecraftVersion 1.21.11 -SkipSign
./scripts/Build-Release.ps1 -AllMinecraftVersions -SkipSign
./Build-Test.ps1 -MinecraftVersion 1.21.11
```

- Solution / proje: `OneStep.slnx` / `OneStep.vcxproj`
- Çıktılar: `1.21.1` için `build/Onestep.dll`, diğer hedefler için `build/minecraft/<sürüm>/Onestep.dll`. Her DLL yalnız derlendiği tam sürümü kabul eder.
- Hızlı 1.21.11 CI: [Build Fabric 1.21.11 DLL](https://github.com/Zpensatvo3/Wolf-Client-main/actions/workflows/build-1.21.11.yml) · Tüm hedefler: [Build Onestep](https://github.com/Zpensatvo3/Wolf-Client-main/actions/workflows/build.yml)
- Ayrıntılı derleme, önbellek (`sccache`) ve sürüm stabilitesi: [Desteklenen Sürümler](docs/targets/supported-versions.md) · [Derleme ve Önbellek](docs/architecture/build-and-cache.md)

## Config ve keybind profilleri

- **Ortak yerel profil:** Config profilleri (`configs`), arkadaş listesi (`friends`) ve kullanıcı onaylı keybind profilleri (`keybinds`) tek `%LOCALAPPDATA%/onestep/profile.json` dosyasında saklanır (keybind onayı `.consent` dosyasında tutulur; config bölümleri keybind içermez).
- **ClickGUI varsayılan tuşu:** `Insert`.

## Doğrulama

```sh
python scripts/Test-Infrastructure.py
python -m unittest discover -s tests -p 'test_repository_hygiene.py' -v
python -m unittest discover -s tests -p 'test_build_cache.py' -v
python scripts/Test-Offline.py --jobs 2
python scripts/Test-GrimUI.py
python scripts/Test-HybridBridge.py
git diff --check
```

## Kaynak düzeni

| Dizin | Sorumluluk |
| --- | --- |
| `src/app/` | Başlangıç, kapanış ve modül döngüsü |
| `src/modules/` | 65 modül kataloğu, stable ID ve ayar şemaları |
| `src/platform/`, `src/sdk/minecraft/` | Sürüm adaptörleri ve JNI/JVMTI |
| `src/services/`, `src/bridge/` | Oyun/input servisleri ve Java köprüleri |
| `src/gui/`, `src/ui/` | Platform/render, GrimUI, HUD ve sayfalar |
| `docs/` | [Mimari](docs/architecture/grim-ui.md), [sürümler](docs/targets/supported-versions.md), [modüller](docs/modules/overview.md) ve [denetimler](docs/audits/2026-11-21-ui-and-consistency-fixes.md) |
