#ifndef SUITEOSD_SCREENSHOT_H
#define SUITEOSD_SCREENSHOT_H
#include <png.h>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>
#include <unistd.h>

namespace suiteosd {
struct ScreenshotRgb {
    unsigned width=0,height=0;
    const unsigned char *pixels=nullptr;
};
// VDR GrabImage(false) returns PNM; VAAPIVideo supplies binary P6 RGB8.
inline ScreenshotRgb ParseScreenshotPnm(const unsigned char *data,size_t size)
{
    if(!data||size<12)return {};
    size_t i=0;
    auto token=[&](){
        while(i<size){
            if(std::isspace(data[i])){++i;continue;}
            if(data[i]=='#'){while(i<size&&data[i]!='\n')++i;continue;}
            break;
        }
        const size_t start=i;
        while(i<size&&!std::isspace(data[i])&&data[i]!='#')++i;
        return std::string(reinterpret_cast<const char*>(data+start),i-start);
    };
    if(token()!="P6")return {};
    auto number=[&](){
        const auto text=token();
        if(text.empty()||text.size()>5||text.find_first_not_of("0123456789")!=std::string::npos)return 0u;
        return unsigned(std::strtoul(text.c_str(),nullptr,10));
    };
    const unsigned w=number(),h=number(),max=number();
    if(!w||!h||max!=255||i>=size||!std::isspace(data[i]))return {};
    if(data[i++]=='\r'&&i<size&&data[i]=='\n')++i;
    if(uint64_t(w)*h*3!=size-i)return {};
    return {w,h,data+i};
}
inline std::string SaveScreenshotPng(const std::string &directory,const ScreenshotRgb &rgb,std::string &error)
{
    namespace fs=std::filesystem;
    if(!rgb.pixels||!rgb.width||!rgb.height){error="Ausgabeplugin liefert kein P6-RGB-Bild";return {};}
    if(directory.empty()){error="Screenshot-Verzeichnis ist leer";return {};}
    std::error_code ec;
    fs::create_directories(directory,ec);
    if(ec){error="Screenshot-Verzeichnis: "+ec.message();return {};}
    const time_t now=time(nullptr);
    tm date{};char stamp[32]{};
    localtime_r(&now,&date);
    strftime(stamp,sizeof(stamp),"%Y%m%d-%H%M%S",&date);
    const auto pattern=(fs::path(directory)/(std::string("suiteosd-")+stamp+"-XXXXXX.png")).string();
    std::vector<char> file(pattern.begin(),pattern.end());file.push_back(0);
    const int fd=mkstemps(file.data(),4);
    if(fd<0){error="Screenshot-Datei konnte nicht angelegt werden";return {};}
    FILE *stream=fdopen(fd,"wb");
    if(!stream){close(fd);unlink(file.data());error="Screenshot-Datei konnte nicht geöffnet werden";return {};}
    png_image image{};
    image.version=PNG_IMAGE_VERSION;image.width=rgb.width;image.height=rgb.height;image.format=PNG_FORMAT_RGB;
    const bool encoded=png_image_write_to_stdio(&image,stream,0,rgb.pixels,0,nullptr)!=0;
    if(!encoded)error=image.message;
    png_image_free(&image);
    const bool closed=fclose(stream)==0;
    if(!encoded||!closed){unlink(file.data());if(error.empty())error="PNG konnte nicht gespeichert werden";return {};}
    return file.data();
}
}
#endif
