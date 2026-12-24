# Shield Breaker

Stable ID `shield_breaker`. Güncel tasarım, Java WorldBridge özelliği 9 üzerinden balta hazırlığı ve slot geri dönüşüdür. C++ tarafı UI/config, etkinlik, nesil kontrolü ve köprü çağrılarını yönetir.

## Ayarlar

| Ayar | Varsayılan | Aralık / davranış |
| --- | --- | --- |
| Preferred Axe Slot | 1 | Hotbar 1–9; elde balta varsa mevcut slot, ardından tercih edilen slot, sonra diğer slotlar aranır. |
| Switch Back | Açık | Saldırı sonrasında sahip olunan başlangıç slotuna dönülür. |
| Return Delay | 50 ms | 0–250 ms, Switch Back açıkken görünür. |

Kaynak şema `src/modules/combat/settings/shield_breaker_settings.hpp`. Önceki sürümdeki Switch Delay, Hit Delay, Stun, Click Simulation ve Hold Axe alanları güncel ayar panelinde bulunmaz.

## Yürütme

- Manuel saldırı öncesinde bakılan geçerli kalkanlı oyuncu için balta hazırlanır. Java manuel hazırlık ek bir saldırı çağrısı üretmez; doğal saldırı işlemi Minecraft'ta yürür.
- Triggerbot etkin olduğunda aynı Java denetleyicisi üzerinden hazırlık, hedef/slot doğrulaması ve sahiplik bitirme işlemleri yürür.
- Oyuncu/dünya/envanter değişimi veya manuel slot değişimi önceki hazırlığın sahipliğini geçersiz kılar.
- Switch Back açıkken tick ve Return Delay koşullarıyla geri dönüş yapılır; bekleyen geri dönüş işlemi WorldBridge tarafından takip edilir.
- Başarısız veya iptal edilmiş Triggerbot hazırlığı rollback yolunu kullanır.

`WorldBridge.tickShield(active,generation,preferred,returnDelay,switchBack)` güncel bağıntıdır. Ayrıntılı kaynak `src/bridge/WorldBridge.java`, `src/modules/combat/shield_breaker.cpp` ve `src/services/game/world_bridge.cpp` içindedir.

## Doğrulama

```sh
python scripts/Test-ShieldBreaker.py
python scripts/Test-TriggerLifecycle.py
python scripts/Test-TriggerTiming.py
python scripts/Test-HybridBridge.py
```

Manuel ve Triggerbot saldırısı, kalkan yönü, balta bulunmaması, slot geri dönüşü, dünya/odak değişimi ve gerçek oyun tick davranışı canlı kabulde ayrıca incelenir.

18 Kasım'daki ilk Java geçişi [tarihsel köprü arşivinde](../architecture/hybrid-bridge-groups.md#shield-breaker-java-denetleyicisi) ve [derleme tesliminde](../architecture/build-and-cache.md#18-kasım-2026-teslimi-ve-gerçek-ölçüm) kayıtlıdır.
