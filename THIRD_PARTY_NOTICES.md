# OneStep — Üçüncü taraf bildirimleri

Bu belge projede kullanılan üçüncü taraf görsel kaynakları ve kütüphaneleri
listeler. Tam lisans metinleri, ilgili kaynak dosyalarında veya aşağıdaki yerel
lisans dosyalarında bulunur.

- Menü ve yükleme simgesi: [Bootstrap Icons – Lightning Charge Fill](https://icons.getbootstrap.com/icons/lightning-charge-fill/), [MIT](assets/icons/LICENSE-Bootstrap-Icons.txt).

## İkonlar

| Kaynak | Üretici | Lisans / bildirim |
| --- | --- | --- |
| Spartan Helmet | redempticon / Flaticon | Önceki proje bildirimine göre ücretsiz kullanımda kaynak atfı gerekir. |
| Fluent System Icons: People, Desktop, Toolbox, Eye, Folder, Settings | Microsoft | MIT |

Kaynak bağlantıları:

- Spartan Helmet: https://www.flaticon.com/free-icon/spartan_11280819
- Fluent System Icons: https://github.com/microsoft/fluentui-system-icons

## Fontlar

| Font | Kaynak | Yerel lisans metni |
| --- | --- | --- |
| Roboto SemiBold / Bold (600, 700) | [Roboto Project Authors](https://github.com/google/fonts/tree/main/ofl/roboto) | [OFL-Roboto.txt](assets/fonts/OFL-Roboto.txt) |
| Inter Text / SemiBold | Inter Project Authors | [OFL-Inter.txt](assets/fonts/OFL-Inter.txt) |
| Google Sans SemiBold / Bold (depoda bulunan eski font) | Google Fonts | [OFL-Google-Sans.txt](assets/fonts/OFL-Google-Sans.txt) |
| Montserrat SemiBold / Bold | The Montserrat Project Authors | [OFL-Montserrat.txt](assets/fonts/OFL-Montserrat.txt) |
| Font Awesome Free Solid | Fonticons, Inc. | [LICENSE-Font-Awesome.txt](assets/fonts/LICENSE-Font-Awesome.txt) |

Depodaki bu font dosyaları için SIL Open Font License 1.1 metinleri bulunur.
Font Awesome'ın font dosyaları OFL kapsamındadır; SVG/JS ikon lisansı ayrıdır
ve aynı dosya içinde açıklanır.

- Inter: https://rsms.me/inter/
- Google Sans: https://fonts.google.com/specimen/Google+Sans
- Montserrat: https://github.com/googlefonts/montserrat
- Font Awesome: https://fontawesome.com/license/free

## Kaynak kütüphaneleri

- Dear ImGui: https://github.com/ocornut/imgui — MIT.
- MinHook: https://github.com/TsudaKageyu/minhook — BSD 2-Clause;
  telif ve koşullar `include/minhook/MinHook.h` içinde bulunur.
- GLM: https://github.com/g-truc/glm — MIT veya Happy Bunny;
  tam metin: [copying.txt](include/glm/copying.txt).

Bu özet tam lisans metinlerinin yerine geçmez. Dağıtım sırasında kullanılan
bağımlılıkların lisans ve telif bildirimleri de korunmalıdır.

## Hibrit mimari için incelenen yerel referans

Kullanıcının sağladığı `6vb8h8/VapeV4.21-main` recovery/decompile projesi,
native/Java sorumluluk ayrımı ve yaşam döngüsü fikri için incelendi. Kod,
algoritma veya asset kopyalanmadı; yeni GameBridge özgün OneStep uygulamasıdır.
Referansın CC0 bildirimi üçüncü taraf haklarını kapsamaz. İncelenen dosyalar,
yararlanılan noktalar ve sınırlar: [Hibrit geçiş](docs/architecture/hybrid-bridges.md).
