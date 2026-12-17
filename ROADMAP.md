# OneStep — Yol Haritası (Premium Kalite & Mevcut Özellik Odaklı)

> **Odak:** Yeni modül yığmak yerine eldeki 59 modülü arayüz, akıcılık, ayar ergonomisi, görsel tutarlılık ve `1.21.11` kararlılığı açısından üst seviye (premium) deneyime taşımak.

## 1. Arayüz, Ayar Ergonomisi ve Preset Deneyimi (GrimUI)

- [x] **Ortak Preset Sistemi:** `Aim Assist` (`Legit / Balanced / Snappy`) ve `Inventory Profile` (`PvP / Crystal / SMP`) modüllerindeki tek tık preset yapısını `Triggerbot`, `Strafe`, `Jump Reset`, `Crystal Aura`, `Anchor Macro` ve `Player ESP` için standartlaştırmak.
- [x] **Ayar Gruplama ve Sadeleştirme:** Uzun ayar listelerine sahip modülleri (`Triggerbot`, `Click Aim Assist`, `Player ESP`, `Target HUD`, `Crystal Aura`, `Anchor Macro`, `Strafe`) şema tabanlı bölüm başlıkları, hover ipuçları ve koşullu görünürlükle sadeleştirmek.
- [x] **Modül Bazlı Varsayılana Sıfırlama (Reset):** Her ayar çekmecesine görünür ayarları tek tıkla varsayılan değerlere döndüren `Reset Defaults` aksiyonu eklemek.
- [x] **HUD Editörü Hizalama Yardımcıları:** Sürükle-bırak sırasında ekran ortası / kenar / komşu hizalama kılavuz çizgileri, canlı `(X, Y)` etiketi, tek tık `Reset All` ve ortak `surface_style` cam yüzey dili.

## 2. Mevcut Modüllerin Kalite ve Akıcılık İyileştirmeleri

- [x] **Movement Uyumu (`Strafe`, `Fast Stop`, `Hotbar Optimizer`):** `Strafe` ve `Fast Stop` birlikte açıkken çift durdurma çakışmasını otomatik koordinasyonla önlemek; `Hotbar Optimizer` ayar ipuçlarını `1.21.11` için netleştirmek.
- [ ] **Freecam Akıcılığı:** Anlık hız başlangıcı yerine yumuşak kamera ivmelenme/yavaşlama (damping) ve aktifken sade koordinat/durum göstergesi eklemek.
- [x] **Inventory Profile Geliştirmesi:** Mevcut hotbar dizilimini tek tıkla profile kaydetme (`Capture Current Hotbar`) eklemek.
- [x] **Macro Kullanılabilirliği:** Makro satırlarına `CMD`/`MSG` rozeti ve aktif aksan vurgusu eklemek.
- [x] **Aim Assist & Click Aim Assist İnce Ayarı:** Hedef geçişinde 160 ms yumuşak geçiş sönümlemesi (target-switch damping) ve ClickGUI kart/çekmece çakışma uyarıları.
- [x] **Hit Particles Yeniden Tasarımı:** Hava sürtünmeli + yerçekimli yeni parçacık fiziği ve yeni `Glow Orb` stili ile yenilenmiş `Stars`/`Sparks`/`Rings` efektleri.
- [x] **Performans & Canlı Profilci:** Paylaşımlı per-frame kamera/oyuncu önbelleği (`render_frame_cache`) ve `Click GUI` altından açılıp kapanabilen canlı **Module Frame Profiler** HUD'ı.
- [ ] **Cape ve Wings Yenilemesi:** İki kozmetik modülünü Java render tarafına taşımak ve resimsiz prosedürel stilleri kaldırmak.

## 3. Mimari, Köprüler ve `1.21.11` Kararlılığı

- [ ] **Mouse Tweaks Java Geçişi:** `Mouse Tweaks` modülünü diğer envanter yardımcılarıyla aynı `InventoryBridge` yapısına taşımak.
- [ ] **1.21.11 Birincil Doğrulama Akışı:** Tüm offline C++20, GrimUI ve Java köprü testlerinin varsayılan olarak `1.21.11` hedefiyle eksiksiz doğrulanması ve uzun oturum FPS/bellek ölçümü.

## 4. Tamamlananlar

- [x] Strafe (tick-senkronlu, Smooth/Strict/Instant, ayrı Air/Ground strength, Hurt Grace, swimming/usingItem koruması)
- [x] Macro (sınırsız komut/mesaj, tuş ataması, çakışma uyarısı, satır sıralama)
- [x] Inventory Profile (Hotbar 1–9 kategori kuralları, PvP/Crystal/SMP preset'leri)
- [x] Freecam (yerel kamera entity'si, remapped tuş desteği, hasarda otomatik kapanma)
- [x] Hotbar Optimizer (erken `syncSelectedSlot`, boş slot atlama, debounce)
- [x] Vape Aim Assist bug düzeltmeleri, gruplu ayarlar/preset'ler ve ana `Aim Assist` olarak terfi ettirilmesi (eski `Aim Assist V2` kaldırıldı)
- [x] Inventory Clicker ve Normal/Vape Right-Left Clicker kaldırıldı
- [x] Panic → `Self Destruct` adlandırması, GrimUI düzen/tema/ArrayList düzeltmeleri
- [x] Legit ve Blatant Click Aim Assist tek modülde birleştirildi
- [x] Hit Crystal, Shield Breaker, Triggerbot, Jump Reset, Anchor Macro ve Auto Totem Java `WorldBridge` tarafına taşındı ([Argon referansı](docs/reference/argon-behavior.md))
- [x] Sky atmosferleri, Block ESP 3D kutular ve uzun kullanım optimizasyonları (Player ESP tek tarama, Spotify snapshot, GPU doku temizliği)
