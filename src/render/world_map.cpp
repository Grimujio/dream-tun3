#include "tt/render/world_map.hpp"
#include <algorithm>
namespace tt {
std::vector<uint32_t> renderWorldMap(const Scene& scene,std::optional<std::array<int,2>> position){
    const int sourceWidth=scene.width*32,sourceHeight=scene.height*32;
    const auto source=scene.render(0,0,sourceWidth,sourceHeight);
    int width=304,height=sourceHeight*width/sourceWidth;
    if(height>208){height=208;width=sourceWidth*height/sourceHeight;}
    width=std::max(width,1);height=std::max(height,1);
    const int left=(320-width)/2,top=(224-height)/2;
    std::vector<uint32_t> result(320*224,source.front());
    for(int y=0;y<height;++y)for(int x=0;x<width;++x)
        result[(top+y)*320+left+x]=source[(y*sourceHeight/height)*sourceWidth+x*sourceWidth/width];
    if(position){
        const int x=left+std::clamp((*position)[0],0,sourceWidth-1)*width/sourceWidth;
        const int y=top+std::clamp((*position)[1],0,sourceHeight-1)*height/sourceHeight;
        for(int d=-3;d<=3;++d){
            if(x+d>=0&&x+d<320)result[y*320+x+d]=0xffdf70;
            if(y+d>=0&&y+d<224)result[(y+d)*320+x]=0xffdf70;
        }
    }
    return result;
}
}
