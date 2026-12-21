-- NL Audio Matrix - REAPER ReaRoute setup
-- Creates record-armed tracks that receive NL Audio Matrix's ReaRoute channels.
-- Tested with REAPER 7.83. ReaRoute ASIO must be installed (it ships with REAPER).
--
-- Default: 4 mono tracks, ReaRoute inputs 1..4 (I_RECINPUT = 512 + channel).
-- Change NUM_TRACKS / STEREO below if you need a different layout.
local NUM_TRACKS = 4
local STEREO = false

local function countNlTracks()
  local n = 0
  for i = 0, reaper.CountTracks(0) - 1 do
    local track = reaper.GetTrack(0, i)
    local _, name = reaper.GetSetMediaTrackInfo_String(track, "P_NAME", "", false)
    if name:match("^NL Matrix ") then n = n + 1 end
  end
  return n
end

local existing = countNlTracks()
if existing > 0 then
  local ret = reaper.MB(
    "Sono gia' presenti " .. existing .. " tracce 'NL Matrix ...'. Aggiungere comunque " .. NUM_TRACKS .. " nuove tracce?",
    "NL Audio Matrix", 4)
  if ret ~= 6 then return end
end

reaper.Undo_BeginBlock()
reaper.PreventUIRefresh(1)
local firstIndex = reaper.CountTracks(0)
for i = 0, NUM_TRACKS - 1 do
  reaper.InsertTrackAtIndex(firstIndex + i, true)
  local track = reaper.GetTrack(0, firstIndex + i)
  if track then
    reaper.GetSetMediaTrackInfo_String(track, "P_NAME", "NL Matrix " .. (i + 1), true)
    local input = STEREO and (1024 + 512 + (i * 2)) or (512 + i)
    reaper.SetMediaTrackInfo_Value(track, "I_RECINPUT", input)
    reaper.SetMediaTrackInfo_Value(track, "I_RECARM", 1)
    reaper.SetMediaTrackInfo_Value(track, "I_RECMON", 1)
    reaper.SetMediaTrackInfo_Value(track, "I_RECMODE", 0)
  end
end
reaper.PreventUIRefresh(-1)
reaper.UpdateArrange()
reaper.Undo_EndBlock("NL Audio Matrix: crea tracce ReaRoute", -1)
