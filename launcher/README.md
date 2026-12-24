# OneStep Launcher

Windows x64 için Java 21+ ve paketlenmiş JavaFX ile çalışır. Launcher dosyayı kurar ve doğrular. Oyunu başlatmaz veya çalışan bir sürece DLL yüklemez.

## Yerel önizleme

Proje kökünde önceden oluşturulmuş 1.21.11 test DLL'si gerekir. JDK 21+ ile launcher klasöründe çalıştırın.

```powershell
pwsh -File .\Build-Preview.ps1
java -jar build/libs/OneStepLauncher.jar
```

İlk derleme Gradle ve JavaFX bağımlılıklarını indirir. Önizleme kendi test anahtarını build altında üretir ve 1.21.11 test dosyasını JAR içine paketler. Tek başına JAR yeterlidir. Install client dosyayı %LOCALAPPDATA%\OneStep\Preview\1.21.11 altına kurar. Bu paket internette yeni sürüm aramaz. Yayın anahtarı olarak önizleme anahtarını kullanmayın.

## Canlı dağıtım

[Launcher 1.2.0](https://github.com/Zpensatvo3/Wolf-Client-main/releases/download/onestep-launcher/OneStepLauncher.jar) Windows x64 ve Java 21+ içindir. Önizleme ve 1.1.0 kullanıcılarının bu JAR'a bir kez geçmesi gerekir. İlk kurulum için Fabric 1.21.11 seçin ve Install client düğmesine basın. Etkin sürüm klasörü %LOCALAPPDATA%/OneStep/Client/1.21.11 dizinidir.

Launcher açılışta ve sürüm değişince seçili Fabric sürümünü denetler. Güncelleme ayarı varsayılan olarak açıktır. Ayar kapalıysa kullanıcı Update client ile onay verir. Üst çubuktaki bildirim Changelog sayfasını açar. Changelog ekranında Client ve Launcher ayrı sekmelerdir. Eski kartları açarak önceki sürümlerin notlarını okuyabilirsiniz. Her yayın önceki imzalı kaydı doğrular ve notlarını sıkıştırarak yeni kayda taşır. 64 KiB imzalı kayıt sınırı aşılırsa yayın durur, notlar silinmez. Çevrimdışı durumda son geçerli notlar cached etiketiyle gösterilir. İlk client sürümü 0.1.0 olarak etiketlendi. Fabric 1.21.11 oyun uyumluluğunu belirtir. Client ve launcher sürümleri birbirinden bağımsızdır.

## Sonraki DLL yayını

JDK 21+, PowerShell 7.4+, proje derleme araçları ve depoya yayın izni olan GitHub CLI oturumu gerekir. Launcher klasöründe release-notes.txt içeriğini yeni sürüm için düzenleyin. Her yayında benzersiz bir sürüm adı seçin. Örnek komut yeni bir release DLL derler ve herkese açık GitHub Releases sayfasına gönderir.

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File ./Publish-Client.ps1 -Version 0.1.1 -Game 1.21.11 -Build
```

-Build olmadan mevcut release DLL kullanılır. Farklı notlar için -Notes dosya.txt ekleyin. Sadece DLL dosyasını GitHub'a yüklemek yeterli değildir. Script yeni DLL'yi SHA-256 adıyla yükler, Ed25519 imzalı latest.bin kaydını değiştirir ve yayınlanan dosyayı geçici klasöre indirip doğrular. Yayınları eşzamanlı çalıştırmayın. Bilgisayar saati doğru olmalıdır. Geri dönüş için eski DLL'yi yeni bir yayın numarasıyla tekrar imzalayın. Önceki yerel dosya previous.dll olarak saklanır.

Üretim anahtarları %LOCALAPPDATA%/OneStep/Signing dizinindedir. production.key gizlidir. Şifreli çevrimdışı yedeğini saklayın ve bu dosyayı paylaşmayın. production.der açık anahtarı JAR'a gömülür. Önizleme anahtarı farklıdır. İmza sürüm kaydı ile DLL özetini kapsar, Windows Authenticode imzası değildir.

## Launcher güncellemesi yayınlama

Kullanıcının ilk indirdiği JAR kalıcı başlangıç dosyasıdır. İmzalı launcher güncellemeleri açılışta arka planda indirilir. Restart to update ile hemen veya aynı JAR tekrar açıldığında yeni sürüm çalışır. Yeni sürüm başlatılmadan önce imzalı kayıt, SHA-256 özeti ve JAR içindeki sürüm doğrulanır. Dosyalar %LOCALAPPDATA%/OneStep/launcher altında tutulur. Client otomatik güncelleme tercihi launcher güncellemelerinden bağımsızdır.

1. src/main/resources/launcher-version.txt içindeki numarayı artırın. Örneğin 1.2.0 sonrasında 1.2.1 kullanın.
2. launcher-notes.txt içindeki sürümü ve değişiklikleri güncelleyin.
3. Launcher klasöründe şu komutu çalıştırın.

```powershell
pwsh -NoProfile -ExecutionPolicy Bypass -File ./Publish-Launcher.ps1
```

Bu komut yeni JAR'ı derler, test eder, imzalı kaydı hazırlar ve GitHub Releases üzerinden yayınlar. Yeni kullanıcıların indirme bağlantısı aynı kalır. Son olarak hem güncelleme paketi hem herkese açık indirme dosyası doğrulanır. Yayın kopyası build/production/<sürüm>/OneStepLauncher.jar altındadır. Yalnızca JAR yüklemek imzalı güncelleme kaydını değiştirmez. Eski JAR dosyalarını GitHub'dan kaldırmayın.

## Kontroller

```powershell
.\gradlew.bat verifyUpdates verifyLauncher
java '-Dpreview=build/home.png' -jar build/libs/OneStepLauncher.jar
```

Testler geçici dosyalarla çalışır. Önizleme ekran görüntüsü alıp kapanır.
