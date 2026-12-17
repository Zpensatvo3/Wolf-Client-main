# OneStep Dokümantasyon Merkezi

Tüm teknik belgeler konuya göre klasörlere ayrılmıştır:

## Mimari ve Arayüz (`docs/architecture/`)

- [GrimUI, HUD ve Keybinds](architecture/grim-ui.md) — Menü düzeni, temalar, HUD editörü ve keybind uyumluluğu
- [Derleme Performansı ve Önbellek](architecture/build-and-cache.md) — MSBuild, `sccache`, GitHub Actions süreleri
- [Hibrit Java Köprü Mimarisi](architecture/hybrid-bridges.md) — 6 Java köprüsü ve 4 bytecode transformer özeti
- [Hibrit Köprü Grupları ve Onarım Kaydı](architecture/hybrid-bridge-groups.md) — Grup bazlı I/O sözleşmeleri ve köprü onarım notları

## Minecraft Sürümleri (`docs/targets/`)

- [Desteklenen Sürümler ve Derleme Hedefleri](targets/supported-versions.md) — 7 Fabric hedefi, DLL yolları ve stabilite matrisi
- [Minecraft 26.1.x Port ve SDK Denetimi](targets/minecraft-26-port.md) — Java 25, Mojang resmi isimleri ve 740 statik JNI kontrolü

## Modüller (`docs/modules/`)

- [Modül Kataloğu ve Config Sözleşmesi](modules/overview.md) — 59 modül, ayar şeması ve config/keybind sınırları
- [Combat Modülleri](modules/combat.md) — Anti Bot, Triggerbot, Jump Reset, Auto Totem, Hit Crystal, Aim Assist
- [Aim Assist ve Click Aim Assist](modules/aim-assist.md) — V2 interpolasyon farkları ve birleştirilmiş Click Aim Assist
- [Anchor Macro ve Safe Anchor](modules/anchor-and-safe-anchor.md) — Normal/Legit Java akışı ve native Safe Anchor
- [Crystal Aura](modules/crystal-aura.md) — Java özellik 8 yeniden tasarımı ve hasar tahmini
- [Shield Breaker](modules/shield-breaker.md) — Java özellik 9 ve Triggerbot koordinasyonu
- [Movement, Player ve World Yardımcıları](modules/movement-and-utility.md) — Strafe, Macro, Inventory Profile, Hotbar Optimizer, Freecam, Inv Walk, Fast Stop ve Pot Refill
- [Görseller, HUD ve Kozmetikler](modules/visuals-and-cosmetics.md) — ESP, Chams, Target HUD, Radar, Spotify HUD, Sky, View Model, NameProtect

## Referans ve Denetimler (`docs/reference/`, `docs/audits/`)

- [Argon Davranış Referansı](reference/argon-behavior.md)
- [21 Kasım 2026 — Arayüz ve Tutarlılık Düzeltmeleri](audits/2026-11-21-ui-and-consistency-fixes.md)
- [18 Kasım 2026 — Client Yeniden İnceleme](audits/2026-11-18-client-recheck.md)
- [17 Kasım 2026 — Tutarlılık Denetimi](audits/2026-11-17-consistency-audit.md)
- [17 Kasım 2026 — Performans Denetimi](audits/2026-11-17-performance-audit.md)
- [17 Kasım 2026 — Uygulama Devir Notları](audits/2026-11-17-implementation-handoff.md)
