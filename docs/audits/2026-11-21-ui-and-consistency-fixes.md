# Arayüz ve tutarlılık düzeltmeleri — 21 Kasım 2026

> **Tarihsel kayıt:** Bu belge başlığındaki tarihteki kaynak, test ve teslim durumunu anlatır. Güncel katalog, tema, kaldırılan modüller ve doğrulama durumu için [dokümantasyon merkezine](../README.md) ve [yol haritasına](../../ROADMAP.md) başvur. Aşağıdaki modül sayıları, test çıktıları ve eski DLL bağlantıları kendi dönemlerine aittir.

## Uygulanan düzeltmeler

| Alan | Dosya | Yapılan değişiklik |
| --- | --- | --- |
| `Self Destruct` açıklaması | `src/gui/module_descriptions.hpp` | `"self destruct"` anahtarı `"Self Destruct"` olarak güncellendi ve eşleştirme büyük/küçük harf duyarsız yapıldı; kart artık `"Close the client"` gösterir. |
| `ArrayList` istisnaları | `src/modules/render/arraylist.cpp` | `click_gui`, `notifications` ve `panic` modülleri `describes_overlay()` içine eklendi. |
| `Click GUI` ayar paneli | `src/ui/grim_ui.cpp` | `click_gui` için işlevsiz `Enabled` anahtarı kaldırıldı. |
| Player ESP önizleme | `src/ui/grim_ui.cpp` | `"Drag to rotate"` kapsülü `y=296..320` aralığına taşınıp `"4.2m"` çakışması giderildi; alt 3 chip `72 px` genişlik ve `clip` rect ile taşmaya karşı korundu. |
| Özel arka plan başlığı | `src/ui/grim_ui.cpp` | Özel/parlak arka plan aktifken sayfa başlığı ve alt başlık altına koyu cam bant (`alpha 195`) ve kırpma eklendi. |
| Sidebar kaydırma ve logo | `src/ui/grim_ui.cpp` | `FEATURES` / `OTHER` bölümü kaydırılabilir alt pencereye alındı (`Keybinds` ↔ `Search` çakışması önlendi); `v1.0` `11.5 px` ile kask ikonu sınırına hizalandı; arama büyüteci dikey merkeze (`17.5 px`) alındı. |
| Tema kaydırıcıları | `src/ui/menu_background.cpp` | Başlık ile yüzde arasına `clip` eklendi ve kaydırıcı çubuğuyla dikey boşluk açıldı. |

## Doğrulama

- `scripts/Test-GrimUI.py --preview-dir ...`: gerçek `ImDrawData` render'ı ve tüm GrimUI/Keybinds/HUD testleri uyarısız geçti.
- `scripts/Test-Infrastructure.py`, `tests/test_repository_hygiene.py` (8/8), `git diff --check`: geçti.
- Yedi Minecraft hedefi (`1.21.1`, `1.21.4`, `1.21.8`, `1.21.11`, `26.1`, `26.1.1`, `26.1.2`): `minecraft_version` + `sdk_mappings` geçti.
