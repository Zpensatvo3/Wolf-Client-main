# Görseller ve HUD

### ESP, Chams ve hedef bilgisi

Player ESP kendi Max Distance ayarını kullanır (16–256 blok, varsayılan 128). Chams, Storage ESP, Block ESP ve Nametag için yüklenmiş dünya verileri esas alınır.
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

### HUD editörü

Watermark, ArrayList, FPS/BPS ve Coordinates taşınabilir, ölçeklenebilir ve gizlenebilir. Düzen yalnızca oturum boyunca korunur.

### NameProtect

NameProtect yerel görünen adı değiştirir; hesap/UUID, sunucu adı ve gönderilen
mesajı değiştirmez. Alias 1–16 harf/rakam/alt çizgi, varsayılan `Protected`.
Tam isim sınırı ve stil parçaları korunur; önceden satırlara bölünmüş isimler
ve vanilla font kullanmayan üçüncü taraf çizimler kapsam dışıdır.
Vanilla font çizimi/ölçümü ile Nametag/ESP/Radar aynı filtreyi kullanır.
JVMTI dönüşümü kapanışta geri alınır, pasif Java yardımcıları kalabilir.

## ArrayList filtrelemesi

- `watermark`, `arraylist`, `friends_manager`, `click_gui`, `notifications` ve `panic` (`Self Destruct`) oyun içi ArrayList'te gösterilmez.

## Ek görsel modüller

- Xray seçilen blokların görünümünü değiştirir; ayrı Xray Java bridge/transformer kullanır.
- Optimizer fire/water overlay ve totem görseli gibi performans/görünüm ayarları ile ayrı Java dönüştürücüyü kullanır.
- Trajectories atılan eşyanın tahmini yolunu, Freecam bağımsız yerel kamerayı gösterir.
- Full Bright Gamma ve Night Vision modlarını sunar.
- ArrayList ölçek, arka plan opaklığı, metin gölgesi ve tuş etiketleri içerir. Eski neon bar alanları profil uyumluluğu için gizlidir.

Sky, View Model, Ambience, Glint, Cape, Wings, China Hat, Hit Particles, Jump Circles, Trails, Block Highlight, Potion HUD, Target HUD ve Spotify HUD güncel katalogda bulunmaz. HUD editörü ve menü renkleri için [GrimUI rehberine](../architecture/grim-ui.md) bak.
