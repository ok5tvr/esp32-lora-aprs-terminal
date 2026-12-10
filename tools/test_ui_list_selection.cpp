#include "ui_list_selection.h"
#include <cassert>
using namespace Ui::ListSelection;
struct Row {unsigned char kind;const char* name;int value;};
static Key keyOf(const Row& r){return makeKey(r.kind,r.name);}
int main(){
    Selection<3> s;
    Row first[]={{0,"OK1AAA",1},{0,"OK2BBB",2},{1,"OK1AAA",3}};
    assert(!s.select(0)&&!s.move(1)&&s.resolve(first,3,keyOf)==nullptr);
    s.sync(first,3,keyOf);assert(s.count==3&&s.index==0);
    assert(s.select(1)&&!s.select(3));
    Row reordered[]={{0,"OK2BBB",20},{1,"OK1AAA",30},{0,"OK1AAA",10}};
    const Row* target=s.resolve(reordered,3,keyOf);assert(target==&reordered[0]&&target->value==20);
    s.sync(reordered,3,keyOf);assert(s.index==0);
    assert(s.move(-1)&&s.index==2);assert(s.move(1)&&s.index==0);
    assert(s.select(1));
    Row removed[]={{0,"OK1AAA",100},{0,"OK2BBB",200}};
    assert(s.resolve(removed,2,keyOf)==nullptr);
    s.sync(removed,2,keyOf);assert(s.index==0);
    s.sync(removed,0,keyOf);assert(!s.move(1)&&!s.select(0)&&s.resolve(removed,2,keyOf)==nullptr);
}
