#include "menu_card_geometry.h"
#include <cassert>
int main(){using namespace Ui::MenuGeometry;assert(valid(54));assert(valid(46));assert(5*54+4*6<=300);assert(7*46+6*2<=336);assert(92+300<=412);assert(50+340+18<=412);}
