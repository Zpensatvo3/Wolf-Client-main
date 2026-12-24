# Anchor Macro ve Safe Anchor

## Anchor Macro (Java özellik 6)

Anchor Macro'nun canlı denetleyicisi Java WorldBridge özelliği 6'dır. Varsayılan
**Normal**, mevcut OneStep akışıdır; **Legit**, Argon'un tick/eşya kullanımı
olaylarına dayalı akışını uygular. `execution_mode` bu iki seçimi kaydeder.
Menüde Mode ve iki modun ortak kullandığı 13 kontrol bulunur: While Use, Stop on Kill, Click Simulation,
Place Chance, Switch Delay/Chance, Glowstone Delay/Chance, Explode Delay/Chance,
Explode Slot, Only Own ve Only Charge. Normal mod ayrıca varsayılan açık Switch Back seçeneğini sunar. Gecikmeler 0–20 **oyun tick'i**, şanslar
0–100%, patlatma slotu 1–9'dur. Fiziksel sağ tuş GLFW'den okunur.

Normal mod yerleştirme → yerleşimi gözleme → glowstone → dolumu gözleme → patlatma
→ kaybolmayı gözleme → Switch Back açıksa eski slotu geri alma akışını korur. Mevcut bir anchor'dan
da başlanabilir. Sağ tuş basışı başına tek döngü çalışır; yeni deneme için tuşun
bırakılması gerekir. Her aşamada şans bir kez örneklenir; başarısızlık aynı
basışı tekrar tekrar denemez. Bir tick'te en fazla bir slot/oyun işlemi uygulanır.
Dolum bilinmiyorsa patlatılmaz; glowstone patlatma slotu kabul edilmez.

Only Own yalnızca aynı dünya/oyuncu oturumunda modülün yerleştirdiği ve dünyada
gözlediği anchor'ları kabul eder. Only Charge dolumdan sonra durur. While Use
kapalıysa elde/ikinci elde yemek veya kalkan varken ve aktif eşya kullanımında
bekler. Stop on Kill altı blok içindeki ölü oyuncu için durur. Click Simulation
başarılı doğrudan etkileşimden sonra Java Mouse callback'ine sağ basma/bırakma
çifti yollar; ek vanilla kullanım kuyruğu yaratmaz, Windows input üretmez.

Manuel slot, ayar, dünya/oyuncu/pencere veya odak değişimi döngüyü iptal eder.
Slot yalnızca hâlâ modülün seçtiği slot ise aynı envanterde geri alınır. Gerçek
vanilla erişim ve blok görüşü tekrar okunur. Yerleşim/dolum/kaybolma 650 ms içinde
gözlenmezse döngü biter; yerel gözlem sunucu onayı garantisi değildir.

Legit otomatik anchor koymaz: normal oyun kullanımıyla koyduğun veya şu an
nişangâhında bulunan anchor'ı işler. Gerçek client tick HEAD olayında güncel
hedefi okur; sağ tık basılıyken sürekli çalışır. Şans başarısızlığı sonraki
tick'te yeniden denenir. Switch/glowstone/explode sayaçları hedef/sağ tuş
bırakma/ayar değişiminde sıfırlanmaz; modül yeniden etkinleşince sıfırlanır.
Place Chance boş anchor'da switch/doldurma yolunu kapılar. Only Charge patlatma
çağrısını engeller fakat Explode Slot'a geçişi engellemez. Eski slota dönülmez;
sıfır gecikmede dolum ve patlatma aynı tick'te gerçekleşebilir.

Legit Only Own, gerçek normal eşya kullanımı HEAD olayında tahmin edilen yerleşim
konumunu kaydeder; kaynak gibi yerleşim onayı beklemez ve konumları disable/enable
boyunca korur. Kaynak davranışına uygun olarak koordinat listesi dünya bazında
ayrılmaz. Java `ActionResult` istemci el sallamasını istediğinde swing yapılır.
Click Simulation nominal 35 ms sağ mouse basışı üretir; client use HEAD hook'u
bir sonraki fake kullanımı iptal eder. Basma/bırakma oyun thread'indedir; bırakma
süresi dolduğunda ilk uygun tick/render çağrısında uygulanır. Argon'un worker
havuzu kullanılmaz. Odak/izin/kapanış kontrolleri ve input temizliği devam eder.
Legit için tick/use hook kurulumu başarısızsa Normal kullanılmaya devam edebilir.

Eski Legit/Blatant profil alanları config'te gizli saklanır. Eski alias birleştirme
ve keybind seçimi sürer; açıkça gelen eski switch/charge/detonate milisaniyeleri
üst tick'e yuvarlanır. `execution_mode` içermeyen eski public config'ler Normal
açılır; eski gizli `mode: 1` yeni Legit seçimi değildir. Yeni alanlar varsa
önceliklidir. Safe Anchor ayrı modül
olarak mevcut native motorunu kullanır. Koruma bloğu anchor ile oyuncu arasına
yerleştirilip dünyada görülmeden doldurma/patlatma yapılmaz. Obsidyen, yoksa
glowstone kullanılır; hem koruma hem dolum için glowstone kullanılacaksa iki
adet gerekir. Yerde sabit durup erişilebilir blok/anchor'a bakarak etkinleştirilir;
bir zincir sonunda kapanır. [Safe Anchor akışı](../modules/anchor-and-safe-anchor.md).
[Java kapsamı](../architecture/hybrid-bridge-groups.md#anchor-macro-java-denetleyicisi).



## Safe Anchor (Native motor)

## İncelenen referanslar

- [Grizzly Auto Anchor / Safe anchor](https://grizzly.luka.onl/features/modules/combat/AutoAnchor/):
  oyuncu ile anchor arasına koruyucu glowstone koyma davranışı.
- [Meteor AnchorAura](https://github.com/MeteorDevelopment/meteor-client/blob/8d3d8c92a03da5509a9eafc4cc09b10473e6ec77/src/main/java/meteordevelopment/meteorclient/systems/modules/combat/AnchorAura.java):
  yerleştirme, doldurma ve patlatmanın ayrı işlemler olması; menzil/slot akışı.
- [minecraft-anchor-client SafeAnchorModule](https://github.com/godog122/minecraft-anchor-client/blob/350cf0b5132c8a4cfeaeecf28fc3a87286b262a6/src/main/java/com/anchormod/module/modules/SafeAnchorModule.java)
  incelendi; patlatma metodu yalnızca log yazan bir taslak olduğu için uygulama
  referansı olarak kullanılmadı. open-Respect kaynağına erişilemedi.

Kaynak kodu kopyalanmadı. Mevcut OneStep native motoru düzeltildi; Safe Anchor
Java'ya taşınmış değildir. Anchor Macro'nun Java akışı kullanılmaya devam eder.

## Eski akıştaki sorunlar

- Koruma bloğunu dolu anchor'ın üstüne koymak için anchor'a doğrudan tıklamak,
  koruma oluşmadan anchor'ı patlatabiliyordu.
- Başlangıçta dolu anchor seçilince koruma adımı atlanıyordu.
- Herhangi bir BlockItem (çiçek, slab, cobweb dahil) koruma malzemesi sayılıyor,
  üst hücrede herhangi bir hava dışı blok görmek yeterli kabul ediliyordu.
- Hareket halinde akış süresiz bekleyebiliyor; kapatmada slot işlemi modül
  worker'ından yapılabiliyordu. Ayarlar da render/config arasında ortak okunuyordu.

## Yeni akış

1. Sabit, yerde duran oyuncunun baktığı gerçek blok/anchor alınır; MISS kullanılmaz.
2. Anchor'a yatay komşu, oyuncunun alt gövdesi ile patlama merkezi arasında kalan
   bir koruma hücresi seçilir. Oyuncu kutusuyla çakışan yerler kullanılmaz.
3. Mevcut bir koruma varsa canlı blok ray'iyle kontrol edilir. Yoksa obsidyen,
   o yoksa glowstone kullanılarak yan zemine tıklanır. Koruma için anchor'a
   tıklanmaz. Slab/cobweb gibi rastgele eşya seçimi kaldırıldı.
4. Yeni anchor yerleştirilip görülür; sonra koruma koyulur ve görülmesi beklenir.
   Mevcut boş veya dolu anchor da aynı koruma kontrolünden geçer.
5. Boş anchor bir kez doldurulur, charge görüldükten sonra glowstone dışı
   slota geçilip bir kez patlatılır. Offhand glowstone varsa patlatma durdurulur.
6. Anchor kaybolduktan sonra hâlâ sahip olunan eski slot geri yüklenir ve modül
   kapanır. Tekrar çalıştırmak için tekrar etkinleştirilir.

Korumanın hâlâ arada bulunduğu, blok görüşü, gerçek oyun menzili, seçili eşya
ve güncel charge işlem öncesinde tekrar okunur. Anchor'ın görünen üst yüzü
tercih edilir; koruma tarafından kapanan yan yüz zorunlu tutulmaz.

Teyit başına 650 ms, zincir için 10 saniye sınırı vardır. Safe akışında teyitsiz
işlem tekrar gönderilmez; tick başına en fazla bir blok etkileşimi yapılır.
Hareket/menü/odak/oturum/manuel slot değişiminde bırakılır. Config snapshot ile
okunur; disable isteğindeki slot temizliği render thread'ine bırakılır.

Yeni varsayılan ayarda rastgele kamera hareketi kapalıdır. Eski ayar anahtarları
korunur. Panel mevcut adımı veya bekleme/iptal nedenini gösterir.

Alçak koruma bloğu patlama maruziyetini azaltır; sıfır hasar garantisi veya tam
hasar simülasyonu değildir. Oyun içinde kullanım testi henüz yapılmadı.

## Ateş bulunan yerleştirme alanı

Safe Anchor'ın anchor ve koruma bloğu hedefleri ile Anchor Macro Normal'ın
hedefi artık yalnızca `isAir()` ile değerlendirilmez. Vanilla'nın
`isReplaceable()` (`method_45474`; official `canBeReplaced`) kontrolü kullanılır.
Böylece ateş gibi yerine blok konabilen durumlar yerleştirmeyi engellemez.
Kontrol hem planlamada hem işlemden hemen önce yapılır. Korumanın gerçekten
dolu bir blok olması ve altında uygun zemin bulunması ayrı kontrollerdir.
