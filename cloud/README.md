# OneStep Cloud

OneStep Sync, özel configleri, arkadaşları ve tuş profillerini hesapta saklar. İstemci giriş yaptıktan sonra veriyi belleğe yükler ve 30 saniyeden bir değişiklikleri kontrol eder. Kaydetme, silme ve içe aktarma sunucu onayıyla tamamlanır.

## Hesap ve kurtarma

1. Configs sayfasında Cloud hesabını aç (Import Config düğmesine sağ tıklayarak da erişilir).
2. Yeni hesap oluştur veya 64 karakterlik **Recovery code** ile Sign in yap.
3. Kurtarma kodunu güvenli ve özel bir yerde sakla. Bu kod hesap üzerinde tam okuma/yazma yetkisi verir.
4. Account > Sign out oturumun verilerini bellekten temizler. Eski kodu kaybetmeden hesap değiştir.

Kurtarma kodu yalnızca oturum sırasında bellekte tutulur. Parola sıfırlama bulunmaz; aynı kurtarma kodu ile giriş eski cihazların erişimini iptal etmez. Kimlik doğrulama, HTTPS üzerinden SHA256("OneStep:access:v1:" + seed) değerini gönderir. Worker bu bearer değerinin hash'ini D1 hesap anahtarı olarak kullanır. Veriler uçtan uca şifreli değildir.

## Özel profiller ve topluluk

| İşlem | Sonuç |
| --- | --- |
| My Configs | Özel kaydedilmiş profilleri görüntüle, güncelle, yükle veya sil. |
| Favourite Configs | Favori olarak işaretlenmiş profilleri görüntüle. |
| Public Configs | Toplulukta listelenen profilleri bul ve içe aktar. |
| Code only | 32 karakterli paylaşım kodu üretir; varsa topluluk listesinden çıkarır. |
| Publish to Community | Profili herkese açık listede gösterir ve önceki paylaşım bağlantısını değiştirir. |
| Stop sharing | Kodun ve topluluk kaydının gelecekteki erişimini kapatır. |
| Import a copy | Bağımsız özel kopya kaydeder; uygulamak için ayrıca Load kullanılır. |

Paylaşım adı, açıklamayı ve modül ayarlarını içerir. Özel arkadaş listesi ve kişisel tuş atamaları paylaşılmaz. Profil değişikliği veya silme başarılı şekilde eşitlendiğinde önceki paylaşım kodu geçersiz olur. Önceden içe aktarılmış kopyalar bağımsız kalır.

## Yerel durum

Tuş değişiklikleri oturumda bellekte bekleyip tekrar eşitlenebilir. Profil, arkadaş ve tuşlar disk yerine bulutta saklanır. Tema, HUD yerleşimi ve UI tercihleri oturumluktur. Eski disk tabanlı istemciler aynı hesapla kullanılacaksa yerel kopyalar oluşturabilir.

## Worker geliştirme ve doğrulama

`cloudflare.config.ts` izole `onestep-sync` D1 kaynağını ve rate limit binding'lerini tanımlar. `worker.mjs` API, `test.mjs` SQLite bellekte testler, `migrations/0001...` hesap temel şeması, `migrations/0002_community.sql` topluluk şemasıdır. 0002, 0001 sonrasında uygulanır. Var olan kodlar topluluk listesine kendiliğinden eklenmez.

```sh
cd cloud
npm ci
npm test
npx cf deploy --dry-run
```

Node 24.x (24.22+) kullanılır. Dry-run paketleme ve binding kontrolleri için kullanılabilir.

İstemci entegrasyonu için depo kökünde LLVM MinGW ile isteğe bağlı smoke testi:

```sh
g++ -std=c++20 tests/cloud_smoke.cpp src/configs/configs.cpp -lcrypt32 -lbcrypt -lwinhttp -o build/cloud-smoke.exe
build/cloud-smoke.exe --live NEW_TEMP_DIRECTORY
```

Canlı smoke mevcut olmayan geçici dizin ister, yalnız sentetik profiller oluşturur, başarılı olduğunda boş test hesabı bırakır ve kimlik doğrulama bilgilerini yazdırmaz. Oyun içi UI/JNI kabulü ayrı yapılır.
