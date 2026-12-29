#include "re_test_original_data.h"

#include "core/dk_globals.h"
#include "core/timer.h"
#include "platform/key.h"
#include "sim/unitlist.h"
#include "ui/igievnt.h"
#include "world/map.h"

#include <cstdint>
#include <cstdio>
#include <iterator>

namespace dk {
void standalone_startup_stage(const char*) {}
}

namespace {

using namespace dk;

#define REQUIRE(condition) do { \
    if (!(condition)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return false; } \
} while (false)

constexpr std::uint8_t key_1 = 2, key_2 = 3, left_ctrl = 0x1D, left_shift = 0x2A;
constexpr unsigned after_double_press = 450;

void deliver_keys() {
    DK_KEY_EVENT key{};
    while (Key_GetBufferedKey(&key)) {
        INPUT_EVENT event{};
        event.flags = 0x80;
        event.key = key.key;
        event.scan = key.scan;
        event.modifiers = key.modifiers;
        IGI_ProcessOneEvent(&event);
    }
}

void press(std::uint8_t scan, std::uint8_t modifier = 0) {
    if (modifier) Key_HandleScan(modifier, true);
    Key_HandleScan(scan, true);
    Key_HandleScan(scan, false);
    if (modifier) Key_HandleScan(modifier, false);
    deliver_keys();
}

bool camera_at(int x, int y) {
    return view_pixel_origin.x == x && view_pixel_origin.y == y;
}

bool test_group_keys() {
    UNIT_TYPE type{};
    const auto make_unit = [&](int id, int x, int y) {
        UNIT unit{};
        unit.id = id;
        unit.tile_x = x;
        unit.tile_y = y;
        unit.type = &type;
        unit.flags = 2; // On the map.
        return unit;
    };
    auto first = make_unit(1, 40, 50);
    auto second = make_unit(2, 60, 30);
    UNIT_LIST_NODE nodes[16]{};
    for (std::size_t i = 1; i < std::size(nodes); ++i) nodes[i - 1].next = &nodes[i];
    unit_list_free() = &nodes[0];
    map_width() = map_height() = 128;

    const auto selected = [](const UNIT& unit) { return Units_ListFind(&g_selected_units, unit.id) != nullptr; };
    const auto count = [] { return Units_ListSize(&g_selected_units); };

    IGI_UnitGroupAdd(0, &first);
    IGI_UnitGroupAdd(1, &second);

    Map_JumpScroll(0, 0);
    press(key_1);
    REQUIRE(count() == 1 && selected(first) && camera_at(0, 0));
    press(key_1);
    REQUIRE(count() == 1 && camera_at((40 - 9) * 24, (50 - 9) * 24));

    // Different groups, and slow presses of one group, are not a double press.
    Map_JumpScroll(0, 0);
    press(key_2);
    press(key_1);
    REQUIRE(count() == 1 && selected(first) && camera_at(0, 0));
    Timer_Wait(after_double_press);
    press(key_1);
    REQUIRE(camera_at(0, 0));

    // Shift adds without dropping or duplicating units.
    press(key_2, left_shift);
    REQUIRE(count() == 2 && selected(first) && selected(second) && camera_at(0, 0));
    Timer_Wait(after_double_press);
    press(key_2, left_shift);
    REQUIRE(count() == 2 && camera_at(0, 0));

    // Assigning then recalling is not a double press.
    press(key_1);
    press(key_1, left_ctrl);
    press(key_1);
    REQUIRE(count() == 1 && selected(first) && camera_at(0, 0));

    // Neither is holding the key until it repeats.
    Timer_Wait(after_double_press);
    Key_HandleScan(key_1, true);
    deliver_keys();
    int repeats = 0;
    for (int i = 0; i < 20; ++i) {
        Timer_Wait(50);
        Key_UpdateEvents();
        DK_KEY_EVENT key{};
        if (Key_PeekBufferedKey(&key)) ++repeats;
        deliver_keys();
    }
    Key_HandleScan(key_1, false);
    REQUIRE(repeats > 1 && camera_at(0, 0));

    // The camera centers on the group in a larger view too.
    Map_SetViewportSize(1728, 1048);
    Map_JumpScroll(0, 0);
    Timer_Wait(after_double_press);
    press(key_1);
    press(key_1);
    REQUIRE(camera_at((40 - 36) * 24, (50 - 21) * 24));
    return true;
}

} // namespace

int main() {
    if (!LoadTestOriginalData(DARKREIGN_TEST_ORIGINAL_EXE)) return 1;
    if (Key_Init() != 0) return 1;
    Key_Acquire();
    const bool passed = test_group_keys();
    Key_Done();
    return passed ? 0 : 1;
}
