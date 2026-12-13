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
#include "../switch/headless/controls.h"
#include "../switch/headless/motion.h"
namespace input {bool TakeGyro(float&, float&);}
namespace app {const GameInfo kGame{};}
namespace logx {void Write(Level,const char*,...) {}}

static void TestModernControls() {
    using namespace hidmock;
    constexpr auto chord = HidNpadButton_StickL | HidNpadButton_StickR;
    auto press = [](u64 buttons) {
        hidmock::ports[0].buttons = buttons;
        return input::Poll(0);
    };
    input::Bindings layout{15, 23, 22, 16, 18, 14, 17, 19, 21};
    auto standard = [&](input::Pad p) {
        input::MapButtons(p, &layout);
        return p;
    };
    assert(!input::ModernControls());
    auto p = press(chord | HidNpadButton_X);
    assert(input::ModernControls() && !p.buttons && !p.analog[2]);
    p = standard(press(HidNpadButton_ZL | HidNpadButton_ZR | HidNpadButton_Down));
    assert(p.buttons == 0x82 && p.analog[7] == 255 && !p.analog[6]);
    p = standard(press(HidNpadButton_ZL));
    assert(p.buttons == 0x80 && !p.analog[6] && !p.analog[7]);
    p = standard(press(0));
    assert(!p.buttons && !p.analog[6]);
    p = standard(press(HidNpadButton_R));
    assert(p.analog[6] == 255 && !p.analog[4] && !p.buttons);
    p = standard(press(HidNpadButton_StickR));
    assert(p.analog[1] == 255 && !p.analog[6] && !p.buttons);
    p = standard(press(HidNpadButton_A));
    assert(p.analog[1] && !p.analog[0]);
    p = standard(press(HidNpadButton_B));
    assert(p.buttons == 0x40 && !p.analog[1]);
    p = standard(press(HidNpadButton_X));
    assert(p.buttons == 8 && !p.analog[2]);
    p = standard(press(HidNpadButton_StickL));
    assert(p.analog[3] && !p.buttons);
    p = standard(press(HidNpadButton_Y));
    assert(!p.analog[0] && !p.analog[2] && !p.analog[3]);
    tick += 75000000;
    p = standard(press(0));
    assert(p.analog[0] && !p.analog[2]);
    tick += 50000000;
    p = standard(press(0));
    assert(!p.analog[0] && !p.analog[2]);
    standard(press(HidNpadButton_Y));
    tick += 210000000;
    p = standard(press(HidNpadButton_Y));
    assert(!p.analog[0] && p.analog[2]);
    p = standard(press(0));
    assert(!p.analog[0] && !p.analog[2]);
    standard(press(HidNpadButton_Y));
    input::MapButtons(p, nullptr); // entering a menu cancels pending taps
    p = standard(press(0));
    assert(!p.analog[0] && !p.analog[2]);

    // Alternate layout with left stick click for aim, and a user profile
    // that already has aim and fire on the triggers.
    p = press(HidNpadButton_ZL);
    layout.aim = 14;
    layout.crouch = 15;
    input::MapButtons(p, &layout);
    assert(p.buttons == 0x40 && !p.analog[6]);
    p = press(HidNpadButton_ZL);
    layout.aim = 22;
    layout.grenade = 15;
    layout.crouch = 14;
    input::MapButtons(p, &layout);
    assert(!p.buttons && p.analog[6] == 255);
    p = press(HidNpadButton_R);
    input::MapButtons(p, &layout);
    assert(p.buttons == 0x80 && !p.analog[4]);

    auto& right = ports[0].sticks[1];
    right = {2500, 0};
    assert(input::ModernLook(false, false, false).yaw == 0);
    right = {3000, 0}; // within the classic HID dead zone
    assert(input::ModernLook(false, false, false).yaw < 0);
    right = {32767, 0};
    assert(input::ModernLook(false, false, false).yaw == -180);
    assert(input::ModernLook(false, true, false).yaw == -135);
    right = {0, 0};
    assert(input::ModernLook(false, false, false).yaw == 0);
    ports[0].sticks[0] = {0, 32767};
    assert(input::ModernLook(true, false, false).pitch == -135);
    assert(input::ModernLook(true, false, true).pitch == 135);
    right = {-32768, 32767};
    auto speed = input::ModernLook(false, false, false);
    assert(std::abs(speed.yaw / 180 - std::sqrt(0.5f)) < .0001f);
    assert(std::abs(speed.pitch / 135 + std::sqrt(0.5f)) < .0001f);
    ports[0].connected = false;
    assert(input::ModernLook(false, false, false).pitch == 0);
    ports[0].connected = true;
    assert(input::ModernControls());
    p = press(chord | HidNpadButton_Y);
    assert(!input::ModernControls() && !p.buttons && !p.analog[3]);
    p = press(HidNpadButton_ZL);
    assert(!p.buttons && p.analog[6] == 255);
    assert(std::filesystem::remove("controls.cfg"));
    puts("PASS Modern and Classic, trigger layouts, stick dead zone, diagonal, zoom, inversion and stop");
}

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
 TestModernControls();
 std::filesystem::remove("motion.cfg");
 std::filesystem::current_path(previous);
 std::filesystem::remove(dir);
 puts("PASS gyro toggling, persistence, fresh samples, gating, inversion and reconnect");
 puts("PASS Switch input: motor routing, unchanged-state suppression, controller handoff, reconnect, service retry and button mapping");
}
