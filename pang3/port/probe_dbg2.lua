local frame=0
emu.register_frame_done(function()
 frame=frame+1
 if frame==300 then
  for name,dev in pairs(manager.machine.devices) do print("DEV",name) end
  local md=manager.machine.devices[":maincpu"]
  for k,v in pairs(md.state) do print("STATE",k,v.value) end
 end
end)
