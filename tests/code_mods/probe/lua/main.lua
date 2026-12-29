-- Checks what a mod has and has not, then what the game tells it. The lines are looked at by tests/code_mods/run.py.
local sum = require "parts.sum"
local function check(name, holds) print((holds and "good " or "BAD ") .. name) end

check("require", sum(1, 2) == 3 and require "parts.sum" == sum)
check("shut in", io == nil and os == nil and package == nil and debug == nil and dofile == nil and loadfile == nil and string.dump == nil)
check("no bytecode", load("\27Lua") == nil and load("return 5")() == 5)
check("environment", load("return x", "x", "t", {x = 7})() == 7 and load("return math")() == math)
check("format", string.format("%s %5.1f %%", {}, 2):find("^table: 0x%x+   2%.0 %%$") ~= nil)
check("limits", not pcall(setmetatable, {}, {__gc = print}) and string.rep("", 1 << 50) == "" and string.rep("a", 3, ",") == "a,a,a")
check("lists", table.concat({1, 2, 3}, "-", 2) == "2-3" and table.concat({1, 2}, "-", 2, 2) == "2" and #table.move({1, 2, 3}, 1, 3, 2) == 4)
check("names", not flags.set_gswf("no name") and not flags.set_story(100000))
check("missing module", not pcall(require, "../../secret"))
check("option", ttyd.option("number") == 4 and ttyd.option("wrong", 3) == 3)
check("missing table", select(2, pcall(function() return looks.skins end)):find("isn't in this version") ~= nil)
check("const", ttyd.const("PARTNER_VIVIAN") == 6 and ttyd.const("ITEM_USE_KINOKO") == "ITEM_USE_KINOKO" and ttyd.const("ITEM_X") == nil)
check("numbers refused", not pcall(items.give, 5))

local frames, got = 0, {}
ttyd.on("map_load", function(map) print("map " .. map) end)
ttyd.on("item_get", function(item) got[item] = (got[item] or 0) + 1 end)
local function once() frames = frames + 100 end
ttyd.on("frame", once)
ttyd.off("frame", once)
ttyd.on("frame", function()
    frames = frames + 1
    if frames == 10 then
        local coins, mushrooms = player.stats().coins, items.count("ITEM_USE_KINOKO")
        player.add_coins(5)
        check("coins", player.stats().coins == coins + 5)
        check("give", items.give("ITEM_USE_KINOKO") and items.count("ITEM_USE_KINOKO") == mushrooms + 1)
        check("flags", flags.set_gsw("GSW_TEST_PROBE", 12) and flags.gsw("GSW_TEST_PROBE") == 12 and flags.gswf("GSWF_TEST_PROBE") == false)
        check("story", not flags.set_story("NO_SUCH_EVENT") and flags.set_story(flags.story()))
        check("no battle", not battle.active() and #battle.units() == 0 and battle.unit(1) == nil)
    elseif frames == 12 then
        check("item_get", got["ITEM_USE_KINOKO"] == 1)
        print("done")
    end
end)
