#pragma once
#include <fstream>

namespace tt::test {
// Shared scene input construction for render behavior checks.
inline Scene worldScene(const Json& input,const fs::path& root){
    if(input.contains("scene")) {
        Scene scene;
        scene.load(ResourceBundle(root), "assets/scenes/" + input.at("scene").get<std::string>());
        return scene;
    }
    SceneBody body;
    body.width = 10;
    body.height = 7;
    body.passage.assign(70, tt::Passage::Open);
    body.cells.assign(70 * 16, TileCell{});
    body.tilePixels.resize(4 * tilePixelCount);
    for(unsigned tile = 0; tile < 4; ++tile)
        for(unsigned i = 0; i < tilePixelCount; ++i)
            body.tilePixels[tile * tilePixelCount + i] = uint8_t((tile * 17 + i) % 16);
    for(unsigned i=0;i<16;++i){
        TileCell cell{ uint16_t(i % 4), uint8_t(i % 4), bool(i & 1), bool(i & 2),
                       bool(input.value("priority", false) && i % 3) };
        for(unsigned block = 0; block < 70; ++block) body.cells[block * 16 + i] = cell;
    }
    static constexpr unsigned channels[8] = { 0, 36, 73, 109, 146, 182, 219, 255 };
    for(unsigned i = 0; i < 64; ++i)
        body.palette[i] = (channels[i % 8] << 16) | (channels[(i / 2) % 8] << 8) | channels[(i / 3) % 8];
    return Scene(std::move(body));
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
