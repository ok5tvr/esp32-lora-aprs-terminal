# RF teploměry / RF thermometers · 2.13.3-dev

Příjem na **433,920 MHz**, OOK, SX1278 DIO2 na GPIO32 podle [varianty A](HARDWARE_VARIANT_A.md).
Na obrazovce **RF teploměry** se u každého čidla zobrazuje skupina protokolu,
ID, teplota, vlhkost, stav baterie a stáří záznamu. Kanál, vlhkost a baterie
se zobrazí podle údajů dostupných v protokolu. Jeden seznam pojme 24 čidel.

The RF thermometers screen shows the protocol, ID, temperature, humidity,
battery status, and age of the last reading. Channel, humidity and battery
depend on the protocol. The list holds the last 24 sensors.

| Modulace / Modulation | Skupiny protokolů / Protocol groups |
|---|---|
| OOK PPM, přibližně / approx. 1000/2000 µs | Rubicson, Nexus |
| OOK PPM, přibližně / approx. 2000/4000 µs | Auriol AHFL, Esperanza/Kedsum, inFactory, Vauno, Technoline TX960/Acurite 606TX, Bresser ST1005H, GT-WT-02, Alecto V1, TFA Twin Plus, Prologue |
| OOK PPM 576/1536 µs | Auriol AFW 2 A1 |
| OOK PWM 208/417 µs | La Crosse TX141TH-Bv2 |
| OOK PWM 250/500 µs | Bresser 3CH |
| OOK PWM 252/612 µs | Auriol HG02832, GT-WT-03 |
| OOK PWM 280/796 µs | EMOS E6016/E6018 |
| OOK PWM 550/1400 µs | La Crosse TX3/TX4/TX6U/TX7U (teplota / temperature) |

Tabulka se vztahuje na OOK teplotní a vlhkostní telegramy odpovídající
skupinám, které dekóduje Temp 433. Například u Alecto V1 jde o teplotu
a vlhkost. Čítač **?** (UNK na sériové lince) uvádí záchyty, v nichž dekodér
našel kandidáta na rámec, ale žádný protokol jej nepotvrdil. Může jít i o
rušení nebo poškozený rámec.

The decoder recognizes temperature/humidity packets from the listed OOK
groups. The **?** counter (UNK on serial) counts bursts containing frame
candidates for which no decoder reported a reading. Noise or a corrupted
frame can also increment this counter.

Všech osm skupin časování a 19 skupin protokolů pokrývají syntetické testy
hran s oběma polaritami. Příjem jednotlivých modelů na fyzickém terminálu
zbývá ověřit. Protokoly a kontrolní součty vycházejí z [Temp 433](https://github.com/Maciekbac/temp433/tree/222554c).
Převzaté tabulky jsou pod [Apache 2.0](licenses/temp433-Apache-2.0.txt),
viz také [NOTICE](licenses/temp433-NOTICE.txt).
