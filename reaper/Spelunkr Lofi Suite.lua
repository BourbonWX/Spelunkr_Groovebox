-- SPDX-License-Identifier: GPL-3.0-only
-- Spelunkr Lofi Suite for Reaper: the selected items through the Spelunkr Groovebox's POLISH and VAPOR (DIGITAL VAPOR, or
-- the FOSTEX X-28 at REAL SPEED / SLOW / SLOWER), each onto a new track under its own, the originals left alone.
-- Needs spelunkr-lofi (spelunkr-lofi.exe on Windows) in the same folder as this script.
-- https://github.com/BourbonWX/Spelunkr_Groovebox (reaper/)

local NAME, SECTION = "Spelunkr Lofi Suite", "SpelunkrLofiSuite"
local RATE = 44100                       -- the engine's own rate: Reaper resamples the item to it as it reads

local function msg(s) reaper.ShowMessageBox(s, NAME, 0) end

local win = reaper.GetOS():match("^Win") ~= nil
local here = ({reaper.get_action_context()})[2]:match("^(.*)[/\\]") or "."
local sep = win and "\\" or "/"
local exe = here .. sep .. (win and "spelunkr-lofi.exe" or "spelunkr-lofi")

-- the settings: one line each, remembered between runs
local FIELDS = {
  {"Tape: clean / real / slow / slower", "slow"},
  {"X-28 EQ LO (o'clock, 12 = flat)", "12"},
  {"X-28 EQ HI (o'clock, 12 = flat)", "12"},
  {"X-28 TRIM into tape (0-18 dB)", "12"},
  {"X-28 BOLBY NR (on / off)", "on"},
  {"DIGITAL SLOWED (0-127, tape clean)", "0"},
  {"DIGITAL WOW (0-127, tape clean)", "0"},
  {"DIGITAL VINYL (0-127, tape clean)", "0"},
  {"DIGITAL CRUSH (0-127, tape clean)", "0"},
  {"POLISH EQ LOW (-12..12 dB)", "0"},
  {"POLISH EQ MID (-12..12 dB)", "0"},
  {"POLISH MID AT (250/700/1500/3500)", "700"},
  {"POLISH EQ HIGH (-12..12 dB)", "0"},
  {"POLISH EXCITE: off/air/shine/warm/bass", "off"},
  {"POLISH EXCITE AMOUNT (0-127)", "48"},
}

local function split(s)
  local t = {}
  for v in (s .. ","):gmatch("([^,]*),") do t[#t + 1] = v:match("^%s*(.-)%s*$") end
  return t
end

-- a knob's o'clock (7 .. 5, "2:30" too) as the X-28 EQ's half-hour step (0 at 7 o'clock, 10 at 12, 20 at 5)
local function oclock(s)
  local h, m = s:match("^(%d+):?(%d*)$")
  h = tonumber(h); m = tonumber(m) or 0
  if not h then return nil end
  if h < 7 then h = h + 12 end
  local step = (h - 7) * 2 + (m >= 30 and 1 or 0)
  return math.max(0, math.min(20, step))
end

local function num(s, lo, hi)
  local v = tonumber(s)
  if not v then return nil end
  return math.max(lo, math.min(hi, math.floor(v + 0.5)))
end

local function ask()
  local last = reaper.GetExtState(SECTION, "settings")
  local vals = {}
  local saved = last ~= "" and split(last) or {}
  local caps = {}
  for i, f in ipairs(FIELDS) do caps[i] = f[1]; vals[i] = saved[i] or f[2] end
  local ok, got = reaper.GetUserInputs(NAME, #FIELDS, table.concat(caps, ",") .. ",extrawidth=60", table.concat(vals, ","))
  if not ok then return nil end
  local v = split(got)
  local a, tape = {}, (v[1] or ""):lower()
  if tape ~= "clean" and tape ~= "real" and tape ~= "slow" and tape ~= "slower" then return nil, "Tape is clean, real, slow or slower." end
  a[#a + 1] = "--tape " .. tape
  local label
  if tape ~= "clean" then
    local lo, hi = oclock(v[2]), oclock(v[3])
    local trim = num(v[4], 0, 18)
    if not lo or not hi then return nil, "EQ LO / HI are o'clock positions: 7 to 5 (e.g. 12, 2, 2:30)." end
    if not trim then return nil, "TRIM is 0 to 18 (dB)." end
    a[#a + 1] = ("--lo %d --hi %d --trim %d --nr %d"):format(lo, hi, trim, (v[5] or ""):lower() == "off" and 0 or 1)
    label = "X-28 " .. tape:upper()
  else
    local any = false
    for i, k in ipairs({"--slowed", "--wow", "--vinyl", "--crush"}) do
      local n = num(v[5 + i], 0, 127)
      if not n then return nil, "The DIGITAL VAPOR amounts are 0 to 127." end
      if n > 0 then any = true end
      a[#a + 1] = k .. " " .. n
    end
    label = any and "VAPOR" or "POLISH"
  end
  local lo, mid, at, hi = num(v[10], -12, 12), num(v[11], -12, 12), num(v[12], 0, 20000), num(v[13], -12, 12)
  if not lo or not mid or not at or not hi then return nil, "The POLISH EQ is -12 to 12 dB, MID AT 250 / 700 / 1500 / 3500." end
  if lo ~= 0 or mid ~= 0 or hi ~= 0 then
    a[#a + 1] = ("--eq-low %d --eq-mid %d --eq-high %d --eq-mid-at %d"):format(lo, mid, hi, at)
  end
  local ex = (v[14] or ""):lower()
  if ex ~= "off" and ex ~= "" then
    if ex ~= "air" and ex ~= "shine" and ex ~= "warm" and ex ~= "bass" then return nil, "EXCITE is off, air, shine, warm or bass." end
    local amt = num(v[15], 0, 127)
    if not amt then return nil, "EXCITE AMOUNT is 0 to 127." end
    a[#a + 1] = ("--excite %s --excite-amt %d"):format(ex, amt)
  end
  reaper.SetExtState(SECTION, "settings", got, true)
  return table.concat(a, " "), label
end

-- a take as heard (its source, offset, rate and take FX), read at 44.1 kHz, into a 32-bit float stereo WAV
local function write_take(take, path)
  local acc = reaper.CreateTakeAudioAccessor(take)
  local t0, t1 = reaper.GetAudioAccessorStartTime(acc), reaper.GetAudioAccessorEndTime(acc)
  local frames = math.floor((t1 - t0) * RATE + 0.5)
  local f = io.open(path, "wb")
  if not f or frames <= 0 then reaper.DestroyAudioAccessor(acc); return false end
  local data = frames * 8
  f:write("RIFF", string.pack("<I4", 36 + data), "WAVEfmt ", string.pack("<I4I2I2I4I4I2I2", 16, 3, 2, RATE, RATE * 8, 8, 32),
          "data", string.pack("<I4", data))
  local BLOCK = 2048
  local buf = reaper.new_array(BLOCK * 2)
  local done = 0
  while done < frames do
    local n = math.min(BLOCK, frames - done)
    buf.clear()
    reaper.GetAudioAccessorSamples(acc, RATE, 2, t0 + done / RATE, n, buf)
    local t = buf.table(1, n * 2)
    for i = 1, n * 2, 512 do
      local j = math.min(i + 511, n * 2)
      f:write(string.pack("<" .. string.rep("f", j - i + 1), table.unpack(t, i, j)))
    end
    done = done + n
  end
  f:close()
  reaper.DestroyAudioAccessor(acc)
  return true
end

local function safe(s) return (s:gsub("[^%w%-_ ]", ""):gsub("%s+", " "):sub(1, 40)) end

local function main()
  local n = reaper.CountSelectedMediaItems(0)
  if n == 0 then return msg("Select one or more audio items first.") end
  if not reaper.file_exists(exe) then
    return msg("Can't find the processing program next to this script:\n" .. exe ..
               "\n\nPut spelunkr-lofi" .. (win and ".exe" or "") .. " in the same folder as the .lua file.")
  end
  if not win then os.execute('chmod +x "' .. exe .. '"') end
  local args, label = ask()
  if not args then if label then msg(label) end return end

  local items = {}
  for i = 0, n - 1 do items[#items + 1] = reaper.GetSelectedMediaItem(0, i) end
  local dir = reaper.GetProjectPath("")
  reaper.RecursiveCreateDirectory(dir, 0)

  reaper.Undo_BeginBlock()
  reaper.PreventUIRefresh(1)
  local made, failed, new_tracks = 0, {}, {}
  for _, item in ipairs(items) do
    local take = reaper.GetActiveTake(item)
    if take and not reaper.TakeIsMIDI(take) then
      local tr = reaper.GetMediaItem_Track(item)
      local _, tname = reaper.GetTrackName(tr)
      local tkname = reaper.GetTakeName(take)
      local stamp = os.date("%Y%m%d-%H%M%S") .. "-" .. made
      local tmp = dir .. sep .. "spelunkr-lofi-in-" .. stamp .. ".wav"
      local out = dir .. sep .. safe(tkname ~= "" and tkname or tname) .. " - " .. label .. " " .. stamp .. ".wav"
      if write_take(take, tmp) then
        local res = reaper.ExecProcess('"' .. exe .. '" "' .. tmp .. '" "' .. out .. '" ' .. args, 0) or ""
        os.remove(tmp)
        if res:match("^0\n") and reaper.file_exists(out) then
          local nt = new_tracks[tr]
          if not nt then                                  -- one new track a source track, right under it
            local idx = math.floor(reaper.GetMediaTrackInfo_Value(tr, "IP_TRACKNUMBER"))
            reaper.InsertTrackAtIndex(idx, true)
            nt = reaper.GetTrack(0, idx)
            reaper.GetSetMediaTrackInfo_String(nt, "P_NAME", tname .. " - " .. label, true)
            new_tracks[tr] = nt
          end
          local ni = reaper.AddMediaItemToTrack(nt)
          local nk = reaper.AddTakeToMediaItem(ni)
          local src = reaper.PCM_Source_CreateFromFile(out)
          reaper.SetMediaItemTake_Source(nk, src)
          reaper.GetSetMediaItemTakeInfo_String(nk, "P_NAME", (tkname ~= "" and tkname or tname) .. " - " .. label, true)
          reaper.SetMediaItemInfo_Value(ni, "D_POSITION", reaper.GetMediaItemInfo_Value(item, "D_POSITION"))
          reaper.SetMediaItemInfo_Value(ni, "D_LENGTH", (reaper.GetMediaSourceLength(src)))
          reaper.SetMediaItemSelected(ni, false)
          made = made + 1
        else
          failed[#failed + 1] = (tkname ~= "" and tkname or tname) .. ": " .. (res:gsub("^%-?%d+\n", ""))
        end
      else
        failed[#failed + 1] = (tkname ~= "" and tkname or tname) .. ": couldn't read its audio"
      end
    end
  end
  reaper.PreventUIRefresh(-1)
  reaper.UpdateArrange()
  reaper.TrackList_AdjustWindows(false)
  reaper.Undo_EndBlock(NAME .. ": " .. label, -1)
  if #failed > 0 then msg("Done " .. made .. ", failed " .. #failed .. ":\n\n" .. table.concat(failed, "\n")) end
end

main()
