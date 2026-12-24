# Argon kaynak referansı

> **Tarihsel referans:** Bu belge kaynak davranış araştırmasını kaydeder. Güncel OneStep davranışı özellikle Shield Breaker ve Auto Totem için [modül rehberlerinde](../modules/overview.md) tanımlanır.

OneStep'in Hit Crystal, Triggerbot, Jump Reset, Anchor Macro, Auto Totem ve Shield Breaker modüllerinin bağımsız Java uygulamalarında incelenen referans:

- Depo: [LvStrnggg/Argon](https://github.com/LvStrnggg/Argon)
- Kaynak kodu: Java, Fabric
- Minecraft hedefi: `1.21` (1.21.1 değil)
- Durum: Depo sahibi tarafından arşivlenmiş; GitHub üzerinde salt okunur.

Argon yalnızca davranış referansı olarak kullanıldı; kaynak kodu kopyalanmadı.
OneStep'in denetleyicisi `src/bridge/WorldBridge.java` içindedir. Argon'un `1.21`
kaynağı OneStep'in hedef sürümleri için doğrudan uyumlu kabul edilmez.

## Hit Crystal için incelenen akış

İnceleme sabit `738e75f0623581ffbbc116656835352f8df9eb22` commit'ine dayanır:

- [AutoHitCrystal](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/module/modules/combat/AutoHitCrystal.java): fiziksel aktivasyon ve kristale geçiş.
- [AutoCrystal](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/module/modules/combat/AutoCrystal.java): bağımsız yerleştirme/kırma zamanlaması, eşya kullanımında bekleme ve vanilla etkileşimler.
- [CrystalUtils](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/utils/CrystalUtils.java): obsidyen/bedrock, üst hücrede hava ve 1×2 blokluk hacimde entity kontrolü.

OneStep fiziksel sağ tuş basılıyken bakılan obsidyen/bedrock üzerinde çalışır;
eldeki mevcut kristal hedefinden de başlayabilir. `auto_switch`, `restore_slot`,
`place_delay` ve `break_delay` korunur; gecikmeler OneStep'te milisaniyedir.
Obsidyen tabanı otomatik yerleştirme ve Argon'a ait ek ayarlar bu modülün kapsamına eklenmedi.
Sunucudan görünen spawn/kaybolma durumu, entity kimliği, erişim ve görüş tekrar
kontrol edilir. Sınırlı tekrar, oturum ve manuel slot koruması OneStep'e aittir.

Kaynak senaryoları ve sözdizimi kontrolleri oyun içi kabul anlamına gelmez.

## Triggerbot için incelenen akış

Aynı sabit commit'teki [TriggerBot](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/module/modules/combat/TriggerBot.java)
ve [WorldUtils.hitEntity](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/utils/WorldUtils.java)
incelendi. Referans davranışları: nişangâhtaki entity, arkadaş/eşya kullanımı
filtreleri, isteğe bağlı fiziksel sol tuş, silah/kritik/kalkan kontrolleri,
döngü başına örneklenen gecikme ve vanilla attackEntity + el sallama.
Kod kopyalanmadı; ilk geçişte Argon'un ek seçenekleri OneStep'e eklenmedi.

OneStep mevcut `cooldown`, `reaction`, `targets`, `weapon`, `criticals` ve
`on_click` sözleşmesini korur; Argon'un silaha göre sabit ms gecikmeleriyle
ayarları değiştirmez. Kararlar, rastgelelik, kritik bekleme, güncel vanilla
ray sorgusu ve saldırı WorldBridge'in bağımsız 4 numaralı Java özelliğindedir.
Paylaşılan arkadaş/Anti Bot servisi, saldırı sahipliği ve Mace Swap hazırlığı native callback üzerinden kullanılır. Shield Breaker’ın kendi hazırlama/geri dönüş mantığı da Java’ya taşındı; [güncel kapsam](../modules/shield-breaker.md). Windows tıklama üretimi yoktur.

### GLFW girişi ve Swing Hand

Triggerbot'un `On Click Only` seçeneği sol tuşu Java'da, oyunun güncel window
handle'ı üzerinden `GLFW.glfwGetMouseButton(handle, 0)` ile okur. Argon'daki gibi
`GLFW_PRESS` gerekir; kontrol döngü başında ve saldırıdan hemen önce yapılır.
Native odak/izin ve manuel saldırı nesli denetimleri devam eder. GLFW tuş durumu
okunur; sentetik mouse olayı üretilmez.

Yeni `swing_hand` / **Swing Hand** ayarı varsayılan açıktır. Kapalıyken ek
`player.swingHand(MAIN_HAND)` çağrısı yapılmaz; cooldown/reaction ve hedef
kontrolleri aynı kalır. Önceki config'lerde alan bulunmaması geçerlidir.

### Click Simulation

`click_simulation` / **Click Simulation** varsayılan false'tur. Argon'un aynı
commit'teki [MouseSimulation](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/utils/MouseSimulation.java)
callback yolu davranış referansıdır; kod kopyalanmadı. Başarılı doğrudan saldırı
çağrısından sonra Java client thread'inde oyunun Mouse callback'ine bir sol tuş
PRESS/RELEASE çifti gönderilir. CPS dinleyicilerinin bu yolu izlemesi amaçlanır;
her üçüncü taraf HUD'un bunu sayacağı oyun içinde doğrulanmadı.

OneStep pulse'u aynı çağrıda bitirir; Argon'un thread havuzu ve 35 ms uyutması
alınmadı. Bekleyen release işi, Windows SendInput veya ikinci doğrudan saldırı
üretilmez. Sol mouse'a bağlı bütün KeyBinding'lerin önceki pressed/timesPressed
halleri saklanır: callback'in eklediği vanilla press kuyruğu kaldırılır, mevcut
manuel kuyruk ve fiziksel basılı hal korunur. Pencere/oturum/odak değişmişse
basılı durum yeniden yaratılmaz. Callback istisnasında release/temizlik denenir;
modül başka backend üzerinden tekrar saldırmaz.

KeyBinding `KEYS_BY_ID`, `pressed` ve `timesPressed` adları
[Yarn 1.21.11 API](https://maven.fabricmc.net/docs/yarn-1.21.11+build.6/net/minecraft/client/option/KeyBinding.html)
ve Mojang 1.21.11 client mappings ile kontrol edildi. 26.1 ailesi mevcut SDK'nın
MouseButtonInfo sözleşmesini ve exact Mojang adlarını kullanır; bu kaynak
kontrolü yedi hedef için oyun içi kabul değildir.

## Jump Reset için incelenen akış

Aynı sabit commit'teki [AutoJumpReset](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/module/modules/combat/AutoJumpReset.java)
incelendi. Menü/eşya kullanımı sırasında bekleme, hasar animasyonu, yerde olma
ve aktivasyon şansı davranış referansıdır. Argon `hurtTime == 9` üzerinde doğrudan
`jump()` çağırır ve iki şans kontrolü yapar. OneStep'in bağımsız Java uygulaması
mevcut tek hasar kenarı/tek şans örneklemesi, milisaniye gecikmesi, living-source
onayı ve yapılandırılmış jump binding sözleşmesini korur; Argon kodu kopyalanmadı.

WorldBridge özelliği 5 oyun okumalarını, kararları, zamanlamayı ve tuş
sahipliğini yönetir. `mode`, `chance`, `jump_delay_ms`, `only_combat` alanları
ve preset'ler korunur. Tuş/mouse durumu güncel oyun penceresi üzerinden Java'da
`GLFW.glfwGetKey` / `glfwGetMouseButton` ile okunur; SCANCODE atamaları
`glfwGetKeyScancode` ile eşlenir. Basma ve bırakma oyunun `KeyBinding.setPressed`
yolundadır. GLFW fiziksel durumu değiştirilmez.

Eski `mode: 1` / System Space kayıtları **Game Space** olarak açılır: jump tuşu
Space'e atanmışsa Java aynı game-binding yolunu kullanır. Windows SendInput,
native Space ticket'ı veya sonradan teslim edilecek input olayı yoktur. Native
callback yalnızca runtime izin/odak ve iptal neslini denetler. Argon 1.21
kaynakları diğer hedeflere birebir taşınmış kabul edilmez.


## Anchor Macro için incelenen akış

Aynı sabit commit'teki [AnchorMacro](https://github.com/LvStrnggg/Argon/blob/738e75f0623581ffbbc116656835352f8df9eb22/src/main/java/dev/lvstrng/argon/module/modules/combat/AnchorMacro.java)
davranış referansıdır. Sağ tuşla aktivasyon, tick bazlı switch/glowstone/explode
gecikmeleri ve şansları, Explode Slot, Only Own, Only Charge, While Use, Stop on
Kill ve isteğe bağlı Click Simulation ayarları temel alınmıştır. Argon kodu
kopyalanmadı; bağımsız WorldBridge özelliği 6 OneStep'in otomatik koyma/doldurma/
patlatma sırasını, oyun durumu gözlemlerini ve slot geri dönüşünü uygular.

Normal modda şans aşama başına bir kez örneklenir; OneStep'in tek döngü,
yerleşim/dolum gözlemi ve slot geri dönüşü korunur. Legit modda ise:

- Gerçek Minecraft client tick HEAD'i her tick güncel nişangâh hedefini okur.
- Yerleştirme otomatik değildir; normal item-use HEAD olayı Only Own kaydı yapar.
- Place Chance boş anchor'ın switch/glowstone yolunu kapılar; başarısız şanslar
  sonraki tick yeniden denenir. Üç sayaç kaynaktaki eşitlik kontrolünü kullanır.
- Hedef değişimi/sağ tuş bırakma sayaçları sıfırlamaz; enable sıfırlar.
- Only Charge patlatmayı engeller, Explode Slot seçimini engellemez. Slot geri
  dönüşü veya Normal'in tek-basış kilidi yoktur; aynı tick'te charge/explode olabilir.
- Koordinat sahipliği, yerleşim onayı beklemeden kullanım olayından hesaplanır;
  disable/enable ve dünya değişiminde liste kaynak gibi korunur.
- `interactBlock` sonucu kabul edilmiş ve istemci swing istenmişse el sallanır.
  1.21.1'de shouldSwingHand, yeni hedeflerde Success.swingSource kullanılır.

Legit Click Simulation nominal 35 ms sağ basışı başlatır ve release'i ilk uygun
client tick/render'da tamamlar. Minecraft item-use HEAD hook'u kaynaktaki global
fake-click işareti gibi bir sonraki fake kullanımı iptal eder. Argon'un ayrı
worker havuzundan oyun çağırma yapısı alınmadı; oyun yazmaları Java client
thread'indedir. Native yalnızca izin/iptal kontrolü ve bir defalık JVMTI hook
kurulum/kaldırmasını yürütür. Normal'in senkron pulse ve queue koruması korunur.

`AnchorTransformer` ve `AnchorEvents`, iki özgün tick/item-use girişini hook'lar.
Bunlar bağımsız uygulamalardır; Argon mixin/istemci kaynakları paketlenmez.

## Auto Totem için incelenen akış

Aynı sabit commit'teki `AutoInventoryTotem`, `InventoryUtils` ve `FakeInvScreen`
incelendi. Kaynak yalnızca 9–35 aralığındaki ana envanterden seçilir: Blatant
ilk uygun slotu, Random uygun slotlardan rastgele birini seçer. Önce offhand,
sonra Hotbar açıksa boş/Force Totem ile değiştirilebilen seçili slot doldurulur.
Auto Switch kapalıysa hedef mevcut seçili slottur; Totem Slot ise otomatik ekran
kapatma koşulunda kullanılmaya devam eder. Bu ayrıntı kaynak davranışıdır.

Delay ve Stay Open For sayaçları gerçek client tick HEAD olayında ilerler.
Auto Open yerel bir InventoryScreen alt sınıfı oluşturur; Argon FakeInvScreen
ile aynı şekilde hem slot tıklama hem mouseClicked çağrıları etkisizdir.
Alt sınıf, hedef oyunun gerçek metot imzalarıyla üretilir. Kapatma sahipliği
oluşturulan ekran nesnesiyle izlenir. WorldBridge ve hook'lar bağımsız uygulanır.
Native yalnızca ayar/yetki köprüsüdür; Windows tuş veya fare üretimi yoktur.

`Test-AutoTotem.py`, gerçek Java denetleyicisini ve üretilen ekran bytecode'unu
izole JVM'de çalıştırır. Bu testler Windows DLL derlemesi veya oyun içi kabulün
yerine geçmez.

## Shield Breaker referansı

18 Kasım 2026 değişikliği, kullanıcının görüşmede paylaştığı Argon `ShieldDisabler` kodunu davranış referansı alır. Bu kaynak için önceki sabit depo commit’inin kullanıldığı iddia edilmez. Yeni Java denetleyicisi OneStep’in kendi slot sahipliği, güncel ray, ortak filtre ve Triggerbot akışına göre yazıldı. Referanstaki global non-physical attack iptali alınmadı; Triggerbot ile çakışma ortak saldırı sahipliği ve Java hazırlığıyla çözülür. [Ayarlar ve davranış](../modules/shield-breaker.md).
