# Görseller, HUD ve Kozmetikler

### ESP, Chams ve hedef bilgisi

ESP/Chams/Storage ESP/Block ESP/Nametag için ayrı mesafe seçimi yoktur.
Yalnızca oyunun yüklediği/verdiği nesneler görülebilir. Block ESP'nin 10.000
işaret sınırı korunur; tarama bütçelidir. İkon seçicisi görünür blok item
modellerini kare başına iki okuma bütçesiyle hazırlar; item'i olmayan blok küple gösterilir.
Block ESP seçilen blok hücrelerini dünya koordinatlarına oturan 3D kutularla
gösterir: 12 kenar ve altı yarı saydam yüzey kullanılır; dolgu sıfırsa yalnız
kenarlar çizilir. Kutu ve yüzeyler uzaktan yakına sıralanır, kamera yakın düzlemi
ve ekran sınırlarında kesilir. Çizgi kalınlığı ve dolgu ayarları geçerlidir.
Görüş dışındaki kutular çizilmez; ek bir mesafe veya minimum piksel boyutu sınırı yoktur.
Item ESP yüklenmiş düşen eşyaların kutu/isim/adet/mesafesini gösterir.
Dünya/oyuncu kimliğine bağlı overlay snapshot'ları geçersiz oturumda temizlenir;
önceki worker sonuçları yeni sunucunun üstüne yazılamaz.
Radar işaretçileri ve kamera yönü kare hızından bağımsız yumuşatılır; açı
geçişleri ±180° sınırında kısa yolu izler. Yeni işaretçiler yumuşak belirir;
oturum değişiminde ve büyük konum sıçramalarında animasyon sıfırlanır.
Radar tema rengi yumuşak geçer; işaretçiler katmanlı halo ve küçük bir parlak
merkezle çizilir. Mesafe halkaları açıkken hafif tarama animasyonu görünür;
Reduce Motion taramayı kapatır ve işaretçi büyümesini anlık yapar.
Player ESP can çubuğu kademeli güncellenir, kaybedilen can kısa süre sıcak
renkli bir iz bırakır. Tema/özel renk değişiklikleri yumuşatılır. Oyuncu
listesinden çıkan kayıtların animasyonları tutulmaz. Reduce Motion bu
hareketleri ve can geçişlerini anlık yapar.
Player ESP kamera/oyuncu verisini yalnızca çizim sırasında okur; kullanılmayan
ikinci worker taraması yoktur. Güncel oturum ve AntiBot kontrolleri korunur.

Target HUD gerçek skin, can, mesafe, zırh ve eli 232×94 kartta gösterir.
Native item projeksiyonu GUI dönüşümlerini, atlası ve renk katmanlarını korur;
built-in özel Java çizicisi isteyen modelde soru işareti kullanılabilir.
Dayanıklılık çubuğu/büyü çerçevesi vardır. Varsayılan iki saniyelik hedef tutma
süresi ayarlanır; ölüm/dünya/oyuncu kaybında temizlenir. HUD editörü taşıma,
ölçek, hizalama, undo ve yerel kaydı yönetir.
Yeni hedef kartı 220 ms'de hafif büyüyerek belirir; can çubuğu yuvarlatılmış
kenarları koruyan bir renk geçişi kullanır. Reduce Motion ve editör önizlemesi
kartı doğrudan gösterir; animasyon kartın yerleşim sınırları içinde kalır.

### Kozmetikler ve efektler

Sky panorama modunda Atmosphere seçimi Off/Auto/Mist/Aurora/Nebula sunar.
Auto, Aurora panoramasına dalgalı ışık perdeleri, Nebula'ya renkli bulutsu
katmanları, diğer panoramalara hafif ufuk sisi ekler. Atmosphere Density,
Horizon Mist Height ve Animation Speed yoğunluğu, yüksekliği ve hızı ayarlar.
Katmanlar gökyüzünde çizilir; arazi üzerindeki sisin mesafesi değiştirilmez.
Match Fog arazi sisinin rengini gökyüzüne eşler. Ufuk çizgisinde efekt rengi
oyunun sis rengine birleşir. Panorama seçimi iki görsel arasında karışarak
geçer; hızlı seçimlerde mevcut geçiş tamamlanıp en son seçime geçilir. Parlaklık,
dönüş, yoğunluk ve gökyüzü/sis renkleri yumuşatılır. Reduce Motion hareketi
dondurur ve ayar geçişlerini anlık yapar. Animasyon fazı ortak dalga periyodunda
sarılır; uzun oturumlarda kayan nokta hassasiyeti korunur. Animate Atmosphere kapalıyken
katmanlar sabit kalır; Slow Rotation bağımsızdır. Mevcut hava/alt dünya,
su/lav ve Iris shader kontrolleri geçerlidir.
`scripts/Test-SkyShader.py`, moderngl ve EGL ile gerçek GLSL derleme ve
çizimini sınar; Minecraft içi kabul testinin yerine geçmez.

China Hat, Wings ve Cape yalnızca yerel üçüncü şahıs kozmetikleridir; diğer
oyunculara gönderilmez. Gövde/blok maskesi tam uzuv veya kısmi/şeffaf blok
simülasyonu değildir; desteklenmeyen pozlarda çizim durur.
Wings'in Dragon/Angel/Butterfly görselleri ve Cape'in Phoenix/Astral stilleri
gömülüdür. Eski Cape indeksleri 0–7 korunur. Tint Artwork açık değilse özgün
renkler kullanılır. Kumaş 9×13 parçacık, kanatlar sönümlü eklemlerle çalışır;
120 Hz adım ve kare başına altı adım bütçesi vardır. Teleport/oturum/disable
sıfırlar; Reduce Motion/Animation kapalıyken sabit poz kullanılır.
[Asset kökeni ve üretim istemleri](../../assets/cosmetics/README.md).

Hit Particles en fazla 96, Jump Circles en fazla 8 efekt tutar; Block Highlight
gerçek blok şeklinin en fazla 24 kutusunu çizer. Hasar, yerel saldırıya yakın
gözlenmelidir; kısa hedef kaybında takip en fazla 500 ms, gözlem sırasına tolerans
75 ms'dir. Bunlar sunucu vuruş ACK'i değildir ve saldırı göndermez.
Trails, Hit Particles ve Jump Circles kısa bir görünme geçişiyle başlar,
ömürleri boyunca yumuşakça söner ve canlı tema rengini takip eder. Parçacık
boyutları ve çift halkalar kademeli açılır; Reduce Motion ek dönüş/büyüme
hareketlerini sabitler. Block Highlight yeni blokta 120 ms'de belirir.
Hit Particles halkaları ve Jump Circles ekran/framebuffer boyutuna göre
12–128 parçaya ayrılır; küçük efektlerde geometri azaltılır. Birleşen konturlar
tek çizgi yolu olarak çizilir, uçların üst üste binmesinden doğan parlak noktalar
azaltılır. Glow dört sönümlü katman kullanır. Çift Jump Circle stilinde iki halka
arasındaki kısa vurgu yayı döner; Reduce Motion bu ek yayı kapatır.
Target HUD can rengi düşük canda kırmızıya yumuşak geçer; hasar çubuğu kısa
bir beklemeden sonra mevcut cana iner. Reduce Motion bu can geçişlerini anlık yapar.
Spotify HUD ilerleme ve görselleştirici geçişleri kare hızından bağımsızdır;
parça kimliği başlık, sanatçı ve süreyle ayrılır. Reduce Motion ilerleme
çubuğunu doğrudan günceller.
Spotify kapak pikselleri ve şarkı sözleri snapshot'lar arasında salt okunur
paylaşılır; her karede büyük vektör kopyası yapılmaz. Şarkı sözü satırı sıralı
zaman damgalarında ikili aramayla bulunur. Kapak dokusu parça değişiminde yeniden
kullanılır; modül kapatılınca, kapak gizlenince ve render kapanışında bırakılır.
`spotify_snapshot` offline testi uzun snapshot/değiştirme döngülerini,
`scripts/Test-SpotifyTexture.py` gerçek upload/cleanup kodunu etkisiz GL
karşılıklarıyla sınar. Bunlar oyun içi FPS veya GPU sürücü testi değildir.
View Model yalnızca vanilla el push/pop aralığındaki eşya transformunu değiştirir;
Vanilla/Compact/PvP/Low/Cinematic profilleri, elle değişince Custom görünümü vardır.
Menzil, kamera, envanter ve saldırı mekaniği değişmez; sözleşme eşleşmezse durur.
`scripts/Build-ViewModelBridge.ps1` kaynak değişince bytecode'u yeniler;
`scripts/Test-ViewModel.py` yerel JAR/ASM ile dönüşümü test eder.

Trails en fazla 96 parçacık / 48 ayak izi tutar. Slab/merdiven yüzeyleri vanilla
collider raycast'inden gelir. Görünürlük kare başına 12 ray ve yaklaşık 200 ms
önbellekle bütçelidir; düşük FPS'de yenileme uzayabilir. Uzun karelerde toplu
emission yoktur. Oturum/teleport/disable izleri siler.

### NameProtect ve Sky

NameProtect yerel görünen adı değiştirir; hesap/UUID, sunucu adı ve gönderilen
mesajı değiştirmez. Alias 1–16 harf/rakam/alt çizgi, varsayılan `Protected`.
Tam isim sınırı ve stil parçaları korunur; önceden satırlara bölünmüş isimler
ve vanilla font kullanmayan üçüncü taraf çizimler kapsam dışıdır.
Vanilla font çizimi/ölçümü ile Target HUD/Nametag/ESP/Radar aynı filtreyi kullanır.
JVMTI dönüşümü kapanışta geri alınır, pasif Java yardımcıları kalabilir.

Sky renk ve gömülü panorama seçenekleri sunar; saat/hava/ışık vanilla kalır.
Sis, güncel terrain fog rengi/mesafesiyle eşleşir; alt yarı küre gerçek sis
rengini kullanır, doku satırı uzatılmaz. Sarma/zenith yumuşatma ve periyodik
türevler seam/mipmap çizgilerini azaltır. Aktif Iris shader paketi, ışığı olmayan
boyutlar veya su/lav/kar içindeki kamera panorama yolunu durdurur.
Başka modun sonradan değiştirdiği renk eski kayıtla ezilmez.
Fabric olayı/GLSL/JNI farkları [sürüm denetiminde](../targets/minecraft-26-port.md) belgelenir.
Kapanışta listener pasifleştirilir; Fabric kayıt silme API'si olmayan yolda pasif
listener kalabilir. Sky/NameProtect bytecode'u kaynak değişince
`scripts/Build-SkyBridge.ps1` / `scripts/Build-NameProtectBridge.ps1`
araçlarıyla yenilenir.
[Panorama kaynak ve indeksleri](../../assets/skies/README.md).

Kozmetik/efekt/overlay ayrıntıları için oyun içi görünüm, shader/resource-pack
uyumluluğu ve FPS ayrıca test edilmelidir. Eski bir DLL veya yalnızca offline
kontrol için verilmiş başarı kaydı yeni kaynak ağacının tamamını doğrulamaz.


## ArrayList filtrelemesi

- `watermark`, `arraylist`, `friends_manager`, `click_gui`, `notifications` ve `panic` (`Self Destruct`) oyun içi ArrayList'te gösterilmez.
