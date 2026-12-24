# OneStep — Yol haritası

Ana odak GrimUI ve 1.21.11 kararlılığı, mevcut 51 modülün ayar ergonomisi, güvenilir config işlemleri ve sürdürülebilir hibrit mimaridir. Katalog ve doğrulama kapsamı için [modül rehberi](docs/modules/overview.md) esas alınır.

## Arayüz, HUD ve Cloud

- [x] Modules, Configs, Keybinds, Hud ve Friends sayfalarını ortak GrimUI kabuğunda toplamak.
- [x] Modül kartları, sağ tık ayar paneli ve tek renkli arama yüzeyi.
- [x] Themes paneli, beş renk kanalı, HEX/RGB, opaklık ve oturumluk paletler.
- [x] Watermark, ArrayList, FPS/BPS ve Coordinates için etkileşimli HUD editörü.
- [x] Özel bulut profilleri, kodla paylaşım ve topluluk profilleri.
- [ ] Tema, ölçek ve küçültülmüş pencere görünümünü gerçek oyun oturumlarında doğrulamak.

## Modüller

- [x] Aim Assist için Simple/Adaptive motorları; Click Aim Assist için birleşik Legit/Blatant ayarları.
- [x] Strafe'i client tick ve gerçek A/D binding'leri ile çalışan giriş tabanlı modele taşımak.
- [x] Shield Breaker'ı manuel ve Triggerbot saldırısına eşlik eden balta hazırlığına sadeleştirmek.
- [x] Auto Pre Hit modülünü kataloğa eklemek.
- [ ] Auto Pre Hit kimliğini ayar manifestine ve katalog test tabanına dahil etmek.
- [ ] Freecam ivmelenme/yavaşlama ve uzun oturum davranışını incelemek.

## Mimari, performans ve sürümler

- [x] Altı oyun köprüsü, ayrı görsel dönüştürücüler ve sürüme özel DLL hedefleri.
- [x] Hit Crystal, Triggerbot, Jump Reset, Anchor Macro, Auto Totem, Crystal Aura ve Shield Breaker için WorldBridge denetleyicileri.
- [x] Yerel artımlı derleme ve CI sccache düzeni.
- [ ] Güncel katalog ve ayar sözleşmesiyle tam offline/Java/C++ doğrulama paketini tamamlamak.
- [ ] 1.21.11 üzerinde gerçek oyun, dünya geçişleri, kapatma, FPS ve bellek için uzun oturum kabulü.
- [ ] Diğer altı tam Fabric hedefinin güncel Windows derleme ve oyun kabulünü tamamlamak.

Kasım ayındaki eski teslim, performans ve tasarım kayıtları [denetim arşivinde](docs/README.md#referans-ve-tarihsel-denetimler) bulunur. Kaldırılmış görsel/kozmetik modüller için eski geliştirme maddeleri geçmiş teslimlerin parçasıdır.
