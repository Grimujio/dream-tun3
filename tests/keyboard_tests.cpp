#include "tt/app/keyboard.hpp"
#include <stdexcept>
#include <iostream>
int main(){
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Keyboard mapping mismatch");};
    for(auto entry:{std::pair<unsigned,unsigned>{'J',64},{'K',16},{'L',32},{'1',128},{'N',128},{0x61,128},{13,64},{27,16},{'W',1},{'A',4}})
        check(tt::KeyboardBindings::buttons([&](int key){return unsigned(key)==entry.first;})==entry.second);
    for(unsigned old:{'B','C','X','Z'})check(!tt::KeyboardBindings::buttons([&](int key){return unsigned(key)==old;}));
    check(tt::KeyboardBindings::titleConfirm('J')&&tt::KeyboardBindings::titleConfirm('L'));
    check(tt::KeyboardBindings::titleCancel('K')&&!tt::KeyboardBindings::titleConfirm('K'));
    std::cout<<"Keyboard mappings passed\n";
}
