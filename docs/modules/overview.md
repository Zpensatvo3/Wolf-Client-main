# Modül kataloğu ve config sözleşmesi

`src/modules/module_catalog.cpp` güncel kayıt otoritesidir ve 51 ID içerir. Aşağıdaki tablo menüdeki kategori eşlemesini gösterir. World ve Friends gibi kaynak kategorileri Client altında toplanır.

| Menü kategorisi | Stable ID | Adet |
| --- | --- | ---: |
| Combat | `click_aim_assist`, `vape_aim_assist` (Aim Assist), `triggerbot`, `mace_swap`, `auto_pre_hit`, `anchor_macro`, `safe_anchor`, `hit_crystal`, `crystal_aura`, `jump_reset`, `shield_breaker` | 11 |
| Movement | `sprint`, `no_jump_delay`, `fast_stop`, `strafe`, `fly`, `inv_walk`, `bridge_assist` | 7 |
| Player | `auto_totem`, `elytra_swapper`, `auto_armor`, `macro`, `hotbar_optimizer`, `pot_refill`, `mouse_tweaks` | 7 |
| Visuals | `watermark`, `arraylist`, `glow_esp`, `chams`, `player_esp`, `item_esp`, `storage_esp`, `block_esp`, `xray`, `radar`, `full_bright`, `optimizer`, `nametag`, `freecam`, `trajectories` | 15 |
| Client | `friends_manager`, `click_gui`, `panic` (Self Destruct), `notifications`, `nameprotect`, `anti_bot`, `pearl_macro`, `chest_stealer`, `auto_tool`, `fast_place`, `fast_exp` | 11 |
| **Toplam** | | **51** |

Friends Manager ve Self Destruct gibi özel girişlerin kart/atama davranışını GrimUI belirler. Auto Totem, Anti Bot ve NameProtect rehberlerde işlevsel olarak ayrıca ele alınır.

**Manifest durumu:** `src/modules/settings_manifest.json` ve `tests/test_repository_hygiene.py` 50 ID'lik eski tabanı içerir. Yeni `auto_pre_hit` kaydı ve `src/modules/combat/settings/auto_pre_hit_settings.hpp` kodda mevcuttur. Manifest/test tabanı eşleştirilene kadar katalog tutarlılığı doğrulamasında fark beklenir.

## Ayarlar ve profiller

- `src/modules/core/setting_schema.hpp` bool, tamsayı, ondalık, aralık, renk, enum ve metin alanları için şema sağlar. `src/ui/settings_renderer.hpp` ortak kontrol, koşullu görünürlük ve açıklamaları işler.
- Ayarların sahibi ilgili modüldür. Snapshot store, kilitli veri ve render tercihleri farklı yaşam döngülerine göre kullanılır.
- Public config kökü `modules` dizisidir; her kayıtta `id`, `enabled`, `keybind`, `settings` bulunur. Parser sınırları 96 KB, 128 modül ve JSON derinliği 32'dir.
- Özel tuş profili menü tuşunu ve modül atamalarını ayrı taşır. Bulut paylaşımı kişisel atamaları ve arkadaş listesini dışarıda bırakır.
- Kaydedilmiş profil yükleme sırasında stable ID kullanılır. Eski Click Aim Assist, Anchor ve Auto Totem alias'ları public config kodunda işlenir.

## Ayrıntılı rehberler

[Combat](combat.md) · [Aim Assist](aim-assist.md) · [Anchor](anchor-and-safe-anchor.md) · [Crystal Aura](crystal-aura.md) · [Shield Breaker](shield-breaker.md) · [Movement ve yardımcılar](movement-and-utility.md) · [Visuals ve HUD](visuals-and-cosmetics.md)

[GrimUI](../architecture/grim-ui.md) · [OneStep Cloud](../../cloud/README.md)
