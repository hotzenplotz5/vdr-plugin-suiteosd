/* Test-only native VDR memory OSD provider; no TV/display hardware. GPL-2.0-or-later. */
#include <vdr/device.h>
#include <vdr/osd.h>
#include <vdr/plugin.h>
#include <cstdlib>
#include <cstdio>
class TestDevice final : public cDevice {
public:
    bool HasDecoder() const override {return true;}
    bool SetPlayMode(ePlayMode) override {return true;}
    void GetOsdSize(int &w,int &h,double &aspect) override {
        w=1280;h=720;aspect=1.0;
        if(const char *size=std::getenv("SUITEOSD_TEST_SIZE")){
            int x=0,y=0;
            if(std::sscanf(size,"%dx%d",&x,&y)==2&&x>=640&&x<=3840&&y>=360&&y<=2160){w=x;h=y;}
        }
    }
    cRect CanScaleVideo(const cRect &r,int) override {return r;}
    void ScaleVideo(const cRect &) override {}
};
class TestOsd final : public cOsd {
public:
    TestOsd(int x,int y,uint level):cOsd(x,y,level){}
    void Flush() override {
        LOCK_PIXMAPS;
        while(auto *pixmap=RenderPixmaps())DestroyPixmap(pixmap);
    }
};
class TestProvider final : public cOsdProvider {
    bool ProvidesTrueColor() override {return true;}
    cOsd *CreateOsd(int x,int y,uint level) override {return new TestOsd(x,y,level);}
};
class TestOutput final : public cPlugin {
public:
    const char *Version() override{return "0.1";}
    const char *Description() override{return "Native memory OSD timing fixture";}
    bool Initialize() override {new TestDevice;new TestProvider;return true;}
};
VDRPLUGINCREATOR(TestOutput);
