#pragma once
#include <stddef.h>
namespace Sonde::Menu {
struct Labels {const char* cz;const char* en;const char* detailCz;const char* detailEn;};
constexpr Labels Items[]={
    {"Prijem - jedna f","Single frequency RX","RS41 / FSK / ECC / GPS","RS41 / FSK / ECC / GPS"},
    {"Prijem - seznam","Channel list RX","Aktivni kanaly dokola","Cycle enabled channels"},
    {"Seznam frekvenci","Frequency list","16 kanalu / editace","16 channels / edit"},
    {"Vyhledavani","Spectrum scan","400-406 MHz","400-406 MHz"},
    {"Navigace","Hunt","Vzdalenost a azimut","Distance and bearing"},
    {"Offline mapa","Offline map","Poloha a trasa","Position and track"},
    {"Sila signalu","Signal","RSSI / dBm","RSSI / dBm"},
    {"Historie prijmu","Reception history","Poslednich 10 sond","Last 10 sondes"},
    {"Zaznam trasy / SD","Track log / SD","CSV / SD","CSV / SD"},
    {"Nastaveni","Settings","Polarita, ladeni","Polarity, tuning"}
};
constexpr size_t Count=sizeof(Items)/sizeof(Items[0]);
}
