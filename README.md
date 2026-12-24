# OneStep

Minecraft Fabric için Windows x64 üzerinde çalışan C++20 istemci. GrimUI (Dear ImGui/OpenGL), HUD editörü, OneStep Cloud ve 51 kayıtlı modül içerir. Ana geliştirme hedefi `1.21.11`'dir. Yedi tam Fabric sürümü için ayrı DLL derlenebilir: `1.21.1`, `1.21.4`, `1.21.8`, `1.21.11`, `26.1`, `26.1.1`, `26.1.2`.

[Dokümantasyon merkezi](docs/README.md) · [Modül kataloğu](docs/modules/overview.md) · [Yol haritası](ROADMAP.md)

## Kaynak ve derleme

```sh
git clone https://github.com/Zpensatvo3/Wolf-Client-main.git
cd Wolf-Client-main
```

Gereksinimler: Windows x64, Visual Studio C++ Build Tools/MSBuild, Windows SDK, PowerShell, Python 3.9+ ve JDK 17+. 26.1.x oyun ortamı Java 25 gerektirir.

Etkileşimli hedef seçimi için `Build.cmd` veya aşağıdaki PowerShell komutları kullanılabilir:

```powershell
./scripts/Build-Dev.ps1
./scripts/Build-Release.ps1 -MinecraftVersion 1.21.11 -SkipSign
./scripts/Build-Release.ps1 -AllMinecraftVersions -SkipSign
./Build-Test.ps1 -MinecraftVersion 1.21.11
```

- Solution: `OneStep.slnx`, proje: `OneStep.vcxproj`.
- Çıktı: 1.21.1 için `build/Onestep.dll`; diğer hedefler için `build/minecraft/<sürüm>/Onestep.dll`.
- Sürüm eşleşmesi tam olmalıdır. Yeni gömülü Java sınıflarının kullanılabilmesi için yeni oyun oturumu gerekir.
- [Hedefler ve doğrulama sınırları](docs/targets/supported-versions.md) · [Derleme ve önbellek](docs/architecture/build-and-cache.md)

## GrimUI

- Varsayılan menü tuşu **Insert**. Modül kartına sol tıklama etkinliği değiştirir, sağ tıklama ayarları açar.
- Modules, Configs, Keybinds, Hud ve Friends sayfaları bulunur. Modül araması kategori bağımsızdır.
- Profil menüsünden **Themes** açılır. Accent, Text, Icon, Background ve Secondary Background renkleri canlı değiştirilebilir.
- HUD editörü Watermark, ArrayList, FPS/BPS ve Coordinates öğelerini konumlandırır.

[Arayüz, tema ve giriş rehberi](docs/architecture/grim-ui.md)

## OneStep Cloud

Configler, arkadaş listesi ve tuş atamaları özel hesapta tutulur. Toplulukta yayımlanan profiller veya kodla paylaşılan profiller ayrıca içe aktarılabilir. Bir profilin içe aktarılması onu otomatik olarak uygulamaz. Kurtarma kodu ve arayüz tercihleri oturum süresince bellekte tutulur.

[Bulut hesabı, paylaşım ve kullanım](cloud/README.md)

## Geliştirici kontrolleri

```sh
python scripts/Test-Infrastructure.py
python -m unittest discover -s tests -p 'test_repository_hygiene.py' -v
python -m unittest discover -s tests -p 'test_build_cache.py' -v
python scripts/Test-Offline.py --minecraft-version 1.21.11 --jobs 2
python scripts/Test-GrimUI.py
python scripts/Test-HybridBridge.py
git diff --check
```

Güncel çalışma ağacında Auto Pre Hit katalogda kayıtlıdır; ayar manifesti ve eski katalog test tabanı henüz bu 51. kimliği içermiyor. Ayrıntı [modül kataloğu](docs/modules/overview.md) belgesindedir. Derleme ve çevrimdışı kontroller, gerçek oyun kabulünden ayrı değerlendirilir.

## Kaynak düzeni

| Dizin | Sorumluluk |
| --- | --- |
| `src/app/` | Başlangıç, kapanış ve modül döngüsü |
| `src/modules/` | Modül kataloğu, stable ID ve ayar şemaları |
| `src/platform/`, `src/sdk/minecraft/` | Sürüm adaptörleri ve JNI/JVMTI |
| `src/services/`, `src/bridge/` | Oyun ve giriş servisleri, Java köprüleri |
| `src/gui/`, `src/ui/` | Render altyapısı, GrimUI, HUD ve sayfalar |
| `src/configs/`, `cloud/` | Config ve özel bulut senkronizasyonu |
| `scripts/`, `tests/` | Derleme, sözleşme ve davranış kontrolleri |
| `docs/` | Teknik belgeler ve tarihli denetim kayıtları |

CI çıktıları: [GitHub Actions](https://github.com/Zpensatvo3/Wolf-Client-main/actions).
