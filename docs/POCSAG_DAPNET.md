# POCSAG / DAPNET

Firmware 2.14.1-dev, Waveshare ESP32-Touch-LCD-3.5 and SX1278/RA-02.
[CZ wiring](images/wiring-cs.svg) · [EN wiring](images/wiring-en.svg)

## Příjem POCSAG

Použijte zapojení varianty A. RA-02 RESET je na J6 E3, DIO2/DATA na
GPIO32. Režim používá 2-FSK, 439,9875 MHz a 1200 Bd. V menu vyberte
**POCSAG / DAPNET → Příjem POCSAG → Spustit**. Vyplňte vlastní číslo
RIC a stiskněte **Filtr**. Prázdné pole zobrazí všechny dekódované RIC.
Změna filtru vymaže dosavadní seznam. Terminál zobrazuje posledních
deset zpráv v RAM.

Dekodér zkouší obě polarity, opravuje až dvě chyby BCH v jednom slově a
zobrazuje numerické, alfanumerické i tónové výzvy. Diagnostika uvádí počet
rozpoznaných dávek, opravených slov, neplatných slov a ztracených hran.
SX1278 poslouchá vždy v jednom režimu. Při zastavení příjmu POCSAG nebo
odchodu z obrazovky se obnoví APRS. Na kartě DAPNET zůstane spuštěný
příjem POCSAG aktivní. K dispozici je výchozí DAPNET kanál 1200 Bd.

## Odeslání přes DAPNET

Použijte již založený osobní účet DAPNET. Pro příjem POCSAG není
přihlášení ani registrace vysílače potřeba.

1. V **DIGI / iGate** uložte SSID a heslo Wi-Fi s přístupem k internetu.
   Samotnou iGate můžete nechat vypnutou.
2. Na kartě **DAPNET** vyplňte účet DAPNET, jeho heslo, volací značku
   příjemce a přesný název skupiny vysílačů z DAPNETu. Pro první pokus
   použijte vlastní registrovanou značku a skupinu, která pokrývá vaše QTH.
3. Zadejte zprávu do 80 znaků ASCII a stiskněte **Odeslat do DAPNETu**.
   Heslo se neukládá. Aplikace jej po pokusu odstraní z formuláře
   i požadavku.
4. Výsledek **DAPNET zprávu přijal** znamená úspěch HTTP, příjem lze ověřit
   v kartě POCSAG nebo na samostatném pageru. Terminál odesílá přes
   HTTPS. Rádiovou zprávu vysílají vybrané uzly DAPNETu.

Při chybě spojení se požadavek automaticky neopakuje. Pro ověření
certifikátu je potřeba platný čas z RTC/GPS nebo NTP.

## English

Use [variant A wiring](HARDWARE_VARIANT_A.md), with RA-02 RESET on J6 E3
and DIO2/DATA on GPIO32. Open **POCSAG / DAPNET → POCSAG RX → Start** to
receive 2-FSK at 439.9875 MHz, 1200 Bd. Enter a RIC and apply **Filter**,
or leave it blank to display every decoded RIC. Applying a different
filter clears the list. The most recent ten pages are kept in RAM.

To send, save Internet-connected Wi-Fi credentials in **DIGI / iGate**.
In **DAPNET**, enter your DAPNET account, password, destination callsign,
transmitter group, and an ASCII message of up to 80 characters. Sending
uses authenticated HTTPS and does not need APRS-IS. The password is not
persisted. An HTTP success means the network accepted the request. The
selected DAPNET transmitters handle RF delivery.

The shared SX1278 pauses APRS while POCSAG is listening. Stopping POCSAG
or leaving the paging screen resumes APRS. Switching between paging tabs
keeps active POCSAG reception.

[ITU-R M.584-2](https://www.itu.int/rec/R-REC-M.584-2-199711-I/en) ·
[DAPNET call API](https://hampager.de/dokuwiki/doku.php?id=dapnetapisendcall)
