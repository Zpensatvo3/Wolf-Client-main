# Aim Assist ve Click Aim Assist

Güncel katalogda iki ayrı modül vardır. Aim Assist menüde **Aim Assist**, configte `vape_aim_assist` kimliğini kullanır. Önceki normal Aim Assist V2 (`aim_assist`) kaldırılmıştır. Kaynak `src/modules/vape/vape_module.cpp` içindeki Simple ve Adaptive motorlarıdır.

- Simple, küçük zaman adımlarıyla açı değişimini hesaplar.
- Adaptive, kare zamanı ve hedefe göre düzeltmeyi hesaplar.
- Mevcut ve önceki kamera açısının birlikte güncellenmesi görsel interpolasyonda düzeltmenin tutarlı görünmesini sağlar.
- Hedef seçimi, aktivasyon ve dikey kontrol ayarları motor tercihlerine göre gösterilir. Menü, odak, geçersiz hedef ve manuel hareket kontrolleri uygulamanın yaşam döngüsündedir.

## Click Aim Assist

`click_aim_assist` kimliği Legit ve Blatant profillerini tek modülde sunar. Varsayılan Legit'tir. Her modun strength, FOV, menzil ve aim-point değerleri ayrı saklanır; mod değişimi diğer profilin ayarlarını silmez. Legit gücü 0–100, Blatant gücü 0.05–1 aralığındadır.

Legit render/client-thread motorunu, Blatant worker motorunu kullanır. Mod değişimi ve ayarlara erişim kilit/revision mekanizmasıyla yönetilir.

Eski `legit_click_aim_assist` ve `blatant_click_aim_assist` cfg kayıtları tek modüle birleştirilir; yeni canonical kayıt varsa seçim önceliği ondadır. İki eski profilin ayarları ayrı korunur.

## Geliştirici doğrulaması

`scripts/Test-AimAssistSources.py` ve offline davranış kontrolleri kaynak sözleşmelerini inceler. Gerçek oyunda sabit ve hareketli hedef, hedef değişimi, +/-180 yaw, fiziksel mouse hareketi, modlar arası geçiş, ESC ve odak kaybı ayrıca doğrulanır.

[Combat rehberi](combat.md)
