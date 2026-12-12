#pragma once
#include "tt/render/viewport.hpp"
#include <windows.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include "tt/core/content.hpp"
#include "tt/core/resource_bundle.hpp"
#include "tt/core/validated_json.hpp"
#include <algorithm>
#include <array>
#include <memory>
#include <limits>
#include <stdexcept>
#include <variant>

// Images and menu timing come from the declared presentation package.
class TitleScreen {
    static constexpr unsigned menuIdleFrames=600;
    ULONG_PTR token=0;
    struct StreamRelease {void operator()(IStream* stream) const {stream->Release();}};
    struct Image {
        // The stream must outlive the bitmap, including animated frame reads.
        std::unique_ptr<IStream,StreamRelease> stream;
        std::unique_ptr<Gdiplus::Bitmap> bitmap;
        void reset(){bitmap.reset();stream.reset();}
    };
    Image background,start,continuation,movie;
    std::vector<uint32_t> frameEnds;
    unsigned shown=unsigned(-1);
    struct Attract {unsigned ticks;};
    struct Transition {unsigned frame,attractTicks;};
    struct Menu {unsigned idleFrames;};
    std::variant<Attract,Transition,Menu> state=Attract{0};
    std::array<unsigned,8> levels{};
    std::array<unsigned,7> fadeOut{},fadeIn{};
    Image load(const tt::ResourceBundle& resources,const std::string& name){
        const auto& bytes=resources.bytes(name);
        if(bytes.size()>std::numeric_limits<UINT>::max())
            throw std::runtime_error("Title image too large: "+name);
        std::unique_ptr<IStream,StreamRelease> stream(
            SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()),UINT(bytes.size())));
        if(!stream)throw std::runtime_error("Cannot open title image stream: "+name);
        auto image=std::make_unique<Gdiplus::Bitmap>(stream.get());
        if(image->GetLastStatus() != Gdiplus::Ok || image->GetWidth() != tt::gameFrame.width ||
           image->GetHeight() != tt::gameFrame.height)
            throw std::runtime_error("Cannot load title image: "+name);
        return {std::move(stream),std::move(image)};
    }
public:
    unsigned choice=0;
    bool menuReady() const {return std::holds_alternative<Menu>(state);}
    bool attracting() const {return std::holds_alternative<Attract>(state);}
    bool transitioning() const {return std::holds_alternative<Transition>(state);}
    void activateMenu(){if(const auto* attract=std::get_if<Attract>(&state))state=Transition{0,attract->ticks};}
    void showMenu(unsigned selection){if(selection>1)throw std::runtime_error("Invalid title selection");choice=selection;state=Menu{0};}
    void resetAttract(){state=Attract{0};choice=0;}
    void noteMenuInput(){if(auto* menu=std::get_if<Menu>(&state))menu->idleFrames=0;}
    void advance(){
        if(auto* attract=std::get_if<Attract>(&state))++attract->ticks;
        else if(auto* transition=std::get_if<Transition>(&state)){
            if(++transition->frame>=fadeIn.back())state=Menu{0};
        }else if(auto* menu=std::get_if<Menu>(&state)){
            if(++menu->idleFrames>=menuIdleFrames)resetAttract();
        }
    }
    explicit TitleScreen(const tt::ResourceBundle& resources){
        Gdiplus::GdiplusStartupInput input;
        if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)throw std::runtime_error("Cannot initialize title decoder");
        try{
            const auto& definition=resources.json("opening.json");
            tt::json_checks::fields(definition,{"schema","images","channel_levels","menu_transition"});
            if(tt::json_checks::bounded(definition.at("schema"),1)!=1)throw std::runtime_error("Unsupported title presentation schema");
            const auto ordered=[&](const tt::Json& values,auto& target,unsigned maximum){
                if(!values.is_array()||values.size()!=target.size())throw std::runtime_error("Invalid title sequence table");
                for(size_t i=0;i<target.size();++i)target[i]=unsigned(tt::json_checks::bounded(values.at(i),maximum));
                if(!std::is_sorted(target.begin(),target.end())||std::adjacent_find(target.begin(),target.end())!=target.end())throw std::runtime_error("Unordered title sequence table");
            };
            ordered(definition.at("channel_levels"),levels,255);
            if(levels.front()!=0||levels.back()!=255)throw std::runtime_error("Title channel levels need black and white endpoints");
            const auto& transition=definition.at("menu_transition");tt::json_checks::fields(transition,{"fade_out_frames","fade_in_frames"});
            ordered(transition.at("fade_out_frames"),fadeOut,3600);ordered(transition.at("fade_in_frames"),fadeIn,3600);
            if(!fadeOut.front()||fadeOut.back()>=fadeIn.front())throw std::runtime_error("Invalid title black interval");
            const auto& images=definition.at("images");tt::json_checks::fields(images,{"background","start","continue","attract"});
            background=load(resources,images.at("background"));start=load(resources,images.at("start"));
            continuation=load(resources,images.at("continue"));movie=load(resources,images.at("attract"));
            const unsigned count=movie.bitmap->GetFrameCount(&Gdiplus::FrameDimensionTime);
            const unsigned size=movie.bitmap->GetPropertyItemSize(PropertyTagFrameDelay);
            if(!count||size<sizeof(Gdiplus::PropertyItem))throw std::runtime_error("Title animation timing missing");
            std::vector<uint8_t> property(size);auto* item=reinterpret_cast<Gdiplus::PropertyItem*>(property.data());
            if(movie.bitmap->GetPropertyItem(PropertyTagFrameDelay,size,item)!=Gdiplus::Ok||item->length!=count*sizeof(uint32_t))throw std::runtime_error("Invalid title animation timing");
            const auto* delays=static_cast<const uint32_t*>(item->value);uint32_t end=0;
            for(unsigned i=0;i<count;++i){end+=std::max(1u,delays[i]);frameEnds.push_back(end);}
        }catch(...){close();throw;}
    }
    TitleScreen(const TitleScreen&)=delete;
    TitleScreen& operator=(const TitleScreen&)=delete;
    ~TitleScreen(){close();}
    void close(){movie.reset();continuation.reset();start.reset();background.reset();if(token){Gdiplus::GdiplusShutdown(token);token=0;}}
    std::vector<uint32_t> render(){
        const auto* transition=std::get_if<Transition>(&state);
        if(transition && transition->frame >= fadeOut.back() && transition->frame < fadeIn.front())
            return std::vector<uint32_t>(tt::gameFrame.pixels(), 0);
        Gdiplus::Bitmap target(tt::gameFrame.width, tt::gameFrame.height, PixelFormat32bppARGB);
        {
            Gdiplus::Graphics graphics(&target);graphics.Clear(Gdiplus::Color(255,0,0,0));
            graphics.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
            const Gdiplus::Rect rect(0, 0, tt::gameFrame.width, tt::gameFrame.height);
            if(menuReady() || (transition && transition->frame >= fadeIn.front())) {
                graphics.DrawImage(background.bitmap.get(), rect, 0, 0, tt::gameFrame.width, tt::gameFrame.height,
                                   Gdiplus::UnitPixel);
                graphics.DrawImage(choice ? continuation.bitmap.get() : start.bitmap.get(), rect, 0, 0,
                                   tt::gameFrame.width, tt::gameFrame.height, Gdiplus::UnitPixel);
            } else {
                const auto ticks=transition?transition->attractTicks:std::get<Attract>(state).ticks;
                const auto time=uint32_t((uint64_t(ticks)*100/60)%frameEnds.back());
                const unsigned index=unsigned(std::upper_bound(frameEnds.begin(),frameEnds.end(),time)-frameEnds.begin());
                if(index!=shown){if(movie.bitmap->SelectActiveFrame(&Gdiplus::FrameDimensionTime,index)!=Gdiplus::Ok)throw std::runtime_error("Cannot select title frame");shown=index;}
                graphics.DrawImage(movie.bitmap.get(), rect, 0, 0, tt::gameFrame.width, tt::gameFrame.height,
                                   Gdiplus::UnitPixel);
            }
        }
        Gdiplus::BitmapData data{};
        Gdiplus::Rect rect(0, 0, tt::gameFrame.width, tt::gameFrame.height);
        if(target.LockBits(&rect,Gdiplus::ImageLockModeRead,PixelFormat32bppARGB,&data)!=Gdiplus::Ok)throw std::runtime_error("Cannot read title pixels");
        std::vector<uint32_t> pixels(tt::gameFrame.pixels());
        for(unsigned y = 0; y < tt::gameFrame.height; ++y) {
            const auto* row =
                reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(data.Scan0) + ptrdiff_t(y) * data.Stride);
            for(unsigned x = 0; x < tt::gameFrame.width; ++x) pixels[y * tt::gameFrame.width + x] = row[x] & 0xffffff;
        }
        target.UnlockBits(&data);
        if(transition){
            const bool entering=transition->frame>=fadeIn.front();const auto& times=entering?fadeIn:fadeOut;
            const unsigned steps=unsigned(std::upper_bound(times.begin(),times.end(),transition->frame)-times.begin());
            for(auto& pixel:pixels){
                uint32_t graded=0;
                for(unsigned shift:{0u,8u,16u}){
                    const unsigned channel=(pixel>>shift)&255;const auto found=std::lower_bound(levels.begin(),levels.end(),channel);
                    if(found==levels.end()||*found!=channel)throw std::runtime_error("Undeclared title image channel");
                    const unsigned level=unsigned(found-levels.begin());const auto next=entering?std::min(level,steps):(level>steps?level-steps:0);
                    graded|=levels[next]<<shift;
                }
                pixel=graded;
            }
        }
        return pixels;
    }
};
