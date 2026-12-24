# Hibrit Java köprü mimarisi

OneStep C++20 native modüllerini oyun thread'inde çalışan gömülü Java 17 bytecode köprüleriyle birleştirir. Native taraf UI, config, giriş/odak ve modül yaşam döngüsünü yönetir. Oyun çağrıları için köprüler hedefe özel JNI binding'leri kullanır.

## Altı ana oyun köprüsü

| Kaynak | Sorumluluk |
| --- | --- |
| `GameBridge.java` | Temel oyun durumu ve hareket snapshot'ları |
| `ClientBridge.java` | Client I/O, Inv Walk ve hareket/giriş sahipliği |
| `InventoryBridge.java` | Envanter ve hotbar yardımcıları |
| `ItemBridge.java` | Auto Tool ve Fast Exp |
| `UtilityBridge.java` | Fast Place, Sprint, Full Bright ve utility I/O |
| `WorldBridge.java` | Bridge Assist, Pearl Macro ve combat işlemleri; Strafe tick akışı ve Mace Swap/Auto Pre Hit koordinasyonu |

Temel 1.21.11 I/O yolları diğer hedeflerde modüle göre native fallback kullanır. WorldBridge'in Hit Crystal (3), Triggerbot (4), Jump Reset (5), Anchor Macro (6), Auto Totem (7), Crystal Aura (8), Shield Breaker (9) ve Strafe (10) özellikleri yedi sürüm profiline bağlanır. Pearl Macro ve Strafe ayrı yaşam döngüsü akışları kullanır. Tam hedef kapsamı [sürüm rehberinde](../targets/supported-versions.md) belirtilmiştir.

## Bytecode dönüştürücüleri (JVMTI / ASM)

- `AnchorEvents.java` / `AnchorTransformer.java`: client tick ve item-use event relay'i.
- `NameProtectBridge.java` / `NameProtectTransformer.java`: vanilla font çizimi ve ölçümünde takma ad filtresi.
- `OptimizerBridge.java` / `OptimizerTransformer.java`: görsel performans ve overlay tercihleri.
- `XrayBridge.java` / `XrayTransformer.java`: Xray render bağlantıları.

Bu dört dönüştürücü ve altı oyun köprüsü `assets.rc` ile DLL içine alınır. Sky ve ViewModel köprüleri mevcut kaynak ve resource paketinden kaldırılmıştır.

## Yaşam döngüsü ve derleme

- Oyun thread'inde yürütme, dünya/oyuncu/slot kimliği ve modül config nesli, işlem geçerliliğini sınırlar.
- Bridge kaynakları değiştiğinde ilgili Build betiği gömülü .class dosyalarını yeniler.
- `scripts/Check-GameBridgeContracts.py` derlenmiş Java sınıflarıyla native çağrı sözleşmelerini kontrol eder.
- `scripts/Test-HybridBridge.py` kaynak ve gömülü sınıf fixture'larını çalıştırır.

Geçiş ayrıntıları ve geçmiş hatalar [hibrit köprü grupları arşivinde](hybrid-bridge-groups.md), güncel modül ayrıntıları [modül rehberlerinde](../modules/overview.md) yer alır.
