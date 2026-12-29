-- docs/LUA_MODDING.md has every event and function
local coins = 0
local last = nil

ttyd.on("map_load", function() coins = 0 end)

ttyd.on("frame", function()
    local now = player.stats().coins
    if last and now > last then coins = coins + now - last end
    last = now
end)

ttyd.on("hud", function()
    hud.text(20, ttyd.option("top") ~= 0 and 90 or 450, "Coins from this room: " .. coins, 18, 0xffe060ff, true)
end)
