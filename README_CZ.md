# OK5TVR – LoRa APRS & Radiosonde Terminal

**Česky** | [English](README.md)

Multifunkční radioamatérský terminál pro klasickou desku Waveshare ESP32-Touch-LCD-3.5 (ESP32-D0WDR2-V3, nikoliv ESP32-S3), modul Ai-Thinker RA-02/SX1278 a GPS+BDS ATGM336H.

**Vývojová verze: 2.15.0-dev (varianta A).** [Podporované protokoly RF čidel](docs/RF_TH_PROTOCOLS.md).

> [!IMPORTANT]
> **Od v2.13.2 je nutná varianta A.** Při vypnutém napájení přesuňte RESET RA-02 (pad 4) z GPIO32 na E3/EXIO3 (J6 podle schématu pin 15). Pro příjem OOK připojte DIO2 (pad 7) na GPIO32 (pin 13). RESET a DIO2 nikdy nespojujte. GPIO17 ponechte nezapojený. Po připojení DIO2 nesmí být spuštěn ani nahrán firmware před 2.13.0 s RESET na GPIO32. Při prvním USB upgradu nechte DIO2 odpojený, připojte jej až po nahrání nové verze a vypnutí napájení. Řiďte se označením signálů na desce; čísla J6 jsou podle schématu rev. 1.1.

## Funkce hlavní větve

- LoRa APRS příjem a vysílání, tracker SmartBeaconing, APRS zprávy, DIGI a jednosměrná RF → APRS-IS iGate.
- Seznam přijatých stanic, APRS meteostanice, offline mapa, GPS navigace a záznam trasy.
- Experimentální příjem RS41 podle rdzTTGOsonde, ruční ladění, spektrální skener 400–406 MHz s kurzorem a ověřením vybrané frekvence.
- RF teploměry 433,920 MHz, 19 skupin protokolů přes DIO2/GPIO32, až 24 čidel.
- Volitelný QMC5883P, kalibrace a navigace k APRS stanicím a sondám.
- Seznam frekvencí RS41 a historie 10 detekcí.
- Vertikální dotykové rozhraní 320 × 480 a česká i anglická lokalizace, diagnostika a Web OTA.

Příjem radiosond je ve vývoji; RA-02 má deklarovaný rozsah 410–525 MHz a skutečnou citlivost pod 410 MHz nelze zaručit. LoRa APRS, příjem sond a teploměrů sdílejí jeden rádiový čip a nelze je provozovat současně. Podrobnosti viz [RDZ RS41](docs/RDZ_RS41.md).

## SSTV Robot36 a aktualizace přes VS Code

Ve VS Code s rozšířením PlatformIO IDE otevřete složku s `platformio.ini`. Pro první přechod na vývojovou větev spusťte v terminálu projektu:

```powershell
git fetch origin
git switch feature/sstv-robot36-rs41
git pull --ff-only
```

Připojte Waveshare datovým USB kabelem. V panelu PlatformIO vyberte **Project Tasks → waveshare-esp32-release → General → Upload**. Po dokončení otevřete **Monitor** (115200 baudů).

V menu vyberte **SSTV → Příjem**. Klepnutím na frekvenci otevřete číselnou klávesnici s volbou kroku. Tlačítkem vedle frekvence před příjmem přepínejte mezi Auto, Robot36, Robot72, Martin M1/M2, Scottie S1/S2 a režimy PD. Volba zůstane uložená i po restartu. Stiskněte **START**. Výchozí ladění je 433,400 MHz, krok je 12,5 kHz. Pro zkoušku nastavte UV-K1 na stejnou simplexní frekvenci v analogové FM. Zaklíčujte před spuštěním zvuku Robot36 a držte PTT až do konce. Režim Auto vyžaduje platnou hlavičku VIS. Při ruční volbě stačí řádková synchronizace. Na displeji uvidíte postup po řádcích, počet hotových obrázků (RX) a vynechaných vzorků (ztr.). Při STOP nebo odchodu z obrazovky se obnoví LoRa APRS.

RA-02 dodává vzorky demodulované FM přes SPI. Tlačítko **A+ / A-** přepíná automatické ukládání, **SD** uloží hotový obrázek. Po zastavení příjmu můžete přejít přímo na **Vysílání** nebo otevřít **Průzkumník** s historií příjmu a složkou SD / TX. V části **Testy** najdete i bez karty barevné pruhy, stupně šedi a mřížku s kruhem. Klepnutím zobrazíte náhled. Tlačítko **Do TX** připraví obrázek bez spuštění vysílání. Soubory BMP v `/SSTV/RX` mají původní rozlišení podle tabulky. Náhled se vejde do 320 × 240 při zachování poměru stran. Po opuštění obrazovky se obraz v PSRAM uvolní. Metodu vzorkování FEI popisuje [experiment FLN1021](https://github.com/jgromes/RadioLib/discussions/1445). Opravu synchronizace RS41 popisuje [diagnostika RS41](docs/RDZ_RS41.md).

**Výpadky Robot36.** Po ustálení synchronizace přijímač překlene až 11 chybějících řádkových impulzů. Při mezeře ve vzorkování do jedné sekundy může chybějící pixely převzít z předchozího řádku stejné parity. V obrazu se tak může krátce opakovat část scény. Při ztrátě synchronizace hledejte v sériovém monitoru (115200 baudů) záznam `SSTV R36 lost`. Pole `row` uvádí počet dokončených řádků, `reason=samples` dlouhý výpadek vzorkování a `reason=sync` ztrátu řádkové synchronizace. Hodnoty `gap` a `total_missing` jsou počty vzorků při 6250 Hz.

| Režim příjmu | VIS | BMP |
| --- | --- | --- |
| Robot36 / Robot72 | 8 / 12 | 320 × 240 |
| Martin M1 / M2 | 44 / 40 | 320 × 256 |
| Scottie S1 / S2 | 60 / 56 | 320 × 256 |
| PD50 / PD90 | 93 / 99 | 320 × 256 |
| PD120 / PD180 / PD240 | 95 / 96 / 97 | 640 × 496 |
| PD160 | 98 | 512 × 400 |
| PD290 | 94 | 800 × 616 |

**Průzkumník → Historie** zobrazuje uložené BMP z `/SSTV/RX` po třech náhledech. Listujte tlačítky **Novější** a **Starší**. Snímky s časem UTC jsou seřazené od nejnovějšího. Soubory bez platného času následují podle doby od zapnutí, která se při restartu vynuluje. Pokud je automatické ukládání vypnuté, přijatý snímek uložte tlačítkem **SD**.

**CQ, QSL a 73** v editoru nahradí rozepsaný text upravitelnou šablonou. Doplní volací znak z nastavení bez APRS přípony, šestimístný lokátor Maidenhead z platné GPS polohy a čas UTC. Nedostupná poloha nebo čas se vynechá. **CALL**, **GPS** a **UTC** vloží jednotlivé údaje na pozici kurzoru. Hodnoty odpovídají okamžiku vložení. Před vysíláním zkontrolujte, zda chcete sdílet polohu.

### Textový editor SSTV

Na záložce **Vysílání** stiskněte **Text**. Napište až 64 znaků a potvrďte klávesu ✓. Klepněte na obrázek v místě, kde má text začínat. V horním řádku můžete přepínat velikost písma (14, 18, 22, 28, 30, 36 nebo 42 px), styl (Standard, Tučné, Kurzíva) a podklad (obrázek, černá, modrá nebo bílá). Pod ním vyberte jednu z osmi barev. Bez načteného obrázku se nabídne jednobarevný podklad.

**Použít** přenese výsledek do náhledu TX bez vysílání. **SD** jej také uloží jako nový BMP 320 × 240 do `/SSTV/TX`. Přes **Text** můžete přidat další nápis. **Zrušit** zahodí aktuální změnu, **Původní** odstraní všechny úpravy. Původní soubor zůstává beze změny. Neuložené úpravy se ztratí při načtení dalšího snímku nebo odchodu ze SSTV.

### Experimentální vysílání Robot36

Vyžaduje zapojení A s DIO2 na GPIO32 a RESET na E3. Na záložce **Vysílání** použijte hotový snímek nebo přes **Obrázky** otevřete průzkumník. Do `/SSTV/TX` můžete nahrát vlastní nekomprimované 24bitové BMP s hlavičkou 54 bajtů, řádky odspodu a rozlišením z tabulky. Zkontrolujte zobrazenou frekvenci a podržte tlačítko **Držet TX 36**. Terminál jednou odvysílá náhled 320 × 240 včetně VIS za 36,91 s. Zelená čára v náhledu sleduje vysílaný řádek. V záhlaví uvidíte procenta i počet řádků. Tlačítka STOP a Zpět vysílání přeruší. Poté se obnoví APRS.

SX1278 pracuje v přímém režimu FSK s obdélníkovým signálem na DIO2 a nastaveným výkonem +2 dBm. Kodér je ověřený softwarově. Před vysíláním do antény ověřte modulaci a šířku pásma na umělé zátěži. Vysílejte pouze na povolené frekvenci v rámci svého oprávnění.

## Hardware a zapojení

- Waveshare ESP32-Touch-LCD-3.5: 16 MB Flash, 2 MB PSRAM, ST7796, FT6336, microSD, AXP2101 a PCF85063.
- Ai-Thinker RA-02/SX1278, anténa 433 MHz.
- GPS+BDS ATGM336H, externí anténa GPS.

![Schéma zapojení a pinout](docs/images/wiring-cs.svg)

[Plná velikost](docs/images/wiring-cs.svg) | [Podrobný český návod](wiki/Hardware-and-Wiring-CZ.md) | [English hardware guide](wiki/Hardware-and-Wiring.md)

### RA-02

| RA-02 pin | Signál | Waveshare J6 | ESP32 GPIO |
|---:|---|---:|---|
| 12 | SCK | 7 | GPIO14 |
| 13 | MISO | 5 | GPIO13 |
| 14 | MOSI | 9 | GPIO26 |
| 15 | NSS / CS | 11 | GPIO33 |
| 4 | RESET | 15 | E3 / EXIO3 (TCA9554) |
| 7 | DIO2 (OOK DATA) | 13 | GPIO32 |
| 5 | DIO0 | 6 | GPIO2 |
| 3 | 3V3 | 31 nebo 32 | 3,3 V |
| 1, 2, 9, 16 | GND | 3, 4, 29 nebo 30 | GND |
| 6, 8, 10, 11 | DIO1, DIO3–DIO5 | nezapojeno | — |

### GPS ATGM336H

| ATGM336H | Waveshare J6 | ESP32 |
|---|---|---|
| TXD | pin 8 | GPIO4 (UART2 RX) |
| VCC | pin 31 nebo 32 | 3,3 V |
| GND | pin 3, 4, 29 nebo 30 | společná GND |
| RXD / PPS (je-li vyveden) | nezapojeno | — |

### Volitelný QMC5883P (I²C 0x2C)

| QMC5883P (volitelný) | Označení J6 | Pin dle schématu |
|---|---|---|
| VCC | 3V3 | 31 nebo 32 |
| GND | GND | 3, 4, 29 nebo 30 |
| SDA | SDA / GPIO21 | 27 |
| SCL | SCL / GPIO22 | 25 |

QMC5883P je volitelný: terminál startuje i bez něj, APRS, RS41, OOK a ostatní služby zůstávají dostupné. Na příslušných obrazovkách se chybějící senzor zkouší detekovat každých 5 sekund. Navigace používá platný kalibrovaný MAG kurz, jinak platný GPS kurz za pohybu (od 4 km/h, přepnutí zpět pod 2,5 km/h), jinak sever nahoře. Zkrat nebo blokování společné I²C vadným modulem je samostatná elektrická závada. DIO2 je volitelný při použití pouze APRS/RS41.

**Všechny externí moduly jsou napájeny z 3,3 V.** Nepřipojujte 5 V k RA-02. Připojte společnou zem; vývody GPS identifikujte podle potisku nosného modulu. Před vysíláním připojte anténu, u RA-02 doplňte blokovací kondenzátory a podle potřeby pull-down 10 kΩ na GPIO2. I2S audio ponechte vypnuté.

## RF teploměry

Otevřete RF teplomery a stiskněte SPUSTIT. Po zastavení nebo odchodu z obrazovky se obnoví APRS. Diagnostika E/P/S/F/M/OK/LOST, výchozí FLOOR 12. [Podrobný postup](docs/HARDWARE_VARIANT_A.md) · [Kalibrace kompasu](docs/COMPASS_QMC5883P.md).

## POCSAG a DAPNET

Vývojová verze 2.14.0-dev přidává příjem POCSAG na 439,9875 MHz a odesílání
zpráv do DAPNETu přes Wi-Fi. [Zapojení a obsluha](docs/POCSAG_DAPNET.md).

## Instalace

Otevřete složku s `platformio.ini` v PlatformIO a použijte:

```powershell
pio run -e waveshare-esp32-release
pio run -e waveshare-esp32-release -t upload
pio device monitor -b 115200
```

Při přechodu ze staršího projektu pro ESP32-S3 odstraňte složku `.pio`. Při přechodu ze starého jednoslotového rozložení použijte nejprve kompletní USB upload, aby se nahrála také tabulka oddílů.

V Nastavení zadejte volací značku, výchozí polohu a zvolte jazyk. Evropský výchozí profil LoRa APRS: 433,775 MHz, BW 125 kHz, SF12, CR 4/5, výkon 17 dBm. Vysílejte pouze v souladu s oprávněním a místními pravidly.

## Dokumentace

[České zapojení](wiki/Hardware-and-Wiring-CZ.md) · [English user manual](wiki/Home.md) · [Historie změn](CHANGELOG.md)

73 de OK5TVR
