-- Tag, a party mode for the players of a room (docs/LUA_MODDING.md, "Party modes"). The host's game runs `frame`. Every game
-- tells it where its own Mario is (`report`) and draws what the host says (`hud`). Play it in one room of the game.

local LENGTH = 120  -- seconds
local REACH = 6     -- so near is a touch, in this game's lengths
local SAFE = 2      -- seconds in which it can't be passed back

-- The host's own reckoning, which nobody else needs: how long each player was it.
local held, last = {}, 0

party.mode{
  id = "tag",
  name = "Tag",
  rules = "One player is it: touch another to pass it on. After two minutes, whoever was it the least wins. Play in one room.",
  players = 2,
  report_every = 10,

  start = function(players)
    held, last = {}, 0
    return {it = players[math.random(#players)], since = 0, left = LENGTH}
  end,

  report = function()
    local x, y, z = player.pos()
    return {map = map.name(), x = x, y = y, z = z}
  end,

  frame = function(state, reports, seconds)
    held[state.it] = (held[state.it] or 0) + seconds - last
    last = seconds
    -- Whoever was it may have left the room: then it is somebody else's turn.
    local players, is_here = party.players(), false
    for _, p in ipairs(players) do is_here = is_here or p == state.it end
    if not is_here then
      state.it, state.since = players[math.random(#players)], seconds
    end
    state.left = math.max(0, LENGTH - math.floor(seconds))
    local it = reports[state.it]
    for _, p in ipairs(party.players()) do
      local r = reports[p]
      if p ~= state.it and it and r and it.x and r.x and r.map == it.map and seconds - state.since >= SAFE
          and (r.x - it.x) ^ 2 + (r.y - it.y) ^ 2 + (r.z - it.z) ^ 2 <= REACH ^ 2 then
        state.it, state.since = p, seconds
        break
      end
    end
    if seconds >= LENGTH then
      local rows = {}
      for _, p in ipairs(party.players()) do
        rows[#rows + 1] = {player = p, score = math.floor(held[p] or 0), text = "seconds as it"}
      end
      table.sort(rows, function(a, b) return a.score < b.score end)
      party.finish(rows)
    end
    return state
  end,

  hud = function(state, me)
    if state.it then
      hud.rect(8, 8, 250, 50)
      hud.text(16, 12, state.it == me and "You're it!" or party.name(state.it) .. " is it", 18)
      hud.text(16, 36, state.left .. " s left", 14)
    end
  end,
}
