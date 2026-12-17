# Hibrit Java köprü mimarisi

OneStep, Minecraft Fabric üzerinde performans ve kararlılık için **C++20** ile **gömülü Java 17 bytecode köprülerini** birlikte kullanır. UI, config, fiziksel girdi okuma, izin/odak sınırları ve yaşam döngüsü C++ tarafında kalırken; oyun thread'inde senkronize çalışması gereken etkileşimler Java köprülerinde yürütülür.

## Altı ana oyun köprüsü

| Köprü (`src/bridge/`) | Sorumluluk | Kapsam |
| --- | --- | --- |
| `GameBridge.java` | Hareket/oturum ve temel oyun durumu | Yalnız 1.21.11 (`native_fallback` diğerlerinde) |
| `ClientBridge.java` | Inv Walk giriş/paket sıralaması ve client I/O | Yalnız 1.21.11 |
| `InventoryBridge.java` | Auto Armor, Chest Stealer, Elytra Swapper, Pot Refill, Mouse Tweaks | Yalnız 1.21.11 |
| `ItemBridge.java` | Auto Tool ve Fast Exp eşya/hotbar işlemleri | Yalnız 1.21.11 |
| `UtilityBridge.java` | Fast Place, Sprint ve Full Bright yardımcıları | Yalnız 1.21.11 |
| `WorldBridge.java` | Bridge Assist (1), Pearl Macro (2), Hit Crystal (3), Triggerbot (4), Jump Reset (5), Anchor Macro (6), Auto Totem (7), Crystal Aura (8), Shield Breaker (9) | Özellik 1–2: yalnız 1.21.11; Özellik 3–9: tüm 7 hedef |

## Bytecode dönüştürücüleri (JVMTI / ASM)

- `AnchorTransformer.java`: Client tick ve eşya kullanımı HEAD kancaları (Anchor Macro Legit, Auto Totem). Tüm 7 hedefi destekler.
- `NameProtectTransformer.java`: Vanilla `Font` çizim/ölçüm giriş noktaları. Tüm 7 hedefi destekler.
- `SkyTransformer.java`: `FogRenderer` sis rengi entegrasyonu (`1.21.11` ve `26.1.x`).
- `ViewModelTransformer.java`: `ItemInHandRenderer` el transform kancası. Tüm 7 hedefi destekler.

## Sözleşme ve doğrulama

- `scripts/Check-GameBridgeContracts.py` altı köprüdeki **78 JNI/Java sözleşmesini** derlenmiş `.class` dosyalarına karşı doğrular.
- Grup bazlı ayrıntılı geçiş kuralları ve köprü onarım kaydı için [Hibrit Köprü Grupları ve Onarım Kaydı](hybrid-bridge-groups.md) belgesine bak.
