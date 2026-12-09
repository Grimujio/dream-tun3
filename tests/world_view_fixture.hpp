#pragma once
#include <fstream>

namespace tt::test {
// Shared scene input construction for render behavior checks.
inline Scene worldScene(const Json& input,const fs::path& root){
    Scene scene;
    if(input.contains("scene")){scene.load(ResourceBundle(root),"assets/scenes/"+input.at("scene").get<std::string>());return scene;}
    scene.width=10;scene.height=7;scene.layout.assign(70,0);scene.attributes.assign(70,0);
    scene.blocks.resize(32);
    scene.tiles.resize(128);
    for(unsigned i=0;i<16;++i){
        unsigned attr=512+(i%4);
        if(input.value("priority",false) && i%3)attr|=0x8000;
        if(i&1)attr|=0x800;
        if(i&2)attr|=0x1000;
        attr|=(i%4)<<13;scene.blocks[i*2]=uint8_t(attr>>8);scene.blocks[i*2+1]=uint8_t(attr);
    }
    for(unsigned i=0;i<128;++i)scene.tiles[i]=uint8_t((i%7)<<4|(i%11));
    static constexpr unsigned channels[8] = { 0, 36, 73, 109, 146, 182, 219, 255 };
    for(unsigned i = 0; i < 64; ++i)
        scene.palette[i] = (channels[i % 8] << 16) | (channels[(i / 2) % 8] << 8) | channels[(i / 3) % 8];
    return scene;
}
inline uint32_t pixelCrc(const std::vector<uint32_t>& pixels){
    std::string bytes;bytes.reserve(pixels.size()*4);
    for(auto pixel:pixels)for(unsigned shift:{0u,8u,16u,24u})bytes.push_back(char(pixel>>shift));
    return checksum32(bytes);
}
inline void writePpm(const fs::path& path,const std::vector<uint32_t>& pixels){
    std::ofstream out(path,std::ios::binary);out<<"P6\n320 224\n255\n";
    for(auto color:pixels)for(unsigned shift:{16u,8u,0u})out.put(char(color>>shift));
    if(!out)throw std::runtime_error("Cannot write world preview");
}
}
