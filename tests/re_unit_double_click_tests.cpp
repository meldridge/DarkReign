#include "re_test_original_data.h"

#include "core/dk_globals.h"
#include "core/line.h"
#include "sim/orders.h"
#include "sim/unitlist.h"
#include "ui/igievnt.h"
#include "ui/igizone.h"
#include "world/map.h"

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <vector>

namespace dk {
void standalone_startup_stage(const char*) {}
}

namespace {

using namespace dk;

#define REQUIRE(condition) do { \
    if (!(condition)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return false; } \
} while (false)

constexpr int map_size = 64, map_zone = 0x25, view_top = 32;

bool test_double_click() {
    map_width() = map_height() = map_size;
    Line_Init();
    std::vector<std::uint16_t> fog(map_size * map_size);
    std::vector<std::uint16_t*> fog_rows;
    for (int y = 0; y < map_size; ++y) fog_rows.push_back(&fog[y * map_size]);
    low_fog_grids[g_viewing_team] = fog_rows.data();
    REQUIRE(Orders_Init());
    UNIT_LIST_NODE nodes[32]{};
    for (std::size_t i = 1; i < std::size(nodes); ++i) nodes[i - 1].next = &nodes[i];
    unit_list_free() = &nodes[0];

    // Wider than the 18 tiles that Alt+click covers.
    Map_SetViewportSize(960, 448);
    Map_JumpScroll(0, 0);
    IGI_ZoneCreate(map_zone, 5, 0, view_top, 447, view_top + 447, 2, IGI_ZHandlerAPGAME);
    IGI_RelocateZone(map_zone, 0, view_top, 959, view_top + 447);
    IGI_ActivateZone(map_zone);

    UNIT_TYPE tank{}, scout{};
    tank.max_hp = scout.max_hp = 100;
    const auto make_unit = [](int id, int x, int y, UNIT_TYPE& type) {
        UNIT unit{};
        unit.id = id;
        unit.tile_x = x;
        unit.tile_y = y;
        unit.pixel_x = x * 24;
        unit.pixel_y = y * 24;
        unit.type = &type;
        unit.flags = 2; // On the map.
        unit.visibility[g_viewing_team] = 1;
        return unit;
    };
    auto clicked = make_unit(1, 4, 4, tank);
    auto same = make_unit(2, 35, 10, tank);
    auto other_type = make_unit(3, 6, 4, scout);
    auto off_screen = make_unit(4, 50, 4, tank);
    clicked.next = &same;
    same.next = &other_type;
    other_type.next = &off_screen;
    teams()[g_viewing_team].unit_heads_by_category[0] = &clicked;
    for (auto* unit = &clicked; unit; unit = unit->next)
        Line_GetElement(unit->tile_x, unit->tile_y, __FILE__, __LINE__)->unit_head = unit;

    const auto selected = [](const UNIT& unit) { return Units_ListFind(&g_selected_units, unit.id) != nullptr; };
    const auto count = [] { return Units_ListSize(&g_selected_units); };
    constexpr int disembark = 0x10, special_function = 0x40;
    const auto orders = [](int type) {
        int found = 0;
        for (const auto* queue : {&g_primary_orders, &g_secondary_orders})
            for (const auto* order = queue->head; order; order = order->next) found += order->type == type;
        return found;
    };
    const auto select = [](UNIT& unit) {
        IGI_SelUnitsClearAll();
        IGI_SelUnitsAdd(&unit);
        IGI_SelUnitsRefreshInfo();
    };
    const auto mouse = [](const UNIT& target, unsigned flags) {
        INPUT_EVENT event{};
        event.flags = flags;
        event.x = target.pixel_x;
        event.y = target.pixel_y + view_top;
        IGI_ProcessOneEvent(&event);
    };
    // The first click has already selected one unit when the second is released.
    const auto double_click = [&](UNIT& selection, const UNIT& target) {
        select(selection);
        mouse(target, 0x2000);
    };
    const auto selects_type = [&] {
        double_click(clicked, clicked);
        return count() == 2 && selected(clicked) && selected(same) && orders(special_function) == 0;
    };

    REQUIRE(selects_type());

    // Double-clicking some other unit leaves the selection alone.
    double_click(clicked, other_type);
    REQUIRE(count() == 1 && selected(clicked) && orders(special_function) == 0);

    // Units with a special function are selected by type too.
    for (const unsigned flag : {0x20000000U, 0x2000U, 0x40U, 0x800000U}) {
        tank.flags = flag;
        REQUIRE(selects_type());
    }
    tank.flags = 0;
    tank.hold_slots = 1;
    auto cargo = make_unit(5, 0, 0, scout);
    Units_ListAdd(&clicked.targets, &cargo, cargo.id, cargo.team);
    REQUIRE(selects_type() && orders(disembark) == 0);

    // A separate second click unloads a selected transport.
    select(clicked);
    mouse(clicked, 0x40);
    mouse(clicked, 0x200);
    REQUIRE(count() == 1 && orders(disembark) == 1 && orders(special_function) == 0);

    // The I key still triggers the special function.
    INPUT_EVENT key{};
    key.flags = 0x80;
    key.scan = 0x17;
    IGI_ProcessOneEvent(&key);
    REQUIRE(orders(special_function) == 1);
    return true;
}

} // namespace

int main() {
    if (!LoadTestOriginalData(DARKREIGN_TEST_ORIGINAL_EXE)) return 1;
    return test_double_click() ? 0 : 1;
}
