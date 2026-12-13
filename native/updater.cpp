#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <xtl.h>
#include <d3dx9.h>
#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif
#include "core.h"
#include "font_data.h"
#include <cstring>
#include "update_platform.h"
using namespace t360;
static void logText(const std::string&s){FILE*f=fopen("D:\\transfer360-update.log","ab");if(f){fwrite(s.data(),1,s.size(),f);fwrite("\n",1,1,f);fclose(f);}}
#include "gpu.h"
extern "C" void __cdecl main(){
 GPU gpu;bool graphics=gpu.init();NativeUpdateFS fs;std::string error;
 if(graphics){gpu.begin();gpu.box(0,0,1280,720,0xff0b1017);gpu.text(130,190,"Installing Transfer360",34,0xffedf3fa,1020);gpu.text(130,264,"Verifying files and backing up your previous version...",22,0xff63e2c3,1020);gpu.text(130,320,"Keep the console powered on. Settings and downloads are preserved.",19,0xff899aad,1020);gpu.end();}
 try{installUpdate(fs);logText("Update installed and verified");XLaunchNewImage("D:\\default.xex",0);error="Could not restart Transfer360. Launch default.xex from your dashboard.";}
 catch(const std::exception&e){error=e.what();logText(error);}
 WORD old=0;for(;;){
  if(graphics){gpu.begin();gpu.box(0,0,1280,720,0xff0b1017);gpu.text(130,170,"Transfer360 update",34,0xffedf3fa,1020);gpu.text(130,255,error,20,0xffffa5a5,1020);gpu.text(130,346,"A  Retry / recover     B  Open app     Y  Dashboard",20,0xff899aad,1020);gpu.text(130,408,"The backup is kept in the app's update-backup folder.",18,0xff899aad,1020);gpu.end();}
  XINPUT_STATE input;ZeroMemory(&input,sizeof(input));XInputGetState(0,&input);WORD pressed=input.Gamepad.wButtons&~old;old=input.Gamepad.wButtons;
  if(pressed&XINPUT_GAMEPAD_A){try{installUpdate(fs);XLaunchNewImage("D:\\default.xex",0);}catch(const std::exception&e){error=e.what();logText(error);}}
  if((pressed&XINPUT_GAMEPAD_B)&&!fs.has("update-stage/transaction.txt"))XLaunchNewImage("D:\\default.xex",0);
  if(pressed&XINPUT_GAMEPAD_Y)XLaunchNewImage(NULL,0);Sleep(16);
 }
}
