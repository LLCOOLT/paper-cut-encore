-- Neither pcall nor a pattern may keep a mod going past its limit.
ttyd.on("frame", function()
    while true do pcall(function() while true do end end) end
end)
