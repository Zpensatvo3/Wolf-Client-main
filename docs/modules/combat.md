# Combat modülleri

Bu sayfa ortak Combat modüllerinin canlı davranışını özetler. Ayrıntılı alt belgeler:
[Aim Assist V2 & Click Aim Assist](aim-assist.md), [Anchor Macro & Safe Anchor](anchor-and-safe-anchor.md),
[Crystal Aura](crystal-aura.md), [Shield Breaker](shield-breaker.md).

## Anti Bot

- Yeni kullanımda varsayılan açıktır (`false` kaydedilmişse korunur).
- İlk 40 tick bekler; ardından 40 tick boyunca tab listesinde kayıtsız kalan oyuncuyu ortak hedef ve görsel filtresinden çıkarır.
- Görünmezlik, isim veya hareketsizlik tek başına kanıt sayılmaz; tab listesi güvenilmezse eleme yapılmaz, dünya/sunucu değişiminde geçmiş temizlenir.

## Triggerbot

- Hedef/silah/kritik kontrolleri, rastgele cooldown/reaction, güncel ray sorgusu ve vanilla saldırı `WorldBridge` Java özelliği 4'tedir.
- Arkadaş/Anti Bot filtreleri ve Mace Swap hazırlığı ortak native servislere, Shield Breaker balta hazırlığı ise aynı Java köprüsüne bağlanır.
- `On Click Only` fiziksel sol tuşu GLFW ile okur; `Swing Hand` varsayılan açıktır; `Click Simulation` (varsayılan kapalı) saldırı sonrası oyunun mouse callback'ine senkron basma/bırakma yollar.
- Menü, odak, oturum, manuel slot veya ayar değişimi döngüyü iptal eder; Windows `SendInput` kullanılmaz.

## Jump Reset

- Hasar/zemin kontrolleri, şans/gecikme, `Living Attacks Only` onayı ve jump binding sahipliği `WorldBridge` Java özelliği 5'tedir.
- Tuşlar GLFW ile okunur; basma/bırakma vanilla `KeyBinding` üzerinden yapılır. Eski `System Space` kayıtları Windows girdisi üretmeden `Game Space` olarak çalışır.

## Auto Totem

- `WorldBridge` Java özelliği 7 üzerinde [Argon AutoInventoryTotem](../reference/argon-behavior.md) akışını uygular.
- `Blatant` ilk uygun ana envanter totemini, `Random` rastgele uygun totemi seçer.
- Önce offhand doldurulur; `Hotbar` açıksa seçili slot boşken veya `Force Totem` etkinken hotbar slotu da doldurulur. `Auto Switch` totem slotuna geçer; `Auto Open` açtığı envanteri `Stay Open For` süresi dolunca kapatır.

## Hit Crystal

- Fiziksel sağ tuş basılıyken bakılan obsidyen/bedrock üzerine kristal yerleştirip kırar; mevcut kristal hedefinden de başlayabilir.
- Kararlar, slot sahipliği (`Auto Switch`, `Restore Slot`), gecikmeler ve etkileşimler tamamen `WorldBridge` Java özelliği 3'tedir.

## Vape Aim Assist

- Simple ve Adaptive motorlarıyla **Combat** kategorisinde yer alır; mevcut `vape_aim_assist` config kimliği korunur.
