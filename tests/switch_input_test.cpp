// Exercise the real input backend against a fake HID service. This checks
// controller transitions and emitted motor commands, not physical vibration.
#include <switch.h>
#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include "../switch/headless/motion.h"
namespace input {bool TakeGyro(float&, float&);}
namespace app {const GameInfo kGame{};}
namespace logx {void Write(Level,const char*,...) {}}
int main() {
 using namespace hidmock;
 char dir[] = "/tmp/black-input-XXXXXX";
 auto previous = std::filesystem::current_path();
 if (!mkdtemp(dir)) return 1;
 std::filesystem::current_path(dir);
 ports[0].connected=true;
 input::Init();
 assert(sends.size()==1 && sends.back().size()==2);
 input::Rumble(0,65535,32768);
 auto a=sends.back();
 assert(a[0].amp_low==1 && a[0].amp_high==0);
 assert(a[1].amp_low==0 && std::fabs(a[1].amp_high-.5000076f)<.00001f);
 auto n=sends.size(); input::Rumble(0,65535,32768); assert(sends.size()==n);
 // A new controller style must receive unchanged active motor values.
 ports[0].style=HidNpadStyleTag_NpadJoyDual; input::Poll(0);
 assert(sends.size()==++n && sends.back()[0].amp_low==1);
 ports[0].connected=false; input::Poll(0); assert(sends.size()==n);
 ports[0].connected=true; input::Poll(0);
 assert(sends.size()==++n && sends.back()[0].amp_low==0 && sends.back()[1].amp_high==0);
 // Device-service failures retry after a delay, without dropping a request.
 fail=true; ports[0].style=HidNpadStyleTag_NpadHandheld; input::Poll(0);
 input::Rumble(0,30000,40000); auto tries=initializations;
 input::Poll(0); assert(initializations==tries && sends.size()==n);
 fail=false; tick+=2000000000ull; input::Poll(0);
 assert(sends.size()==++n && sends.back()[0].amp_low>0 && sends.back()[1].amp_high>0);
 input::Rumble(1,65535,65535); assert(sends.size()==n);
 // Both trigger and D-pad mappings reach the game's report independently.
 ports[0].buttons=HidNpadButton_ZL|HidNpadButton_Up|HidNpadButton_Right;
 auto p=input::Poll(0); assert(p.analog[6]==255 && p.analog[7]==0 && p.buttons==9);
 float yaw=0, pitch=0;
 assert(!input::TakeGyro(yaw,pitch));
 const auto chord=HidNpadButton_StickL|HidNpadButton_StickR;
 ports[0].buttons=0; input::Poll(0);
 ports[0].buttons=chord|HidNpadButton_Up;
 assert(input::Poll(0).buttons==0);
 sample={10000000,1,{0,0,1},{.25f,0,.5f}};
 assert(!input::TakeGyro(yaw,pitch));
 ++sample.sampling_number;
 assert(input::TakeGyro(yaw,pitch) && std::abs(yaw-3.6f)<.001f && std::abs(pitch+1.8f)<.001f);
 assert(!input::TakeGyro(yaw,pitch));
 ports[0].buttons=chord|HidNpadButton_Down; input::Poll(0);
 ports[0].buttons=chord|HidNpadButton_Right; input::Poll(0);
 ports[0].buttons=chord|HidNpadButton_Up; input::Poll(0);
 input::Motion saved;
 saved.Load();
 assert(saved.mode==2 && saved.invert && saved.scale==5);
 ports[0].buttons=0; ++sample.sampling_number;
 assert(!input::TakeGyro(yaw,pitch));
 ports[0].buttons=HidNpadButton_ZR; ++sample.sampling_number;
 assert(!input::TakeGyro(yaw,pitch));
 ++sample.sampling_number;
 assert(input::TakeGyro(yaw,pitch) && std::abs(pitch-2.25f)<.001f);
 tick+=200000000; ++sample.sampling_number;
 assert(!input::TakeGyro(yaw,pitch));
 ports[0].connected=false; input::Poll(0);
 ports[0].connected=true; sample.sampling_number=1;
 assert(!input::TakeGyro(yaw,pitch));
 ++sample.sampling_number;
 assert(input::TakeGyro(yaw,pitch));
 std::filesystem::remove("motion.cfg");
 std::filesystem::current_path(previous);
 std::filesystem::remove(dir);
 puts("PASS gyro toggling, persistence, fresh samples, gating, inversion and reconnect");
 puts("PASS Switch input: motor routing, unchanged-state suppression, controller handoff, reconnect, service retry and button mapping");
}
