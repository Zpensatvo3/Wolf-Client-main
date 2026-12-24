# GrimUI, tema, HUD ve Keybinds

Giriş yolu `src/gui/gui.cpp` → `gui::grim::render` → `src/ui/grim_ui.cpp`. Arayüz Dear ImGui/OpenGL üzerinde çizilir. Ortak fontlar Roboto SemiBold (600), Roboto Bold (700) ve Font Awesome'dır.

## Ana menü

Merkezlenen ana kabuk uygun ekran alanında en fazla 950×680 birimdir. Modül ayar paneli için geniş ekranda ek alan ayrılır; dar ekranda içerik mevcut kabuğa uyarlanır. Modül kartları iki sütun, dar alanda tek sütun halinde gösterilir.

| Sayfa | Kullanım |
| --- | --- |
| Modules | Combat, Movement, Player, Visuals ve Client kategorileri. Sol tık etkinliği değiştirir; sağ tık ayar panelini açar. |
| Configs | My Configs, Favourite Configs, Public Configs. Sıralama, oluşturma, paylaşım, içe aktarma ve hesap işlemleri. Büyüteç, Ctrl+F ve `/` modül aramasını açar. |
| Keybinds | Klavye ve fare atamalarını inceleme/düzenleme. |
| Hud | Watermark, ArrayList, FPS/BPS ve Coordinates öğelerini yerleştirme. |
| Friends | Kayıtlı arkadaşlar ve sunucu oyuncuları. |

Arama kutusu tek renkli bir yüzey kullanır. Sonuç listesi modül kayıtlarından gelir; klavye ile sonuç seçilebilir. Kartın sağ tıkla ayar paneline taşınışı ve sayfa geçişleri Reduce motion seçeneğinde sadeleşir. Ayar kontrolleri modül şemalarından çizilir.

## Themes ve renk seçici

Sol bölümdeki profil/hesap düğmesinden **Themes** seçilir. Aynı menü Backdrop blur, Reduce motion, Friends, Keybinds, Menu Keybind ve Self Destruct işlemlerini içerir.

| Renk kanalı | Varsayılan RGB | Opaklık |
| --- | --- | --- |
| Accent Color | `#9746FF` | %100 |
| Text Color | `#FFFFFF` | %100 |
| Icon Color | `#FFFFFF` | %100 |
| Background Color | `#0A0A0C` | yaklaşık %76 |
| Secondary Background | `#18181C` | yaklaşık %86 |

Her satır kendi renk seçicisini açar. Seçicide HSV alanı, hue ve alpha çubukları, HEX/RGB girişleri, yüzde opaklık, Reset ve dokuz renk örneği bulunur. Artı düğmesi örnek rengi ekler. Themes panelindeki artı düğmesi mevcut beş rengi oturumluk palet olarak saklar (varsayılanla birlikte en çok yedi palet); noktalardan tekrar uygulanır. Renkler menüde anında güncellenir.

Uygulama `src/ui/themes_page.cpp` ve `themes_page.hpp` içindedir. Renk, palet, Reduce motion, blur ve HUD yerleşimi oturumluk UI durumudur. `src/gui/ui_state.cpp` bu tercihleri bellekte normalleştirir.

## Blok seçimi ve tuş menüleri

Block ESP ve Xray ayarlarında **Blocks** satırı seçili blok sayısını gösterir. Satıra tıklayınca açılan panelde **Search blocks** ile arama yapın. **All** tüm blokları, **Selected** yalnızca seçilenleri gösterir. Bir simgeye tıklamak o bloğun seçimini değiştirir. Çöp kutusu, arama filtresi açıkken de tüm seçimi temizler.

Tuş düzenleyicisinde **Mode** menüsü boş alana göre sağda veya solda açılır. **Toggle**, **Hold**, **Set On** ve **Set Off** seçeneklerinden birini seçince tuş düzenleyicisi açık kalır. Blok ve tuş panelleri Themes ile aynı açılış hareketini kullanır. **Reduce motion** bu geçişleri kapatır.

## HUD ve giriş

HUD editöründe Watermark, ArrayList, FPS/BPS ve Coordinates ayrı ayrı yönetilir. ClickGUI açıldığında oyun içi göstergeler gizlenir. HUD sayfasında öğeyi sol tuşla sürükleyin. Sağ tıkla açılan panelden boyutu ayarlayabilir, konum ve boyutu sıfırlayabilir veya Remove ile göstergeyi gizleyebilirsiniz. Gizli öğeler editörde soluk görünür. Sağ tıklayıp Show on HUD ile geri getirebilirsiniz. ArrayList panelinde ayrıca arka plan opaklığı, tuş etiketleri ve metin gölgesi bulunur. Esc önce paneli, ardından editörü kapatır. Alt çubukta Undo, Options ve Done bulunur. Options içinden ızgarayı ve kenara hizalamayı değiştirebilir veya tüm yerleşimi sıfırlayabilirsiniz.

Menü açıkken oyun girişlerinin sahipliği GUI'ye geçer. ESC popup/arama/HUD durumunu kapatır ve uygun durumda menüyü kapatır. Odak kaybı ve oturum değişimi eski girişlerin yeniden uygulanmasını önleyen yaşam döngüsü kontrollerini kullanır.

## Keybinds ve config

Varsayılan menü kısayolu Insert; profil menüsündeki Menu Keybind üzerinden değiştirilebilir. ESC, Insert, End ve Windows tuşları standart modül atamalarında ayrılmıştır. End acil unload kısayoludur. Numpad Enter ayrı 269 (0x10D) kodunu kullanır.

Klavye hit target'ları ve etiketleri `src/platform/input/key_codes.hpp` ile `src/ui/keyboard_layout.hpp` üzerinden çizilir. Modüller registry'den dinamik alınır. Atama verileri `src/modules/core/module.hpp`, tetikleme `src/app/module_loop.cpp`, hesap senkronizasyonu `src/configs/keybind_profile.cpp` ile yönetilir. Toggle, Hold, Set On ve Set Off davranışları desteklenir; modül başına dört atama yuvası vardır. Özel bulut tuş profili modül binding'lerini ve menü tuşunu saklar; paylaşılan config kişisel kısayolları taşımaz.

## İlgili kontroller

```sh
python scripts/Test-GrimUI.py
python scripts/Test-Offline.py --minecraft-version 1.21.11 --jobs 2
```

Fixture kontrolleri gerçek Minecraft render, fiziksel tuş ve farklı pencere boyutlarındaki canlı kabulün yanında kullanılır.

[Cloud kullanımı](../../cloud/README.md) · [Katalog](../modules/overview.md)
