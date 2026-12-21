#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "libslic3r/CustomGCode.hpp"

using namespace Slic3r::CustomGCode;

namespace {
Item pause(double z, const std::string &message) { return Item{z, PausePrint, 1, "", message}; }
} // namespace

TEST_CASE("An object's pauses follow it from plate to plate", "[CustomGCode]")
{
    std::map<int, Info>       plates;
    std::map<size_t, int>     where{{7, 0}, {8, 0}};
    std::vector<ObjectPauses> objects{{7, ObjectPauses::NOWHERE, {pause(3.4, "swap"), pause(2., "tag")}}};
    const auto move = [&] {
        move_object_pauses(plates, objects, [&](size_t id) { return where.count(id) ? where[id] : ObjectPauses::NOWHERE; });
    };
    plates[0].gcodes = {pause(1., "mine")};
    move();
    REQUIRE(plates[0].gcodes.size() == 3);
    CHECK(plates[0].gcodes[1].extra == "tag");

    SECTION("moved to another plate, leaving the user's own pause") {
        where[7] = 1; move();
        REQUIRE(plates[0].gcodes.size() == 1);
        CHECK(plates[0].gcodes[0].extra == "mine");
        REQUIRE(plates[1].gcodes.size() == 2);
        CHECK(plates[1].gcodes[0].extra == "tag");
    }
    SECTION("deleted, then brought back by an undo") {
        where.erase(7); move();
        CHECK(plates[0].gcodes.size() == 1);
        where[7] = 0; move();
        CHECK(plates[0].gcodes.size() == 3);
    }
    SECTION("off every plate, they stay") {
        where[7] = ObjectPauses::KEEP; move();
        CHECK(plates[0].gcodes.size() == 3);
    }
    SECTION("one the user removed stays removed, also when another object arrives") {
        plates[0].gcodes.erase(plates[0].gcodes.begin() + 1); move();
        CHECK(plates[0].gcodes.size() == 2);
        objects.push_back({8, ObjectPauses::NOWHERE, {pause(5., "other")}}); move();
        CHECK(plates[0].gcodes.size() == 3);
    }
    SECTION("a pause shared with an object that stays is kept") {
        objects.push_back({8, ObjectPauses::NOWHERE, {pause(2., "tag")}}); move();
        CHECK(plates[0].gcodes.size() == 3);
        where[7] = 1; move();
        REQUIRE(plates[0].gcodes.size() == 2);
        CHECK(plates[0].gcodes[1].extra == "tag");
        CHECK(plates[1].gcodes.size() == 2);
    }
}
