#include "sonde_menu_labels.h"
#include <cassert>
#include <cstring>
int main(){
    using namespace Sonde::Menu;
    static_assert(Count==10);
    for(const auto& item:Items){assert(item.cz[0]&&item.en[0]&&item.detailCz[0]&&item.detailEn[0]);}
    assert(!std::strcmp(Items[0].cz,"Prijem - jedna f")&&!std::strcmp(Items[0].en,"Single frequency RX"));
    assert(!std::strcmp(Items[1].cz,"Prijem - seznam")&&!std::strcmp(Items[1].en,"Channel list RX"));
    assert(!std::strcmp(Items[2].cz,"Seznam frekvenci")&&!std::strcmp(Items[2].en,"Frequency list"));
    assert(!std::strcmp(Items[7].cz,"Historie prijmu")&&!std::strcmp(Items[7].en,"Reception history"));
}
