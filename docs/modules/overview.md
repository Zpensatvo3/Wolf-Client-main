# Modül kataloğu ve config sözleşmesi

OneStep kataloğu toplam **59 modül** içerir. Tam kayıt listesi ve kararlı kimlik (`stable_id`) otoritesi `src/modules/module_catalog.cpp` ile `src/modules/settings_manifest.json` dosyalarıdır.

## Modül rehberleri

- [Combat modülleri](combat.md) — Anti Bot, Triggerbot, Jump Reset, Vape Aim Assist, Auto Totem, Hit Crystal
- [Aim Assist V2 ve Click Aim Assist](aim-assist.md) — V2 interpolasyon modeli ve birleştirilmiş Legit/Blatant Click Aim Assist
- [Anchor Macro ve Safe Anchor](anchor-and-safe-anchor.md) — Normal/Legit Java denetleyicisi ve native Safe Anchor koruma akışı
- [Crystal Aura](crystal-aura.md) — Java özellik 8 yeniden tasarımı, hasar tahmini ve sunucu teyit akışı
- [Shield Breaker](shield-breaker.md) — Java özellik 9 ve Triggerbot slot koordinasyonu
- [Movement, Player ve World yardımcıları](movement-and-utility.md) — Inv Walk, No Jump Delay, Fast Stop, Strafe, Macro, Inventory Profile, Hotbar Optimizer, Freecam, Pot Refill, Auto Tool, Fast Place, Fast Exp, Mouse Tweaks, Bridge Assist, Pearl Macro
- [Visuals, HUD ve Kozmetikler](visuals-and-cosmetics.md) — ESP, Chams, Target HUD, Radar, Spotify HUD, Sky, View Model, NameProtect, Cape/Wings/China Hat, ArrayList

## Ayarlar ve config sözleşmesi

- `src/modules/core/setting_schema.hpp` bool, tamsayı, ondalıklı sayı, aralık, renk, metin listesi ve enum alanlarını tanımlar; `src/ui/settings_renderer.hpp` bunları ortak kontrollerle çizer.
- Combat, utility ve visual ayarları kilitli snapshot depoları kullanır; HUD ve ArrayList tercihleri render katmanındadır.
- `Friends Manager`, `Click GUI`, `Self Destruct`, `Full Bright`, `No Jump Delay` ve `Fast Stop` modüle özel config alanı taşımaz.
- Public config kökü `modules` dizisidir (`id`, `enabled`, `keybind`, `settings`). Sınırlar: **96 KB**, en fazla **128 modül**, JSON derinliği **32**.
- Config profilleri, arkadaş listesi ve kullanıcı onaylı keybind'ler tek `%LOCALAPPDATA%/onestep/profile.json` dosyasında ayrı bölümler halinde saklanır; config bölümü keybind içermez.
- Arayüz yerleşimi için [GrimUI ve Keybinds](../architecture/grim-ui.md), Java I/O sınırları için [Hibrit Java Köprüleri](../architecture/hybrid-bridges.md) belgelerine bak.
