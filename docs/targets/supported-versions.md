# Desteklenen Minecraft sürümleri ve derleme hedefleri

OneStep aynı kaynak ağacından yedi tam Fabric sürümü için ayrı Windows x64 DLL üretir. Ana geliştirme hedefi 1.21.11'dir. DLL kendisi için derlendiği tam hedefi kabul eder.

Tam sürüm kabulü için ilgili Windows derlemesi ve gerçek oyun kontrolleri tamamlanmalıdır. [26.1.x port denetimi](minecraft-26-port.md) geçmiş SDK/JNI doğrulama kayıtlarını, [hibrit mimari](../architecture/hybrid-bridges.md) güncel Java köprülerini açıklar.

## Hedefler

| Fabric | DLL | Mapping / JVM |
| --- | --- | --- |
| 1.21.1 | `build/Onestep.dll` | Yarn 1.21.1+build.3 |
| 1.21.4 | `build/minecraft/1.21.4/Onestep.dll` | Yarn 1.21.4+build.8 |
| 1.21.8 | `build/minecraft/1.21.8/Onestep.dll` | Yarn 1.21.8+build.1 |
| 1.21.11 | `build/minecraft/1.21.11/Onestep.dll` | Yarn 1.21.11+build.6 |
| 26.1 | `build/minecraft/26.1/Onestep.dll` | Mojang adları, Java 25 |
| 26.1.1 | `build/minecraft/26.1.1/Onestep.dll` | Ortak 26.1 profili, Java 25 |
| 26.1.2 | `build/minecraft/26.1.2/Onestep.dll` | Ortak 26.1 profili, Java 25 |

26.1.x patch hedefleri ortak SDK yerleşimini kullanır. Ekim 2026 denetiminde iki patch JAR'ın 740 SDK/JNI kaydı ve 274 ilişkili sınıfı doğrulanmıştır. Bu sonuç tarihli audit kapsamına aittir.

## Derleme

```powershell
.\scripts\Build-Release.ps1 -MinecraftVersion 1.21.11 -SkipSign
.\scripts\Build-Release.ps1 -MinecraftVersion 26.1.2 -SkipSign
.\scripts\Build-Release.ps1 -AllMinecraftVersions -SkipSign
```

MSBuild doğrudan `/p:MinecraftVersion=1.21.8` alabilir. Debug ve Release ara derleme girdileri hedef sürüme göre ayrılır. Geçersiz hedef derleme hatası üretir.

## Mimari

- `src/platform/adapter/target_version.hpp`: hedef tanımları, sürüm ayrıştırma ve binary'nin sabit hedefi.
- `src/platform/adapter/bindings_profile.hpp`: sürüme göre değişen JNI isimleri/tipleri.
- `src/sdk/minecraft/common/`: ortak JNI erişim katmanı.
- `src/platform/adapter/game_adapter.*`: ortak oyun işlemleri ve sürüme özel crosshair sorguları.
- `src/platform/adapter/item_model.*`: eski baked model ve yeni item render state verilerinin native temsili.
- `src/platform/jni/member_id_cache.hpp`: JNI member ID'leri binding ve sahip sınıfa göre önbelleklenir.
- `src/bridge/`: oyun thread'i köprüleri ve dört JVMTI/ASM dönüştürücü.

## Java kaynakları

Java kaynakları değiştiğinde ilgili sınıfları yeniden derlemek gerekir. Kaynaklar Java 17 bytecode olarak paketlenir; ASM dönüştürücüleri Fabric'in runtime ASM sınıflarını kullanır.

```powershell
.\scripts\Build-GameBridge.ps1
.\scripts\Build-NameProtectBridge.ps1 -AsmClasspath 'C:\libs\asm.jar;C:\libs\asm-tree.jar'
```

Anchor hooks, Optimizer ve Xray için `Build-AnchorHooks.ps1`, `Build-OptimizerBridge.ps1` ve `Build-XrayBridge.ps1` betikleri kullanılır. Ayrıntılar [hibrit mimaride](../architecture/hybrid-bridges.md).

## Çevrimdışı doğrulama

```sh
python scripts/Test-Infrastructure.py
python scripts/Test-Offline.py --minecraft-version 1.21.11 --jobs 2
python scripts/Test-Offline.py --test minecraft_version --test sdk_mappings --minecraft-version 1.21.4 --jobs 2
python scripts/Test-Offline.py --test minecraft_version --test sdk_mappings --minecraft-version 1.21.8 --jobs 2
python scripts/Test-HybridBridge.py
```

`Test-MinecraftMappings.py --mapping-dir <cache>` yerel Yarn v2 JAR'larını (örneğin yarn-1.21.11.jar) kullanarak JNI isimleri ve descriptor'larını kontrol eder.

`Test-MinecraftBridges.py` güncel NameProtect kaynak ve gömülü sınıflarını gerçek istemci fixture'larıyla karşılaştırır. ASM 9.9 (core/tree/commons/analysis), JOML 1.10.8, eski hedefler için JDK 21+, 26.1.x için JDK 25+ gerekir.

```sh
python scripts/Test-MinecraftBridges.py --fixture-dir /path/to/client-cache --library-dir /path/to/test-libraries --java-home /path/to/jdk25
```

`--target 1.21.11` gibi hedefler tekrar edilebilir; varsayılan yedi hedefin kaynak ve gömülü sınıfları için 14 çalıştırmadır. Fixture dosya adları ve sürüm referansları [tarihsel 26.1.x denetiminde](minecraft-26-port.md) kayıtlıdır. İstemci JAR'ı, mapping ve test kitaplıkları depoya veya DLL'e dahil edilmez.

`tests/jni_owner_jvm_test.cpp` isteğe bağlı ayrı JVM testidir. JDK JVM kitaplığı ile linklenerek `-Xcheck:jni` altında farklı sahip sınıfların member ID'lerini denetler.

## Kabul durumu

| Hedef | Güncel kabul ihtiyacı |
| --- | --- |
| 1.21.11 | Ana hedef; önceki GrimUI kontrolleri ve yerel derleme başarılı olarak aktarılmıştır. Tam güncel paket ve gerçek oyun kabulü gerekir. |
| 1.21.1, 1.21.4, 1.21.8 | Tarihsel SDK ve derleme kayıtları mevcut; güncel oyun kabulü gerekir. |
| 26.1, 26.1.1, 26.1.2 | Tarihsel 740 SDK/JNI denetimi mevcut; güncel derleme ve oyun kabulü gerekir. |

Her tam hedefte menü/tuş girişleri, modül etkileşimleri, envanter ve slot işlemleri, dünya değişimi, HUD, NameProtect, Chams, resource pack ve kapanış test edilmelidir. Yanlış sürüm DLL'inin modüller ve hook'lar başlamadan reddedildiği doğrulanmalıdır.

Bugünkü katalog 51 kayıt içerirken ayar manifesti 50 ID içeriyor. Bu kaynak farkı [katalog belgesinde](../modules/overview.md) açıklanmıştır. Geçmiş PASS sayıları güncel çalışma ağacının test sonucu olarak kullanılmaz.

[Derleme ve önbellek](../architecture/build-and-cache.md)
